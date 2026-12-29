// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktop.h"
#include "computers.h"
#include "pc-ui.h"
#include "qr.h"
#include "pairing.h"
#include "host-status.h"
#include "service.h"
#include <gtk-vnc.h>
#include <sys/socket.h>
#include <sys/prctl.h>
#include <unistd.h>

enum { AUTOMATIC, CUSTOM, SSH };
typedef enum { SHARE, RESUME_SHARE, AUTHORIZE, RENEW_KEYBOARD } Launch;
static Desktop ui;
static ServiceInfo service;
static ServiceAction action;
static GtkWidget *viewer, *session_window;
static GSubprocess *host, *viewer_process;
static char *pc_name;
static gboolean mobile, offering, paired, can_restore, saved_control;
static gboolean stopping, closing, connected, checked_service, syncing;
static gboolean handoff, authorizing;
static gboolean refresh_offer, foreground_ready;
static SessionPath temporary_path;

static void toggle_host(void);
static void start_host(Launch mode);

static void message(const char *text) {
    gtk_label_set_text(GTK_LABEL(ui.status), text);
}

static void parent_watch(gpointer data G_GNUC_UNUSED) {
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    if (getppid() == 1) _exit(1);
}

static gboolean checked(GtkWidget *button) {
    return gtk_switch_get_active(GTK_SWITCH(button));
}

static void set_checked(GtkWidget *button, gboolean value) {
    syncing = TRUE;
    gtk_switch_set_active(GTK_SWITCH(button), value);
    syncing = FALSE;
}

static int route(void) {
    return gtk_combo_box_get_active(GTK_COMBO_BOX(ui.transport));
}

static const char *server_address(void) {
    if (route() == AUTOMATIC) return AUTO_RELAY;
    return route() == CUSTOM ? gtk_entry_get_text(GTK_ENTRY(ui.relay)) : "";
}

static void read_pairing(gboolean restore_options) {
    g_autoptr(GKeyFile) file = pairing_load();
    paired = g_key_file_has_group(file, "pair");
    set_checked(ui.paste, g_key_file_get_boolean(file, "pair", "paste", NULL));
    if (paired) set_checked(ui.direct, !pairing_allows_relay(file));
    can_restore = pairing_auto(file, server_address());
    saved_control = can_restore && g_key_file_get_boolean(file, "auto", "control", NULL);
    if (restore_options && can_restore) {
        set_checked(ui.remember, TRUE);
        set_checked(ui.allow, saved_control);
    }
}

static const char *host_message(int code) {
    switch (code) {
    case HOST_OK: return "共享已结束";
    case HOST_BUSY: return "另一窗口或后台服务正在使用这部手机。请先停止另一处共享。";
    case HOST_CONFIG: return "无法读取配对或恢复授权。请检查配置文件，或重新授权。";
    case HOST_PORTAL: return "无法打开 Wayland 共享门户，请检查桌面的屏幕共享服务。";
    case HOST_PORTAL_MODES: return "Wayland 没有可用的共享模式，请检查桌面门户后重试。";
    case HOST_PERMISSION: return "未授权屏幕共享。请重试并选择要共享的显示器。";
    case HOST_CONTROL: return "无法控制鼠标，请检查系统授权或关闭「允许远程控制」。";
    case HOST_KEYBOARD: return "系统未授予键盘权限。可继续使用原有的共享授权。";
    case HOST_DIRECT_ONLY: return "自建中继无法直连。要使用中继，请在两端关闭「仅 P2P 直连」。";
    case HOST_CAPTURE: return "无法获取画面，请检查 PipeWire 和 GStreamer。";
    case HOST_RESOLUTION: return "屏幕分辨率已更改或过高，请重新开启共享。";
    case HOST_PORT: return "本地端口 5908 正被占用，请先关闭其他共享程序。";
    case HOST_NETWORK: return "暂时无法建立连接，请检查网络后重试。";
    case HOST_PAIRING: return "配对未完成，请让手机保持连接并扫描新二维码。";
    case HOST_NO_RESTORE: return "系统未保存共享授权，仍可使用临时共享。";
    default: return "共享进程意外退出，请重试。";
    }
}

