// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktop.h"
#include "widgets.h"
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

static void message(MessageId notice) {
    desktop_message(&ui, notice);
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

static MessageId host_message(int code) {
    switch (code) {
    case HOST_OK: return MSG_sharing_ended;
    case HOST_BUSY: return MSG_host_busy;
    case HOST_CONFIG: return MSG_host_config;
    case HOST_PORTAL: return MSG_host_portal;
    case HOST_PORTAL_MODES: return MSG_host_modes;
    case HOST_PERMISSION: return MSG_host_permission;
    case HOST_CONTROL: return MSG_host_control;
    case HOST_KEYBOARD: return MSG_host_keyboard;
    case HOST_DIRECT_ONLY: return MSG_host_direct_only;
    case HOST_CAPTURE: return MSG_host_capture;
    case HOST_RESOLUTION: return MSG_host_resolution;
    case HOST_PORT: return MSG_host_port;
    case HOST_NETWORK: return MSG_host_network;
    case HOST_PAIRING: return MSG_host_pairing;
    case HOST_NO_RESTORE: return MSG_host_no_restore;
    default: return MSG_host_failed;
    }
}

static void render_phone(SessionPath path) {
    gboolean ssh = route() == SSH;
    // Until the host confirms sharing, the switches describe proposed access.
    AccessPhase phase = foreground_ready ? (can_restore ? ACCESS_SAVED : ACCESS_TEMPORARY) :
                        host || ssh || !paired ? ACCESS_PROPOSED : ACCESS_SAVED;
    gboolean control = phase == ACCESS_SAVED ? saved_control : checked(ui.allow);
    unsigned access = phase == ACCESS_SAVED && !can_restore ? 0 : PC_VIEW | (control ? PC_CONTROL : 0);
    const char *detail = ssh ? T(ssh_temporary) :
        path != PATH_IDLE ? T(connected) :
        !paired ? T(scan_request) :
        phase == ACCESS_PROPOSED ? T(requesting) :
        phase == ACCESS_TEMPORARY ? T(paired_temporary) :
        can_restore ? T(paired_saved) : T(paired_pending);
    gtk_label_set_text(GTK_LABEL(ui.phone_action), paired ? T(manage_phone) : T(add_phone));
    gtk_label_set_text(GTK_LABEL(ui.phone), ssh ? T(ssh_sharing) : paired ? T(android_phone) : T(phone));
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
    const char *badge = !checked_service ? T(checking) : !available ? T(unavailable) : busy ? T(working) :
                        service.running ? T(running) : service.failed ? T(failed) : T(stopped);
    const char *note = !checked_service ? T(checking_service) :
        !available ? T(no_service) :
        in_call ? T(phone_sharing) :
        running && service.retrying ? T(relay_retry) :
        running ? T(stop_for_permissions) :
        service.phone_error ? translate(host_message(service.phone_error)) :
        blocked ? T(relay_blocked) :
        !paired ? T(pair_for_background) :
        ssh_mode ? T(select_phone_route) :
        !can_restore ? T(grant_after_start) :
        T(ready_to_start);
    desktop_service_status(ui.badge, badge, service.running);
    gtk_label_set_text(GTK_LABEL(ui.service_note), note);
    set_checked(ui.service_btn, action == SERVICE_START || handoff || (action != SERVICE_STOP && service.running));
    gtk_widget_set_sensitive(ui.service_btn, available && !busy && !stopping);
    gtk_widget_set_sensitive(ui.refresh, !busy);
    set_checked(ui.login, action == SERVICE_ENABLE || (action != SERVICE_DISABLE && service.enabled));
    gtk_widget_set_sensitive(ui.login, available && !busy);
    gtk_widget_set_tooltip_text(ui.login, T(desktop_login_hint));

    gtk_orientable_set_orientation(GTK_ORIENTABLE(ui.phone_line),
                                   qr ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_visible(ui.invitation, qr);
    pc_phone_status(paired, qr || offering || host || route() != AUTOMATIC);
    render_phone(path);
    gtk_widget_set_sensitive(ui.forget, !busy && !host && !running);
    gtk_widget_set_visible(ui.share, !running || host || in_call);
    gtk_widget_set_sensitive(ui.share, !stopping && (!busy || authorizing) && (checked_service || host) &&
                             (!blocked || host || in_call));
    set_button_text(GTK_BUTTON(ui.share), stopping || action == SERVICE_DISCONNECT ? T(ending) :
        in_call ? T(disconnect) :
        authorizing ? T(cancel_access) : offering ? T(cancel_pairing) : host ? T(stop_sharing) :
        !paired && !ssh_mode ? T(show_qr) : ssh_mode ? T(start_ssh) :
        service.running ? (can_restore ? T(retry_phone) : T(authorize_phone)) : T(share_once));
    gtk_widget_set_sensitive(ui.allow, editable);
    gtk_widget_set_visible(ui.paste_row, paired && checked(ui.allow) && !ssh_mode);
    gtk_widget_set_sensitive(ui.paste, editable && !host);
#ifndef HAVE_PORTAL_CLIPBOARD
    if (using_wayland()) {
        gtk_widget_set_sensitive(ui.paste, FALSE);
        gtk_widget_set_tooltip_text(ui.paste_row, T(no_clipboard));
    }
#endif
    gtk_widget_set_visible(ui.renew, available && !running && !host && using_wayland() &&
                           !ssh_mode && can_restore && checked(ui.allow));
    gtk_widget_set_sensitive(ui.renew, editable);
    gtk_widget_set_sensitive(ui.remember, editable && !ssh_mode);
    gtk_widget_set_visible(ui.direct_row, !ssh_mode);
    gtk_widget_set_sensitive(ui.direct, editable && !stopping);
    gtk_widget_set_tooltip_text(ui.direct_row, editable ? T(direct_details) : T(stop_for_direct));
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
        message(MSG_stop_for_remember);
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
        message(MSG_save_failed);
        return;
    }
    message(checked(ui.paste) ? MSG_paste_enabled : MSG_paste_disabled);
}

static void change_direct(void) {
    if (syncing) return;
    if (paired && !pairing_set_relay(!checked(ui.direct))) {
        read_pairing(FALSE);
        message(MSG_route_save_failed);
    } else if (offering) {
        // The transport policy must already be in force at the QR handshake.
        refresh_offer = TRUE;
        toggle_host();
    } else {
        message(checked(ui.direct) ? MSG_direct_enabled : MSG_direct_disabled);
    }
    render();
}

static void forget_phone(void) {
    if (host || (service.running && can_restore) ||
        !desktop_confirm(&ui, T(unpair_title), T(unpair_body), T(unpair))) return;
    if (pairing_forget(TRUE)) {
        set_checked(ui.remember, FALSE);
        set_checked(ui.allow, FALSE);
        set_checked(ui.direct, TRUE);
        message(MSG_unpaired);
    } else message(MSG_unpair_failed);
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
    if (fd < 0 || !pc_send(fd, "M")) message(MSG_restart_phone);
    else message(MSG_phone_saved);
    if (fd >= 0) close(fd);
}

static void renew_keyboard(void) {
    if (host || service.running || !checked(ui.allow) || !can_restore) return;
    if (desktop_confirm(&ui, T(renew_title), T(renew_body), T(renew_start))) start_host(RENEW_KEYBOARD);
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
        message(MSG_service_failed);
    } else if (previous == SERVICE_ENABLE || previous == SERVICE_DISABLE) {
        message(service.enabled ? MSG_login_enabled : MSG_login_disabled);
    } else if (!host && (initial || changed || previous != SERVICE_CHECK)) {
        if (service.failed) message(host_message(service.exit_code));
        else if (service.phone_error) message(host_message(service.phone_error));
        else if (service.running && service.needs_reload)
            message(MSG_service_updated);
        else if (service.running && service.path == PATH_UNKNOWN)
            message(MSG_unknown_path);
        else if (service.running && service.path != PATH_IDLE) message(MSG_service_live);
        else if (service.running) message(MSG_service_active);
        else if (paired) message(MSG_service_inactive);
        else if (pc_has_computers()) message(MSG_p2p_only);
        else message(MSG_default_view);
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
        message(offering ? MSG_qr_refresh : MSG_qr_expires);
    } else if (!strcmp(event, "authorize") && offering) {
        offering = FALSE;
        gtk_widget_hide(ui.qr_image);
        gtk_image_clear(GTK_IMAGE(ui.qr_image));
        message(MSG_phone_verified);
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
        message(checked(ui.remember) && !can_restore ? MSG_share_temporary :
                MSG_share_waiting);
    } else if (!strcmp(event, "retrying")) {
        temporary_path = PATH_IDLE;
        message(MSG_retrying);
    } else if (path != PATH_IDLE) {
        foreground_ready = TRUE;
        temporary_path = path;
        gtk_image_clear(GTK_IMAGE(ui.qr_image));
        gtk_widget_hide(ui.qr_image);
        read_pairing(FALSE);
        message(checked(ui.allow) ? MSG_phone_control : MSG_phone_view);
    }
    render();
}

