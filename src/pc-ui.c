// SPDX-License-Identifier: GPL-2.0-or-later
#include "pc-ui.h"
#include "pc-protocol.h"
#include "service.h"
#include "widgets.h"
#include <gio/gunixinputstream.h>
#include <glib-unix.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
    int fd;
    guint watch;
    gboolean ready;
    char id[PC_ID + 1];
} Probe;

typedef struct {
    GtkWidget *window, *note, *remotes, *guests, *badge, *start, *invite, *linger;
    GtkWidget *counter, *empty, *phone_card;
    PcView view;
    Probe desktop, terminal;
    gboolean managed, enabled, busy, lingering, phone, pairing;
    guint refresh, remote_count, guest_count;
} Computers;

static Computers ui;
typedef enum { CHECK_LINGER, CHECK_TERMINAL, ENABLE_TERMINAL, DISABLE_TERMINAL, ENABLE_LINGER, DISABLE_LINGER } Operation;
static void operate(Operation op);
static void reload_devices(void);
static gboolean refresh_service(gpointer unused);

static void pc_note(const char *text) {
    gtk_label_set_text(GTK_LABEL(ui.note), text);
}

gboolean pc_has_computers(void) {
    return ui.remote_count || ui.guest_count;
}

void pc_phone_status(gboolean paired, gboolean pairing) {
    ui.phone = paired;
    ui.pairing = pairing;
    guint total = ui.remote_count + ui.guest_count + (paired ? 1 : 0);
    char text[12];
    g_snprintf(text, sizeof text, "%u", total);
    gtk_label_set_text(GTK_LABEL(ui.counter), text);
    gtk_widget_set_visible(ui.counter, total != 0);
    gtk_widget_set_visible(ui.phone_card, paired || pairing || !pc_has_computers());
    gtk_widget_set_visible(ui.empty, !pc_has_computers() && !pairing);
    gtk_widget_set_visible(ui.remotes, ui.remote_count > 0);
    gtk_widget_set_visible(ui.guests, ui.guest_count > 0);
}

static gboolean confirm(const char *title, const char *body, const char *action) {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ui.window), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", title);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", body);
    gtk_dialog_add_buttons(GTK_DIALOG(d), "取消", GTK_RESPONSE_CANCEL, action, GTK_RESPONSE_OK, NULL);
    gboolean yes = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK;
    gtk_widget_destroy(d);
    return yes;
}

static GtkWidget *dialog(const char *title, const char *action, GtkWidget **content) {
    GtkWidget *d = gtk_dialog_new_with_buttons(title, GTK_WINDOW(ui.window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, "取消", GTK_RESPONSE_CANCEL,
        action, GTK_RESPONSE_OK, NULL);
    style(d, "afardesk");
    style(gtk_dialog_get_widget_for_response(GTK_DIALOG(d), GTK_RESPONSE_OK), "blue");
    gtk_window_set_resizable(GTK_WINDOW(d), FALSE);
    *content = pack(gtk_dialog_get_content_area(GTK_DIALOG(d)), style(column(12), "panel"), TRUE);
    inset(*content, 18, 18);
    return d;
}

static GtkWidget *description(GtkWidget *box, const char *text) {
    GtkWidget *l = pack(box, label(text, "secondary"), FALSE);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 32);
    return l;
}

static void copy_code(GtkButton *button, gpointer entry) {
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),
                           gtk_entry_get_text(GTK_ENTRY(entry)), -1);
    gtk_button_set_label(button, "已复制");
}

typedef struct {
    GtkWidget *window, *heading, *info, *code, *code_line, *check;
    gboolean hosting, complete;
    unsigned access;
    int fd;
    guint watch;
    GSubprocess *client;
    char buffer[256];
    gsize used;
} Pairing;

static void pair_done(Pairing *p, const char *message, gboolean success) {
    p->complete = success;
    pc_note(message);
    gtk_dialog_response(GTK_DIALOG(p->window), GTK_RESPONSE_CLOSE);
}