static void render_phone(SessionPath path) {
    gboolean ssh = route() == SSH;
    // Until the host confirms sharing, the switches describe proposed access.
    AccessPhase phase = foreground_ready ? (can_restore ? ACCESS_SAVED : ACCESS_TEMPORARY) :
                        host || ssh || !paired ? ACCESS_PROPOSED : ACCESS_SAVED;
    gboolean control = phase == ACCESS_SAVED ? saved_control : checked(ui.allow);
    unsigned access = phase == ACCESS_SAVED && !can_restore ? 0 : PC_VIEW | (control ? PC_CONTROL : 0);
    const char *detail = ssh ? "SSH 临时共享权限" :
        path != PATH_IDLE ? "已连接" :
        !paired ? "扫码后申请以下权限" :
        phase == ACCESS_PROPOSED ? "正在申请以下权限" :
        phase == ACCESS_TEMPORARY ? "已配对 · 本次共享权限" :
        can_restore ? "已配对 · 已保存授权" : "已配对 · 待授权";
    gtk_label_set_text(GTK_LABEL(ui.phone_action), paired ? "管理手机访问权限" : "用手机连接本机");
    gtk_label_set_text(GTK_LABEL(ui.phone), ssh ? "SSH 共享" : paired ? "Android 手机" : "添加手机");
    gtk_label_set_text(GTK_LABEL(ui.phone_detail), detail);
    desktop_phone_access(&ui, access, phase);
    gtk_widget_set_visible(ui.forget, paired && !ssh);
}