static void show_ssh_code(const char *code) {
    g_autofree char *text = g_strdup_printf(T(ssh_active), checked(ui.allow) ? T(control) : T(view_only), code);
    gtk_label_set_text(GTK_LABEL(ui.status), text);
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
        show_ssh_code(line);
        g_object_set_data_full(G_OBJECT(host), "session-code", g_steal_pointer(&line), g_free);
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
            message(MSG_invalid_relay);
            return;
        }
        g_autoptr(GKeyFile) file = pairing_load();
        g_autofree char *saved = g_key_file_get_string(file, "pair", "relay", NULL);
        if (saved && strcmp(saved, server)) {
            message(MSG_select_original);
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
    if (!host) { offering = FALSE; message(MSG_launch_host_failed); return; }
    authorizing = mode == AUTHORIZE || mode == RENEW_KEYBOARD;
    render();
    message(offering ? MSG_generating_qr : MSG_waiting_permission);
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
        message(MSG_stopping_sharing);
        g_subprocess_send_signal(host, SIGTERM);
        return;
    }
    if (service.running && paired && route() != SSH) {
        if (can_restore) resume_phone();
        else if (desktop_confirm(&ui, T(authorize_title),
            checked(ui.allow) ? T(authorize_control) : T(authorize_view),
            T(grant_access))) {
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
        message(connected ? MSG_desktop_ended : MSG_desktop_failed);
        g_clear_pointer(&pc_name, g_free);
    } else message(connected ? MSG_ended : MSG_ssh_failed);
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
        g_strdup_printf(T(viewer_title), pc_name,
                        vnc_display_get_read_only(VNC_DISPLAY(viewer)) ? T(view_only) : T(control)) :
        g_strdup(T(ssh_connected));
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
        message(MSG_socket_failed);
        return;
    }
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_NONE);
    int output = dup(pair[1]);
    if (output < 0) {
        close(pair[0]);
        close(pair[1]);
        message(MSG_channel_failed);
        return;
    }
    g_subprocess_launcher_take_stdin_fd(launcher, pair[1]);
    g_subprocess_launcher_take_stdout_fd(launcher, output);
    viewer_process = g_subprocess_launcher_spawnv(launcher, args, NULL);
    if (!viewer_process) {
        close(pair[0]);
        message(pc ? MSG_proxy_failed : MSG_openssh_failed);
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
    gtk_window_set_title(GTK_WINDOW(session_window), T(viewer_connecting));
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
        message(MSG_ssh_required);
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

static void bind_dashboard(void);

static void change_language(GtkButton *button G_GNUC_UNUSED, gpointer data) {
    Language choice = GPOINTER_TO_INT(data);
    if (choice == language_preference()) return;
    if (!language_save(choice)) {
        message(MSG_save_language_failed);
        return;
    }
    ui = desktop_new(&ui);
    bind_dashboard();
    const char *code = host ? g_object_get_data(G_OBJECT(host), "session-code") : NULL;
    if (code) show_ssh_code(code);
}

static void bind_dashboard(void) {
    pc_ui_init(&ui, connect_computer);
    for (int i = 0; i < LANG_COUNT; i++)
        g_signal_connect(ui.languages[i], "clicked", G_CALLBACK(change_language), GINT_TO_POINTER(i));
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
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGPIPE, SIG_IGN);
    language_load();
    ui = desktop_new(NULL);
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
    bind_dashboard();
    gtk_widget_show(ui.window);
    service_watch(service_changed);
    if (!paired && !pc_has_computers() && route() == AUTOMATIC) start_host(SHARE);
    gtk_main();
    return 0;
}