static const char *pair_error(GSubprocess *client) {
    if (client && g_subprocess_wait(client, NULL, NULL) && g_subprocess_get_if_exited(client)) {
        switch (g_subprocess_get_exit_status(client)) {
        case 2: return "邀请码格式有误，请复制完整的邀请码。";
        case 3: return "无法创建终端密钥，请检查 OpenSSH 和配置目录。";
        case 4: return "直连失败。请检查对方的服务和网络。";
        case 6: return "配对信息保存失败，请检查配置目录的权限。";
        }
    }
    return "未完成配对。邀请码可能已过期、被取消或已使用。";
}

static gboolean pairing_message(Pairing *p, const char *line) {
    if (p->hosting && g_str_has_prefix(line, PC_INVITE) && strlen(line) == PC_CODE_LENGTH) {
        gtk_entry_set_text(GTK_ENTRY(p->code), line);
        gtk_widget_show_all(p->code_line);
        gtk_label_set_text(GTK_LABEL(p->info), "通过可信渠道交给另一台电脑。邀请码两分钟内有效，只能使用一次。");
        return G_SOURCE_CONTINUE;
    }
    if (g_str_has_prefix(line, "check ")) {
        g_auto(GStrv) fields = g_strsplit(line, " ", 3);
        if (strlen(fields[1]) == 6 && strspn(fields[1], "0123456789") == 6 &&
            (!p->hosting || pc_name_valid(fields[2]))) {
            g_autofree char *prompt = p->hosting ?
                g_strdup_printf("「%s」请求访问本机。请确认两端的六位数字和下方权限一致，再授权。", fields[2]) :
                g_strdup("请核对两端的六位数字和下方权限，确认一致后在对方电脑上授权。");
            gtk_label_set_text(GTK_LABEL(p->heading), "核对配对码与权限");
            gtk_label_set_text(GTK_LABEL(p->info), prompt);
            gtk_label_set_text(GTK_LABEL(p->check), fields[1]);
            gtk_widget_hide(p->code_line);
            gtk_widget_show(p->check);
            if (p->hosting) gtk_dialog_set_response_sensitive(GTK_DIALOG(p->window), GTK_RESPONSE_OK, TRUE);
            return G_SOURCE_CONTINUE;
        }
    }
    p->watch = 0;
    if (!strcmp(line, "ok") || g_str_has_prefix(line, "ok "))
        pair_done(p, p->hosting ? "已允许对方访问本机，可在设备卡片上撤销授权。" : "电脑已保存。下次可直接连接。", TRUE);
    else if (!strcmp(line, "offline")) pair_done(p, "暂时无法连接到网络，请稍后重试。", FALSE);
    else if (!strcmp(line, "busy")) pair_done(p, "已有配对窗口，请先关闭或等待邀请码过期。", FALSE);
    else if (!strcmp(line, "ssh-missing")) pair_done(p, "找不到可用的 OpenSSH 服务端或无法生成密钥。", FALSE);
    else pair_done(p, pair_error(NULL), FALSE);
    return G_SOURCE_REMOVE;
}

// The host uses packet boundaries. The local pairing helper writes lines
// to a pipe, which may split or combine them in a single read.
static gboolean pairing_event(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer data) {
    Pairing *p = data;
    size_t left = sizeof p->buffer - p->used - 1;
    ssize_t n = read(fd, p->buffer + p->used, left);
    if (n < 0 && (errno == EINTR || errno == EAGAIN)) return G_SOURCE_CONTINUE;
    if (n <= 0) {
        p->watch = 0;
        pair_done(p, pair_error(!n && left ? p->client : NULL), FALSE);
        return G_SOURCE_REMOVE;
    }
    p->buffer[p->used + n] = 0;
    if (p->hosting) return pairing_message(p, p->buffer);
    p->used += n;
    char *end;
    while ((end = strchr(p->buffer, '\n'))) {
        *end++ = 0;
        if (!pairing_message(p, p->buffer)) return G_SOURCE_REMOVE;
        p->used -= end - p->buffer;
        memmove(p->buffer, end, p->used + 1);
    }
    return G_SOURCE_CONTINUE;
}