static void render(void) {
    gboolean running = service.running && can_restore && !host && !service.phone_error;
    gboolean in_call = running && service.path != PATH_IDLE;
    gboolean busy = action != SERVICE_CHECK || handoff || authorizing;
    gboolean editable = !busy && !running && (!host || offering);
    gboolean qr = gtk_widget_get_visible(ui.qr_image);
    gboolean ssh_mode = route() == SSH;
    gboolean blocked = route() == CUSTOM && checked(ui.direct);
    SessionPath path = running ? service.path : temporary_path;
    desktop_path(&ui, path, (running && !service.retrying) ||
                 (foreground_ready && mobile && paired));
    gboolean available = checked_service && service.available;
    const char *badge = !checked_service ? "检测中" : !available ? "不可用" : busy ? "处理中" :
                        service.running ? "运行中" : service.failed ? "启动失败" : "未启动";
    const char *note = !checked_service ? "正在查询服务状态…" :
        !available ? "未检测到 systemd 用户服务，可使用临时共享。" :
        in_call ? "正在向已配对的手机共享桌面。" :
        running && service.retrying ? "正在重新连接中继，请检查网络。" :
        running ? "远程桌面正在运行，请先停止服务再更改手机权限。" :
        service.phone_error ? host_message(service.phone_error) :
        blocked ? "自建中继需要在两端关闭「仅 P2P 直连」。" :
        !paired ? "完成手机配对后，即可在后台等待连接。" :
        ssh_mode ? "选择手机连接方式后可开启后台服务。" :
        !can_restore ? "启用远程桌面后，可单独授权手机访问。" :
        "开启后，手机可直接连接，无须手动共享。";
    desktop_service_status(ui.badge, badge, service.running);
    gtk_label_set_text(GTK_LABEL(ui.service_note), note);
    set_checked(ui.service_btn, action == SERVICE_START || handoff || (action != SERVICE_STOP && service.running));
    gtk_widget_set_sensitive(ui.service_btn, available && !busy && !stopping);
    gtk_widget_set_sensitive(ui.refresh, !busy);
    set_checked(ui.login, action == SERVICE_ENABLE || (action != SERVICE_DISABLE && service.enabled));
    gtk_widget_set_sensitive(ui.login, available && !busy);
    gtk_widget_set_tooltip_text(ui.login, "每次登录图形桌面时启动远程桌面服务");

    gtk_orientable_set_orientation(GTK_ORIENTABLE(ui.phone_line),
                                   qr ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_visible(ui.invitation, qr);
    pc_phone_status(paired, qr || offering || host || route() != AUTOMATIC);
    render_phone(path);
    gtk_widget_set_sensitive(ui.forget, !busy && !host && !running);
    gtk_widget_set_visible(ui.share, !running || host || in_call);
    gtk_widget_set_sensitive(ui.share, !stopping && (!busy || authorizing) && (checked_service || host) &&
                             (!blocked || host || in_call));
    gtk_button_set_label(GTK_BUTTON(ui.share), stopping || action == SERVICE_DISCONNECT ? "正在结束…" :
        in_call ? "断开连接" :
        authorizing ? "取消授权" : offering ? "取消配对" : host ? "停止共享" :
        !paired && !ssh_mode ? "显示二维码" : ssh_mode ? "开始 SSH 共享" :
        service.running ? (can_restore ? "重试手机连接" : "授权手机访问") : "临时共享屏幕");
    gtk_widget_set_sensitive(ui.allow, editable);
    gtk_widget_set_visible(ui.paste_row, paired && checked(ui.allow) && !ssh_mode);
    gtk_widget_set_sensitive(ui.paste, editable && !host);
#ifndef HAVE_PORTAL_CLIPBOARD
    if (using_wayland()) {
        gtk_widget_set_sensitive(ui.paste, FALSE);
        gtk_widget_set_tooltip_text(ui.paste_row, "当前版本需要使用支持剪贴板的 libportal 重新构建。");
    }
#endif
    gtk_widget_set_visible(ui.renew, available && !running && !host && using_wayland() &&
                           !ssh_mode && can_restore && checked(ui.allow));
    gtk_widget_set_sensitive(ui.renew, editable);
    gtk_widget_set_sensitive(ui.remember, editable && !ssh_mode);
    gtk_widget_set_visible(ui.direct_row, !ssh_mode);
    gtk_widget_set_sensitive(ui.direct, editable && !stopping);
    gtk_widget_set_tooltip_text(ui.direct_row, editable ?
        "公共服务仍可协助建立直连。只有两端都关闭该选项，才允许中继转发。" :
        "请先停止后台服务或临时共享，再更改直连设置。");
    gtk_widget_set_sensitive(ui.transport, editable);
    gtk_widget_set_sensitive(ui.relay, editable && !offering);
    gtk_widget_set_visible(ui.relay, route() == CUSTOM);
    gtk_widget_set_sensitive(ui.ssh_menu, !busy && (!host || offering));
    gtk_widget_set_sensitive(ui.connect_btn, !busy && !host);
}

static void change_route(void) {
    if (offering && !stopping) toggle_host();
    read_pairing(FALSE);
    render();
}

static void expand_ssh(GtkToggleButton *menu) {
    if (gtk_toggle_button_get_active(menu) && offering && !stopping) toggle_host();
}

static void change_remember(void) {
    if (syncing || host || checked(ui.remember) || !paired) return;
    if (!pairing_forget(FALSE)) {
        set_checked(ui.remember, TRUE);
        message("请先停止后台服务和其他窗口的共享。");
    }
    read_pairing(FALSE);
    render();
}

static void change_access(void) {
    if (syncing) return;
    if (!host && checked(ui.remember) && can_restore) gtk_switch_set_active(GTK_SWITCH(ui.remember), FALSE);
    render();
}

static void change_paste(void) {
    if (syncing) return;
    if (!pairing_set_paste(checked(ui.paste))) {
        read_pairing(FALSE);
        message("无法保存设置，请先停止共享和后台服务。");
        return;
    }
    message(checked(ui.paste) ? "手机可通过电脑剪贴板输入中文。请勿用于密码等敏感内容。" :
            "已关闭中文兼容输入。");
}

static void change_direct(void) {
    if (syncing) return;
    if (paired && !pairing_set_relay(!checked(ui.direct))) {
        read_pairing(FALSE);
        message("无法保存连接设置，请先停止后台服务和其他共享。");
    } else if (offering) {
        // The transport policy must already be in force at the QR handshake.
        refresh_offer = TRUE;
        toggle_host();
    } else {
        message(checked(ui.direct) ? "仅允许直连。直连失败时不会转发桌面数据。" :
                "若手机也关闭「仅 P2P 直连」，可通过中继传输加密画面和操作。");
    }
    render();
}

static gboolean confirm(const char *title, const char *detail, const char *accept) {
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(ui.window), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", title);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", detail);
    gtk_dialog_add_buttons(GTK_DIALOG(dialog), "取消", GTK_RESPONSE_CANCEL, accept, GTK_RESPONSE_OK, NULL);
    int response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return response == GTK_RESPONSE_OK;
}

static void forget_phone(void) {
    if (host || (service.running && can_restore) || !confirm("解除手机配对？",
        "这部手机的连接权限会立即失效。下次连接需要重新扫码。", "解除配对")) return;
    if (pairing_forget(TRUE)) {
        set_checked(ui.remember, FALSE);
        set_checked(ui.allow, FALSE);
        set_checked(ui.direct, TRUE);
        message("已解除配对。可从「添加设备」重新连接手机。");
    } else message("无法解除配对，请先停止其他窗口的共享。");
    read_pairing(FALSE);
    render();
}

static void request_service(ServiceAction next) {
    action = next;
    render();
    service_request(next);
}

// A desktop server can already be serving a computer when a phone is paired.
// Hand it the new saved permission without interrupting any desktop sessions.
static void resume_phone(void) {
    int fd = pc_local_socket(PC_VIEW, FALSE);
    if (fd < 0 || !pc_send(fd, "M")) message("请重启远程桌面服务以加载手机授权。");
    else message("手机授权已保存，可从手机连接本机。");
    if (fd >= 0) close(fd);
}

static void renew_keyboard(void) {
    if (host || service.running || !checked(ui.allow) || !can_restore) return;
    if (confirm("重新授权鼠标和键盘？",
                "请在系统窗口中允许已配对的手机使用鼠标和键盘。授权成功后将开启后台服务，无需重新扫码。",
                "更新并开启")) start_host(RENEW_KEYBOARD);
}

static void toggle_service(void) {
    if (syncing || action != SERVICE_CHECK || checked(ui.service_btn) == service.running) return;
    if (service.running) {
        request_service(SERVICE_STOP);
        return;
    }
    // An unpaired phone invitation can coexist with the computer listener.
    if (host && mobile && !offering && paired) {
        handoff = TRUE;
        toggle_host();
    } else request_service(SERVICE_START);
}

static void change_login(void) {
    if (syncing || checked(ui.login) == service.enabled) return;
    request_service(checked(ui.login) ? SERVICE_ENABLE : SERVICE_DISABLE);
}

static void service_changed(ServiceInfo next, gboolean failed) {
    gboolean initial = !checked_service;
    gboolean changed = next.running != service.running || next.failed != service.failed ||
                       next.needs_reload != service.needs_reload ||
                       next.path != service.path || next.phone_error != service.phone_error;
    ServiceAction previous = action;
    service = next;
    checked_service = TRUE;
    action = SERVICE_CHECK;
    read_pairing(initial || changed);
    render();
    if (failed) {
        message("服务操作失败。请检查 systemd 用户服务及 AfarDesk 服务文件，然后刷新。");
    } else if (previous == SERVICE_ENABLE || previous == SERVICE_DISABLE) {
        message(service.enabled ? "以后登录桌面时会自动启动服务。" : "已取消登录自启，当前服务状态不变。");
    } else if (!host && (initial || changed || previous != SERVICE_CHECK)) {
        if (service.failed) message(host_message(service.exit_code));
        else if (service.phone_error) message(host_message(service.phone_error));
        else if (service.running && service.needs_reload)
            message("远程桌面服务有更新。请在结束当前共享后，停止并重新开启「远程桌面」。");
        else if (service.running && service.path == PATH_UNKNOWN)
            message("当前路径尚未确认。如刚升级，请结束本次共享后重启后台服务。");
        else if (service.running && service.path != PATH_IDLE) message("结束本次共享后，手机仍可重新连接。停止服务会阻止新的连接。");
        else if (service.running) message("关闭窗口后，远程桌面仍在后台运行。");
        else if (paired) message("开启「远程桌面」后，已授权的手机和电脑可以连接本机。");
        else if (pc_has_computers()) message("电脑之间仅使用 P2P 直连。");
        else message("默认仅查看。可在「共享设置」开启远程控制。");
    }
    // A stopped user service stays stopped when the dashboard opens.
    if (initial && !host && !service.available && can_restore)
        start_host(RESUME_SHARE);
}