static void pairing(Pairing *p) {
    GtkWidget *box;
    p->window = dialog(p->hosting ? "允许电脑访问本机" : "连接其他电脑", "确认授权", &box);
    GtkWidget *section = pack(box, column(16), TRUE);
    inset(section, 22, 24);
    gtk_widget_set_size_request(section, 352, -1);
    p->heading = pack(section, label(p->hosting ? "一次性邀请码" : "正在建立 P2P 直连", "heading"), FALSE);
    p->info = description(section, p->hosting ? "正在生成邀请码…" : "正在验证被控电脑的身份…");
    p->code_line = pack(section, row(10), FALSE);
    p->code = pack(p->code_line, gtk_entry_new(), TRUE);
    gtk_editable_set_editable(GTK_EDITABLE(p->code), FALSE);
    gtk_entry_set_visibility(GTK_ENTRY(p->code), FALSE);
    GtkWidget *copy = pack(p->code_line, button("复制邀请码", "aux"), FALSE);
    g_signal_connect(copy, "clicked", G_CALLBACK(copy_code), p->code);
    p->check = pack(section, label("", "check-code"), FALSE);
    gtk_label_set_xalign(GTK_LABEL(p->check), 0.5);
    divider(section);
    pack(section, label(p->hosting ? "对方访问本机 · 待授予的权限" : "本机访问对方 · 等待对方授权", "row-title"), FALSE);
    desktop_access_row(section, p->access, ACCESS_PROPOSED);
    if (p->hosting && (p->access & PC_TERMINAL))
        description(section, "终端访问允许对方以你的账号执行命令和读写文件。");
    gtk_widget_show_all(p->window);
    gtk_widget_hide(p->code_line);
    gtk_widget_hide(p->check);
    gtk_dialog_set_response_sensitive(GTK_DIALOG(p->window), GTK_RESPONSE_OK, FALSE);
    if (!p->hosting)
        gtk_widget_hide(gtk_dialog_get_widget_for_response(GTK_DIALOG(p->window), GTK_RESPONSE_OK));
    p->watch = g_unix_fd_add(p->fd, G_IO_IN | G_IO_ERR | G_IO_HUP, pairing_event, p);
    if (gtk_dialog_run(GTK_DIALOG(p->window)) == GTK_RESPONSE_OK && p->hosting && pc_send(p->fd, "Y")) {
        gtk_dialog_set_response_sensitive(GTK_DIALOG(p->window), GTK_RESPONSE_OK, FALSE);
        gtk_label_set_text(GTK_LABEL(p->info), "正在保存配对…");
        gtk_dialog_run(GTK_DIALOG(p->window));
    }
    g_clear_handle_id(&p->watch, g_source_remove);
    if (p->hosting) close(p->fd);
    else if (!p->complete) g_subprocess_send_signal(p->client, SIGTERM);
    gtk_widget_destroy(p->window);
    reload_devices();
}

static void add_computer(void) {
    GtkWidget *box;
    GtkWidget *d = dialog("连接其他电脑", "连接", &box);
    GtkWidget *content = pack(box, column(14), TRUE);
    inset(content, 22, 22);
    pack(content, label("输入对方的邀请码", "heading"), FALSE);
    description(content, "在对方电脑上开启所需服务，再点「添加设备 → 邀请电脑访问本机」。此次配对仅允许本机访问对方。");
    GtkWidget *entry = pack(content, gtk_entry_new(), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "粘贴一次性邀请码");
    gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_widget_show_all(d);
    gboolean go = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK;
    g_autofree char *code = g_strdup(gtk_entry_get_text(GTK_ENTRY(entry)));
    gtk_widget_destroy(d);
    if (!go) return;
    g_strstrip(code);
    PcTicket ticket;
    if (!pc_parse_code(code, &ticket)) {
        pc_note("邀请码无效，请复制完整的电脑邀请码。");
        return;
    }
    g_autofree char *binary = pc_sibling("afardesk-host");
    g_autoptr(GSubprocess) child = g_subprocess_new(G_SUBPROCESS_FLAGS_STDIN_PIPE |
        G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL, binary, "--pc-pair", NULL);
    if (!child || !g_output_stream_write_all(g_subprocess_get_stdin_pipe(child), code, strlen(code), NULL, NULL, NULL)) {
        pc_note("无法启动电脑配对程序。");
        return;
    }
    g_output_stream_close(g_subprocess_get_stdin_pipe(child), NULL, NULL);
    int fd = g_unix_input_stream_get_fd(G_UNIX_INPUT_STREAM(g_subprocess_get_stdout_pipe(child)));
    pairing(&(Pairing){.fd = fd, .client = child, .access = ticket.access});
}