static void host_done(GObject *obj, GAsyncResult *result, gpointer data G_GNUC_UNUSED) {
    GSubprocess *child = G_SUBPROCESS(obj);
    gboolean exited = g_subprocess_wait_finish(child, result, NULL) && g_subprocess_get_if_exited(child);
    int code = exited ? g_subprocess_get_exit_status(child) : HOST_FAILED;
    gboolean granted = authorizing && !stopping && code == HOST_OK;
    gboolean transfer = handoff;
    gboolean reoffer = refresh_offer;
    if (stopping) code = HOST_OK;
    g_clear_object(&host);
    offering = stopping = handoff = authorizing = refresh_offer = foreground_ready = FALSE;
    temporary_path = PATH_IDLE;
    gtk_image_clear(GTK_IMAGE(ui.qr_image));
    gtk_widget_hide(ui.qr_image);
    if (closing) { gtk_main_quit(); return; }
    read_pairing(FALSE);
    render();
    if (reoffer && !paired && route() == AUTOMATIC) start_host(SHARE);
    else if (transfer || (granted && can_restore && !service.running)) request_service(SERVICE_START);
    else if (service.running && can_restore && mobile && code == HOST_OK) resume_phone();
    else {
        message(host_message(granted ? HOST_NO_RESTORE : code));
        if (code == HOST_BUSY) service_refresh();
    }
}

static void mobile_status(const char *event) {
    SessionPath path = session_path(event);
    if (g_str_has_prefix(event, "afar2|") || g_str_has_prefix(event, "afar3|")) {
        g_autoptr(GdkPixbuf) image = pairing_image(event);
        if (!image) {
            g_subprocess_send_signal(host, SIGTERM);
            return;
        }
        gtk_image_set_from_pixbuf(GTK_IMAGE(ui.qr_image), image);
        gtk_widget_show(ui.qr_image);
        message(offering ? "二维码每两分钟更新，请勿转发。" : "二维码两分钟内有效，请勿转发。");
    } else if (!strcmp(event, "authorize") && offering) {
        offering = FALSE;
        gtk_widget_hide(ui.qr_image);
        gtk_image_clear(GTK_IMAGE(ui.qr_image));
        message("手机验证通过，正在等待屏幕共享授权…");
        unsigned char flags = checked(ui.allow) | (checked(ui.remember) << 1);
        if (!g_output_stream_write_all(g_subprocess_get_stdin_pipe(host), &flags, 1, NULL, NULL, NULL))
            g_subprocess_send_signal(host, SIGTERM);
    } else if (!strcmp(event, "no-restore")) {
        can_restore = FALSE;
        set_checked(ui.remember, FALSE);
    } else if (!strcmp(event, "waiting")) {
        foreground_ready = TRUE;
        temporary_path = PATH_IDLE;
        read_pairing(FALSE);
        message(checked(ui.remember) && !can_restore ? "本次可共享。下次连接需要重新授权。" :
                "正在共享，等待已配对的手机连接。");
    } else if (!strcmp(event, "retrying")) {
        temporary_path = PATH_IDLE;
        message("正在重新连接中继…");
    } else if (path != PATH_IDLE) {
        foreground_ready = TRUE;
        temporary_path = path;
        gtk_image_clear(GTK_IMAGE(ui.qr_image));
        gtk_widget_hide(ui.qr_image);
        read_pairing(FALSE);
        message(checked(ui.allow) ? "手机已连接，可以远程控制。" : "手机已连接，仅可查看。");
    }
    render();
}

static void ready(GObject *obj, GAsyncResult *result, gpointer data) {
    g_autoptr(GSubprocess) source = data;
    GDataInputStream *stream = G_DATA_INPUT_STREAM(obj);
    g_autofree char *line = g_data_input_stream_read_line_finish(stream, result, NULL, NULL);
    if (host != source || !line || stopping) return;
    if (mobile) {
        mobile_status(line);
        g_data_input_stream_read_line_async(stream, G_PRIORITY_DEFAULT, NULL, ready, g_object_ref(host));
    } else {
        foreground_ready = TRUE;
        render();
        g_autofree char *text = g_strdup_printf("SSH 共享中  ·  %s  ·  会话码   %s",
            checked(ui.allow) ? "可控制" : "仅查看", line);
        message(text);
    }
}