typedef struct {
    GtkWidget *dialog, *view, *control, *terminal;
} Permissions;

static void update_permissions(Permissions *p) {
    gboolean view = gtk_switch_get_active(GTK_SWITCH(p->view));
    if (!view) gtk_switch_set_active(GTK_SWITCH(p->control), FALSE);
    gtk_widget_set_sensitive(p->control, view);
    gboolean selected = view || gtk_switch_get_active(GTK_SWITCH(p->terminal));
    gtk_dialog_set_response_sensitive(GTK_DIALOG(p->dialog), GTK_RESPONSE_OK, selected);
}

static void invite(void) {
    GtkWidget *box;
    GtkWidget *d = dialog("邀请电脑访问本机", "生成邀请码", &box);
    GtkWidget *content = pack(box, column(6), TRUE);
    inset(content, 22, 18);
    pack(content, label("对方访问本机", "heading"), FALSE);
    description(content, "只授予下方开启的权限。本机访问对方需要单独配对。");
    GtkWidget *view = setting_switch(setting(content, "video-display-symbolic",
        "查看桌面", "仅在登录图形桌面后可用"), "查看桌面");
    gtk_switch_set_active(GTK_SWITCH(view), ui.desktop.ready);
    gtk_widget_set_sensitive(view, ui.desktop.ready);
    divider(content);
    GtkWidget *control = setting_switch(setting(content, "input-mouse-symbolic",
        "鼠标和键盘", "允许对方操作桌面"), "鼠标和键盘");
    divider(content);
    GtkWidget *terminal = setting_switch(setting(content, "utilities-terminal-symbolic",
        "终端访问", "可用你的账号执行命令和读写文件"), "终端访问");
    divider(content);
    gtk_widget_set_sensitive(terminal, ui.terminal.ready);
    Permissions permissions = {d, view, control, terminal};
    g_signal_connect_swapped(view, "notify::active", G_CALLBACK(update_permissions), &permissions);
    g_signal_connect_swapped(terminal, "notify::active", G_CALLBACK(update_permissions), &permissions);
    update_permissions(&permissions);
    description(content, !ui.desktop.ready ? "请打开「终端访问」以生成邀请码。只授权给可信电脑。" :
                         !ui.terminal.ready ? "要同时授权终端，请先开启「远程终端」服务。" :
                         "只授权给可信电脑。终端权限足以修改本账号的文件和设置。");
    gtk_widget_show_all(d);
    gboolean go = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK;
    int mask = gtk_switch_get_active(GTK_SWITCH(view)) ? PC_VIEW : 0;
    if (mask && gtk_switch_get_active(GTK_SWITCH(control))) mask |= PC_CONTROL;
    if (gtk_switch_get_active(GTK_SWITCH(terminal))) mask |= PC_TERMINAL;
    gtk_widget_destroy(d);
    if (!go) return;
    if (!pc_access_valid(mask)) { pc_note("请至少选择一项权限。"); return; }
    int fd = pc_local_socket(mask & PC_VIEW ? PC_VIEW : PC_TERMINAL, FALSE);
    char cmd[] = {'+', '0'+mask, 0};
    if (fd < 0 || !pc_send(fd, cmd)) {
        if (fd >= 0) close(fd);
        pc_note("请先开启对应的远程服务。");
        return;
    }
    pairing(&(Pairing){.fd = fd, .hosting = TRUE, .access = mask});
}

typedef struct {
    char *id, *name;
    int access;
    PcList list;
} Device;

static void device_free(gpointer data) {
    Device *d = data;
    g_free(d->name);
    g_free(d->id);
    g_free(d);
}

static void end_access(const char *id) {
    g_autofree char *cmd = g_strconcat("-", id, NULL);
    const unsigned roles[] = {PC_VIEW, PC_TERMINAL};
    for (guint i = 0; i < G_N_ELEMENTS(roles); i++) {
        int fd = pc_local_socket(roles[i], FALSE);
        if (fd < 0) continue;
        pc_send(fd, cmd);
        close(fd);
    }
}

static void forget(Device *device) {
    // A live status refresh can replace the row while a modal dialog is open.
    g_autofree char *id = g_strdup(device->id);
    PcList list = device->list;
    gboolean guest = list == PC_GUEST;
    g_autofree char *question = g_strdup_printf(guest ? "撤销「%s」访问本机的权限？" :
                                               "移除本机访问「%s」的记录？", device->name);
    g_autofree char *detail = g_strdup_printf("配对记录 %.12s\n%s", id, guest ?
        "将断开该授权下的桌面和终端连接。对方要再次访问本机需要重新配对。本机访问对方的权限不受影响。" :
        "只删除保存在本机的连接凭据，下次连接需要新邀请码。对方访问本机的授权不受影响。");
    if (!confirm(question, detail, guest ? "撤销授权" : "移除记录")) return;
    if (pc_remove(list, id)) {
        if (guest) end_access(id);
        pc_note(guest ? "已撤销该电脑的访问权限。" : "已从本机移除该电脑。");
    } else pc_note("操作失败，请检查配置目录权限。");
    reload_devices();
}

static void end_device(Device *device) {
    end_access(device->id);
    pc_note("已请求断开连接，保留配对。");
}

static void view_device(Device *device) {
    ui.view(device->id, device->name, (device->access & PC_CONTROL) != 0);
}

static void terminal_device(Device *device) {
    pc_note(pc_launch_terminal(device->id) ? "已在系统终端中发起直连。输入 exit 可退出远程会话。" :
        "无法启动系统终端。请检查 OpenSSH 客户端和终端程序。");
}

static GtkWidget *action_button(GtkWidget *line, const char *title, const char *image,
                                const char *css, GCallback action, Device *device) {
    GtkWidget *b = pack(line, symbol_button(image, title, css), FALSE);
    g_signal_connect_swapped(b, "clicked", action, device);
    return b;
}

static void device_row(GtkWidget *list, PcList direction, const char *id, GKeyFile *file) {
    Device *d = g_new0(Device, 1);
    d->id = g_strdup(id);
    d->name = g_key_file_get_string(file, "device", "name", NULL);
    d->access = g_key_file_get_integer(file, "device", "access", NULL);
    d->list = direction;
    gboolean guest = direction == PC_GUEST;
    gboolean desktop = guest && !strcmp(ui.desktop.id, id);
    gboolean shell = guest && !strcmp(ui.terminal.id, id);
    GtkWidget *panel = pack(list, style(column(0), "panel"), FALSE);
    GtkWidget *card = pack(panel, column(11), FALSE);
    inset(card, 16, 14);
    g_object_set_data_full(G_OBJECT(card), "computer", d, device_free);
    GtkWidget *line = pack(card, row(10), FALSE);
    pack(line, style(icon("computer-symbolic", 21), guest ? "guest-icon" : "computer-icon"), FALSE);
    GtkWidget *desc = pack(line, column(2), TRUE);
    GtkWidget *title = pack(desc, row(8), FALSE);
    GtkWidget *name = pack(title, label(d->name, "device-title"), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(name, d->name);
    GtkWidget *badge = pack(title, label(guest ? "对方访问本机" : "本机访问对方", "direction"), FALSE);
    if (guest) style(badge, "incoming");
    gtk_widget_set_tooltip_text(badge, guest ? "本机授予对方的权限。停止服务后仍保留。" :
        "上次配对时对方授予本机的权限。连接时以对方当前授权为准。");
    g_autofree char *record = g_strdup_printf("配对记录  %.12s", d->id);
    pack(desc, label(record, "desc"), FALSE);
    GtkWidget *remove = pack(line, style(button(guest ? "撤销授权" : "移除记录", "quiet"), "minor"), FALSE);
    g_signal_connect_swapped(remove, "clicked", G_CALLBACK(forget), d);
    gtk_widget_set_tooltip_text(remove, guest ? "断开并撤销对方访问本机的权限" : "只删除本机访问对方的凭据");

    desktop_access_row(card, d->access, ACCESS_SAVED);
    if (!guest) {
        GtkWidget *buttons = pack(card, row(9), FALSE);
        if (d->access & PC_VIEW) {
            GtkWidget *screen = action_button(buttons, d->access & PC_CONTROL ? "控制桌面" : "查看桌面",
                "video-display-symbolic", "blue", G_CALLBACK(view_device), d);
            gtk_widget_set_tooltip_text(screen, "F11 切换全屏");
        }
        if (d->access & PC_TERMINAL) {
            GtkWidget *terminal = action_button(buttons, "打开终端", "utilities-terminal-symbolic",
                d->access & PC_VIEW ? "aux" : "blue", G_CALLBACK(terminal_device), d);
            gtk_widget_set_tooltip_text(terminal, "使用本机系统终端连接对方");
        }
    } else if (desktop || shell) {
        GtkWidget *live = pack(card, row(6), FALSE);
        pack(live, style(label(desktop && shell ? "直连 · 桌面和终端" :
                               desktop ? "直连 · 桌面" : "直连 · 终端", "badge"), "running"), FALSE);
        GtkWidget *stop = button(desktop && shell ? "断开桌面和终端" : "断开连接", "stop");
        gtk_box_pack_end(GTK_BOX(live), style(stop, "minor"), FALSE, FALSE, 0);
        g_signal_connect_swapped(stop, "clicked", G_CALLBACK(end_device), d);
    }
}

static guint load_list(GtkWidget *list, PcList direction) {
    g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(list));
    for (GList *it = children; it; it = it->next) gtk_widget_destroy(it->data);
    g_autofree char *dir = pc_directory(direction);
    g_autoptr(GDir) files = g_dir_open(dir, 0, NULL);
    const char *item;
    guint n = 0;
    while (files && (item = g_dir_read_name(files))) {
        if (!g_str_has_suffix(item, ".ini") || strlen(item) != PC_ID + 4) continue;
        g_autofree char *id = g_strndup(item, PC_ID);
        g_autoptr(GKeyFile) file = pc_load(direction, id);
        if (!file) continue;
        device_row(list, direction, id, file);
        n++;
    }
    gtk_widget_show_all(list);
    return n;
}