static void start_host(Launch mode) {
    if (host || (service.running && can_restore && !service.phone_error)) return;
    g_autofree char *self = g_file_read_link("/proc/self/exe", NULL);
    g_autofree char *dir = g_path_get_dirname(self);
    g_autofree char *path = g_build_filename(dir, "afardesk-host", NULL);
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE);
    g_subprocess_launcher_set_child_setup(launcher, parent_watch, NULL, NULL);
    const char *server = server_address();
    mobile = route() != SSH;
    offering = FALSE;
    const char *args[7] = {path};
    int n = 1;
    if (mobile) {
        if (route() == CUSTOM && checked(ui.direct)) {
            message(host_message(HOST_DIRECT_ONLY));
            return;
        }
        if (!valid_relay(server)) {
            message("请输入中继地址，例如 relay.example.org:8443。");
            return;
        }
        g_autoptr(GKeyFile) file = pairing_load();
        g_autofree char *saved = g_key_file_get_string(file, "pair", "relay", NULL);
        if (saved && strcmp(saved, server)) {
            message("请选择原来的连接方式。更换中继前需要解除配对。");
            return;
        }
        args[n++] = "--relay";
        args[n++] = server;
        if (!checked(ui.direct)) args[n++] = "--allow-relay";
        offering = !saved && route() == AUTOMATIC && mode == SHARE;
        if (offering) {
            args[n++] = "--offer";
            g_subprocess_launcher_set_flags(launcher, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDIN_PIPE);
        } else if (mode == AUTHORIZE) args[n++] = "--authorize";
        else if (mode == RENEW_KEYBOARD) args[n++] = "--authorize-keyboard";
        else if (mode == RESUME_SHARE) args[n++] = "--resume";
        else if (checked(ui.remember)) args[n++] = "--remember";
    } else if (mode != SHARE) return;
    if (!offering && checked(ui.allow)) args[n++] = "--control";
    host = g_subprocess_launcher_spawnv(launcher, args, NULL);
    if (!host) { offering = FALSE; message("无法启动 afardesk-host。"); return; }
    authorizing = mode == AUTHORIZE || mode == RENEW_KEYBOARD;
    render();
    message(offering ? "正在生成配对二维码…" : "正在等待屏幕共享授权…");
    g_autoptr(GDataInputStream) stream = g_data_input_stream_new(g_subprocess_get_stdout_pipe(host));
    g_data_input_stream_read_line_async(stream, G_PRIORITY_DEFAULT, NULL, ready, g_object_ref(host));
    g_subprocess_wait_async(host, NULL, host_done, NULL);
}

static void toggle_host(void) {
    if (service.running && service.path != PATH_IDLE && !host) {
        request_service(SERVICE_DISCONNECT);
        return;
    }
    if (host) {
        stopping = TRUE;
        render();
        message("正在结束共享…");
        g_subprocess_send_signal(host, SIGTERM);
        return;
    }
    if (service.running && paired && route() != SSH) {
        if (can_restore) resume_phone();
        else if (confirm("授权手机访问远程桌面？",
            checked(ui.allow) ? "允许已配对的手机查看并控制桌面。" : "允许已配对的手机查看桌面。",
            "确认授权")) {
            set_checked(ui.remember, TRUE);
            start_host(AUTHORIZE);
        }
        return;
    }
    start_host(SHARE);
}

static void add_phone(void) {
    if (paired || route() != AUTOMATIC) {
        gtk_button_clicked(GTK_BUTTON(ui.settings_btn));
        return;
    }
    GtkAdjustment *scroll = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(ui.device_scroll));
    gtk_adjustment_set_value(scroll, gtk_adjustment_get_lower(scroll));
    if (!host) start_host(SHARE);
}

static void credentials(VncDisplay *vnc, GValueArray *list, gpointer unused G_GNUC_UNUSED) {
    if (pc_name || list->n_values != 1 || g_value_get_enum(list->values) != VNC_DISPLAY_CREDENTIAL_PASSWORD ||
        vnc_display_set_credential(vnc, VNC_DISPLAY_CREDENTIAL_PASSWORD,
                                   gtk_entry_get_text(GTK_ENTRY(ui.password))))
        vnc_display_close(vnc);
    gtk_entry_set_text(GTK_ENTRY(ui.password), "");
}

static void disconnected(void) {
    if (viewer_process) {
        // A connected PC proxy exits on socket EOF after notifying its peer.
        if (!pc_name) g_subprocess_force_exit(viewer_process);
        else if (!connected) g_subprocess_send_signal(viewer_process, SIGTERM);
        g_clear_object(&viewer_process);
    }
    gtk_entry_set_text(GTK_ENTRY(ui.password), "");
    gtk_widget_destroy(session_window);
    session_window = viewer = NULL;
    gtk_widget_set_sensitive(ui.home, TRUE);
    gtk_widget_show(ui.window);
    if (pc_name) {
        message(connected ? "桌面连接已结束，可随时重新连接。" :
                "桌面连接失败。请确认对方已登录桌面、开启「远程桌面」并授权，且网络可以直连。");
        g_clear_pointer(&pc_name, g_free);
    } else message(connected ? "连接已结束" : "连接失败，请检查 SSH 主机、密钥和会话码。");
    connected = FALSE;
}

static gboolean disconnect_viewer(GtkWidget *widget G_GNUC_UNUSED, GdkEvent *event G_GNUC_UNUSED,
                                  gpointer data G_GNUC_UNUSED) {
    vnc_display_close(VNC_DISPLAY(viewer));
    return TRUE;
}

static void initialized(void) {
    connected = TRUE;
    gtk_widget_grab_focus(viewer);
    g_autofree char *title = pc_name ?
        g_strdup_printf("%s  ·  %s  ·  P2P 直连  ·  F11 全屏", pc_name,
                        vnc_display_get_read_only(VNC_DISPLAY(viewer)) ? "仅查看" : "可控制") :
        g_strdup("AfarDesk  ·  已连接");
    gtk_window_set_title(GTK_WINDOW(session_window), title);
}

static gboolean fullscreen_key(GtkWidget *window, GdkEventKey *event, gpointer unused G_GNUC_UNUSED) {
    if (event->keyval != GDK_KEY_F11) return FALSE;
    if (event->type == GDK_KEY_PRESS) {
        if (gdk_window_get_state(gtk_widget_get_window(window)) & GDK_WINDOW_STATE_FULLSCREEN)
            gtk_window_unfullscreen(GTK_WINDOW(window));
        else gtk_window_fullscreen(GTK_WINDOW(window));
    }
    return TRUE;
}

static void open_viewer(const char *name, const char *const *args, gboolean pc, gboolean control) {
    if (viewer) return;
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair)) {
        message("无法创建本地连接。");
        return;
    }
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_NONE);
    int output = dup(pair[1]);
    if (output < 0) {
        close(pair[0]);
        close(pair[1]);
        message("无法建立本地通道。");
        return;
    }
    g_subprocess_launcher_take_stdin_fd(launcher, pair[1]);
    g_subprocess_launcher_take_stdout_fd(launcher, output);
    viewer_process = g_subprocess_launcher_spawnv(launcher, args, NULL);
    if (!viewer_process) {
        close(pair[0]);
        message(pc ? "无法启动电脑直连程序。" : "无法启动 OpenSSH。");
        return;
    }
    if (pc) pc_name = g_strdup(name);
    viewer = vnc_display_new();
    VncDisplay *vnc = VNC_DISPLAY(viewer);
    vnc_display_set_force_size(vnc, FALSE);
    vnc_display_set_read_only(vnc, !control);
    vnc_display_set_scaling(vnc, TRUE);
    vnc_display_set_keep_aspect_ratio(vnc, TRUE);
    vnc_display_set_pointer_local(vnc, TRUE);
    g_signal_connect(vnc, "vnc-auth-credential", G_CALLBACK(credentials), NULL);
    g_signal_connect(vnc, "vnc-initialized", G_CALLBACK(initialized), NULL);
    g_signal_connect(vnc, "vnc-disconnected", G_CALLBACK(disconnected), NULL);
    session_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_default_size(GTK_WINDOW(session_window), 960, 600);
    gtk_window_set_title(GTK_WINDOW(session_window), "AfarDesk  ·  正在连接…");
    if (pc) {
        g_signal_connect(session_window, "key-press-event", G_CALLBACK(fullscreen_key), NULL);
        g_signal_connect(session_window, "key-release-event", G_CALLBACK(fullscreen_key), NULL);
    }
    gtk_container_add(GTK_CONTAINER(session_window), viewer);
    g_signal_connect(session_window, "delete-event", G_CALLBACK(disconnect_viewer), NULL);
    gtk_widget_set_sensitive(ui.home, FALSE);
    gtk_widget_hide(ui.window);
    gtk_widget_show_all(session_window);
    if (!vnc_display_open_fd_with_hostname(vnc, pair[0], name)) {
        close(pair[0]);
        disconnected();
    }
}