static void reload_devices(void) {
    ui.remote_count = load_list(ui.remotes, PC_REMOTE);
    ui.guest_count = load_list(ui.guests, PC_GUEST);
    pc_phone_status(ui.phone, ui.pairing);
}

static void update_status(void) {
    gboolean stop = ui.terminal.ready || ui.managed;
    gtk_label_set_text(GTK_LABEL(ui.badge), ui.busy ? "处理中" : ui.terminal.ready ? "运行中" :
                       ui.managed ? "未就绪" : "未开启");
    gtk_widget_set_tooltip_text(ui.badge, ui.managed && !ui.terminal.ready ?
        "服务已启用，正在等待网络或服务启动。可停止后重新开启。" : NULL);
    GtkStyleContext *badge = gtk_widget_get_style_context(ui.badge);
    if (ui.terminal.ready) gtk_style_context_add_class(badge, "running");
    else gtk_style_context_remove_class(badge, "running");
    gtk_button_set_label(GTK_BUTTON(ui.start), stop ? "停止服务" : "开启服务");
    GtkStyleContext *button = gtk_widget_get_style_context(ui.start);
    gtk_style_context_remove_class(button, stop ? "aux" : "stop");
    gtk_style_context_add_class(button, stop ? "stop" : "aux");
    gtk_widget_set_sensitive(ui.start, !ui.busy);
    gtk_widget_set_sensitive(ui.invite, (ui.desktop.ready || ui.terminal.ready) && !ui.busy);
    gtk_widget_set_tooltip_text(ui.invite, ui.desktop.ready || ui.terminal.ready ?
        "选择桌面或终端访问权限" : "请先开启远程桌面或远程终端服务");
    gtk_widget_set_sensitive(ui.linger, !ui.busy && (ui.enabled || ui.lingering));
    gtk_button_set_label(GTK_BUTTON(ui.linger), !ui.lingering ? "设置" :
                         ui.enabled ? "已开启" : "仅账号驻留");
    gtk_widget_set_tooltip_text(ui.linger, ui.enabled ? "设置整个账号的开机驻留" :
        ui.lingering ? "账号已驻留。开启远程终端后才能在登录前连接。" : "请先开启远程终端");
}

static void set_probe(Probe *probe, const char *id) {
    if (!id && probe == &ui.terminal && probe->ready && !ui.busy) operate(CHECK_TERMINAL);
    probe->ready = id != NULL;
    const char *next = id ?: "-";
    if (strcmp(probe->id, next)) {
        g_strlcpy(probe->id, next, sizeof probe->id);
        ui.guest_count = load_list(ui.guests, PC_GUEST);
        pc_phone_status(ui.phone, ui.pairing);
    }
    update_status();
}

static gboolean got_status(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer data) {
    Probe *probe = data;
    char line[80] = {0};
    ssize_t n = recv(fd, line, sizeof line - 1, 0);
    close(fd);
    probe->watch = 0;
    const char *id = n > 6 && g_str_has_prefix(line, "ready ") ? line + 6 : NULL;
    set_probe(probe, id && (!strcmp(id, "-") || pc_id_valid(id)) ? id : NULL);
    return G_SOURCE_REMOVE;
}

static void clear_probe(Probe *probe) {
    if (!probe->watch) return;
    g_clear_handle_id(&probe->watch, g_source_remove);
    close(probe->fd);
}

static void probe_service(Probe *probe, unsigned role) {
    clear_probe(probe);
    int fd = pc_local_socket(role, FALSE);
    if (fd >= 0 && pc_send(fd, "?")) {
        probe->fd = fd;
        probe->watch = g_unix_fd_add(fd, G_IO_IN | G_IO_ERR | G_IO_HUP, got_status, probe);
    } else {
        if (fd >= 0) close(fd);
        set_probe(probe, NULL);
    }
}

static gboolean refresh_service(gpointer unused G_GNUC_UNUSED) {
    probe_service(&ui.desktop, PC_VIEW);
    probe_service(&ui.terminal, PC_TERMINAL);
    return G_SOURCE_CONTINUE;
}

static void finished(GObject *obj, GAsyncResult *result, gpointer data) {
    Operation op = GPOINTER_TO_INT(data);
    GSubprocess *p = G_SUBPROCESS(obj);
    g_autofree char *output = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(p, result, &output, NULL, NULL) &&
                  g_subprocess_get_successful(p);
    if (op == CHECK_LINGER || op == CHECK_TERMINAL) {
        if (ok && !ui.busy) {
            if (op == CHECK_LINGER) ui.lingering = !strcmp(g_strstrip(output), "yes");
            else {
                ServiceInfo state = service_parse_status(output);
                ui.managed = state.running || state.enabled;
                ui.enabled = state.enabled;
            }
        }
        update_status();
        return;
    }
    ui.busy = FALSE;
    if (op == ENABLE_TERMINAL || op == DISABLE_TERMINAL) {
        if (ok) ui.managed = ui.enabled = op == ENABLE_TERMINAL;
        if (!ok) pc_note("服务操作失败，请检查 systemd 用户服务和 afardesk-terminal.service。");
        else pc_note(op == ENABLE_TERMINAL ? "「远程终端」已启动。通过「添加设备 → 邀请电脑访问本机」授权。" :
                                       "「远程终端」已停止，桌面连接和配对均保留。");
    } else {
        if (ok) ui.lingering = op == ENABLE_LINGER;
        pc_note(!ok ? "无法修改开机设置，请检查系统授权。" : ui.lingering ?
                "已允许用户服务在开机后运行。已授权的终端无需登录图形桌面。" :
                "已关闭此账号的开机驻留。");
    }
    update_status();
    refresh_service(NULL);
}

static void operate(Operation op) {
    g_autoptr(GSubprocess) p = NULL;
    GSubprocessFlags flags = G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE;
    if (op == CHECK_LINGER)
        p = g_subprocess_new(flags, NULL, "loginctl", "show-user", g_get_user_name(),
                             "--property=Linger", "--value", NULL);
    else if (op == CHECK_TERMINAL)
        p = g_subprocess_new(flags, NULL, "systemctl", "--user", "--no-ask-password", "show",
                             "--property=ActiveState,UnitFileState", TERMINAL_UNIT, NULL);
    else if (op == ENABLE_TERMINAL || op == DISABLE_TERMINAL) {
        g_autofree char *unit = pc_sibling(TERMINAL_UNIT);
        const char *target = op == ENABLE_TERMINAL && unit && g_file_test(unit, G_FILE_TEST_IS_REGULAR) ?
                             unit : TERMINAL_UNIT;
        p = g_subprocess_new(flags, NULL, "systemctl", "--user", "--no-ask-password", "--now",
                             op == ENABLE_TERMINAL ? "enable" : "disable", target, NULL);
    } else p = g_subprocess_new(flags, NULL, "loginctl",
        op == ENABLE_LINGER ? "enable-linger" : "disable-linger", g_get_user_name(), NULL);
    if (!p) {
        if (op != CHECK_LINGER && op != CHECK_TERMINAL) pc_note("未找到 systemd 用户服务管理程序。");
        return;
    }
    if (op != CHECK_LINGER && op != CHECK_TERMINAL) {
        ui.busy = TRUE;
        update_status();
    }
    g_subprocess_communicate_utf8_async(p, NULL, NULL, finished, GINT_TO_POINTER(op));
}