static void connect_remote(void) {
    if (host || viewer) return;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.ssh_menu), FALSE);
    const char *name = gtk_entry_get_text(GTK_ENTRY(ui.address));
    if (!g_regex_match_simple("^[a-zA-Z0-9_][a-zA-Z0-9_.@-]*\\z", name, 0, 0) ||
        strlen(gtk_entry_get_text(GTK_ENTRY(ui.password))) != 8) {
        message("请输入 SSH 主机和 8 位会话码。");
        return;
    }
    const char *args[] = {"ssh", "-T", "-oBatchMode=yes", "-oStrictHostKeyChecking=yes",
                          "-oConnectTimeout=10", "-W", "127.0.0.1:5908", "--", name, NULL};
    open_viewer(name, args, FALSE, TRUE);
}

static void connect_computer(const char *id, const char *name, gboolean control) {
    g_autofree char *path = pc_sibling("afardesk-host");
    if (!path || !pc_id_valid(id)) return;
    const char *args[] = {path, "--pc-view", id, NULL};
    open_viewer(name, args, TRUE, control);
}

static gboolean quit_app(void) {
    if (host) {
        closing = TRUE;
        if (!stopping) toggle_host();
    } else gtk_main_quit();
    return TRUE;
}

static gboolean focused(void) {
    service_refresh();
    return FALSE;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGPIPE, SIG_IGN);
    ui = desktop_new();
    pc_ui_init(&ui, connect_computer);
    g_autoptr(GKeyFile) file = pairing_load();
    g_autofree char *saved = g_key_file_get_string(file, "pair", "relay", NULL);
    const char *initial = g_getenv("AFARDESK_RELAY") ?: saved ?: AUTO_RELAY;
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui.transport), !*initial ? SSH :
                             !strcmp(initial, AUTO_RELAY) ? AUTOMATIC : CUSTOM);
    if (route() == CUSTOM) gtk_entry_set_text(GTK_ENTRY(ui.relay), initial);
    read_pairing(TRUE);
    g_clear_pointer(&file, g_key_file_unref);

    g_signal_connect(ui.window, "delete-event", G_CALLBACK(quit_app), NULL);
    g_signal_connect(ui.window, "focus-in-event", G_CALLBACK(focused), NULL);
    g_signal_connect(ui.refresh, "clicked", G_CALLBACK(service_refresh), NULL);
    g_signal_connect(ui.service_btn, "notify::active", G_CALLBACK(toggle_service), NULL);
    g_signal_connect(ui.login, "notify::active", G_CALLBACK(change_login), NULL);
    g_signal_connect(ui.remember, "notify::active", G_CALLBACK(change_remember), NULL);
    g_signal_connect(ui.transport, "changed", G_CALLBACK(change_route), NULL);
    g_signal_connect(ui.allow, "notify::active", G_CALLBACK(change_access), NULL);
    g_signal_connect(ui.paste, "notify::active", G_CALLBACK(change_paste), NULL);
    g_signal_connect(ui.direct, "notify::active", G_CALLBACK(change_direct), NULL);
    g_signal_connect(ui.renew, "clicked", G_CALLBACK(renew_keyboard), NULL);
    g_signal_connect(ui.forget, "clicked", G_CALLBACK(forget_phone), NULL);
    g_signal_connect(ui.share, "clicked", G_CALLBACK(toggle_host), NULL);
    g_signal_connect(ui.add_phone, "clicked", G_CALLBACK(add_phone), NULL);
    g_signal_connect(ui.ssh_menu, "toggled", G_CALLBACK(expand_ssh), NULL);
    g_signal_connect(ui.connect_btn, "clicked", G_CALLBACK(connect_remote), NULL);
    g_signal_connect_swapped(ui.password, "activate", G_CALLBACK(gtk_button_clicked), ui.connect_btn);
    render();
    gtk_widget_show(ui.window);
    service_watch(service_changed);
    if (!paired && !pc_has_computers() && route() == AUTOMATIC) start_host(SHARE);
    gtk_main();
    return 0;
}