static void toggle_service(void) {
    if (ui.busy) return;
    gboolean stop = ui.terminal.ready || ui.managed;
    if (!confirm(stop ? "停止远程终端？" : "开启远程终端？",
        stop ? "结束远程终端并关闭终端服务自启。桌面连接和设备配对均保留。" :
               "允许具有终端权限的电脑以你的账号执行命令。服务会在登录时自动启动，无需开启远程桌面。",
        stop ? "停止服务" : "开启服务")) return;
    operate(stop ? DISABLE_TERMINAL : ENABLE_TERMINAL);
}

static void toggle_linger(void) {
    gboolean disable = ui.lingering;
    if (!confirm(disable ? "关闭此账号的开机驻留？" : "允许登录前连接终端？",
        disable ? "关闭后，此账号的其他用户服务也可能在注销时停止。" :
        "将为此账号开启 systemd 驻留。此账号的用户服务会在开机后启动并在注销后继续运行。仅已授权终端的设备可连接，图形桌面仍需登录。",
        disable ? "关闭驻留" : "确认开启")) return;
    operate(disable ? DISABLE_LINGER : ENABLE_LINGER);
}

static void mapped(void) {
    reload_devices();
    refresh_service(NULL);
    operate(CHECK_TERMINAL);
    operate(CHECK_LINGER);
    if (!ui.refresh) ui.refresh = g_timeout_add_seconds(2, refresh_service, NULL);
}

static void unmapped(void) {
    g_clear_handle_id(&ui.refresh, g_source_remove);
    clear_probe(&ui.desktop);
    clear_probe(&ui.terminal);
}

void pc_ui_init(Desktop *desktop, PcView open_view) {
    ui = (Computers){.window = desktop->window, .note = desktop->status,
                     .start = desktop->terminal_btn, .badge = desktop->terminal_badge, .linger = desktop->linger_btn,
                     .counter = desktop->count, .phone_card = desktop->phone_card, .view = open_view,
                     .invite = desktop->invite_pc};
    g_signal_connect(desktop->add_pc, "clicked", G_CALLBACK(add_computer), NULL);
    ui.remotes = pack(desktop->devices, column(13), FALSE);
    ui.guests = pack(desktop->devices, column(13), FALSE);
    ui.empty = pack(desktop->devices, style(gtk_button_new(), "empty-device"), TRUE);
    g_signal_connect(ui.empty, "clicked", G_CALLBACK(add_computer), NULL);
    GtkWidget *empty = column(10);
    gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(ui.empty), empty);
    GtkWidget *image = pack(empty, style(icon("computer-symbolic", 28), "computer-icon"), FALSE);
    gtk_widget_set_halign(image, GTK_ALIGN_CENTER);
    GtkWidget *title = pack(empty, label("添加另一台电脑", "heading"), FALSE);
    gtk_label_set_xalign(GTK_LABEL(title), .5);
    GtkWidget *tip = description(empty, "使用对方的邀请码，连接远程桌面或终端。");
    gtk_label_set_xalign(GTK_LABEL(tip), .5);
    gtk_label_set_justify(GTK_LABEL(tip), GTK_JUSTIFY_CENTER);

    g_signal_connect(ui.start, "clicked", G_CALLBACK(toggle_service), NULL);
    g_signal_connect(ui.linger, "clicked", G_CALLBACK(toggle_linger), NULL);

    g_signal_connect_swapped(ui.invite, "clicked", G_CALLBACK(invite), NULL);
    g_signal_connect(desktop->home, "map", G_CALLBACK(mapped), NULL);
    g_signal_connect(desktop->home, "unmap", G_CALLBACK(unmapped), NULL);
    gtk_widget_show_all(ui.empty);
    gtk_widget_show_all(desktop->sidebar);
    reload_devices();
    update_status();
}
