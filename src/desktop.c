// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktop.h"
#include "computers.h"
#include "pairing.h"
#include "widgets.h"

#define ASSETS "/org/afardesk/"

static void theme(GtkWidget *window) {
    gtk_icon_theme_add_resource_path(gtk_icon_theme_get_default(), ASSETS "icons");
    GdkRGBA color;
    gtk_style_context_get_color(gtk_widget_get_style_context(window), GTK_STATE_FLAG_NORMAL, &color);
    gboolean dark = color.red + color.green + color.blue > 1.5;
    g_autoptr(GtkCssProvider) provider = gtk_css_provider_new();
    gtk_css_provider_load_from_resource(provider, ASSETS "desktop.css");
    gtk_style_context_add_provider_for_screen(gtk_widget_get_screen(window),
        GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    if (dark) {
        g_autoptr(GtkCssProvider) colors = gtk_css_provider_new();
        gtk_css_provider_load_from_resource(colors, ASSETS "dark.css");
        gtk_style_context_add_provider_for_screen(gtk_widget_get_screen(window),
            GTK_STYLE_PROVIDER(colors), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    }
    style(window, "afardesk");
}

static void titlebar(Desktop *ui) {
    GtkWidget *bar = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(bar), TRUE);
    gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(bar), ":minimize,close");
    gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(bar), FALSE);
    gtk_window_set_titlebar(GTK_WINDOW(ui->window), bar);
    GtkWidget *brand = row(10);
    g_autoptr(GdkPixbuf) mark = gdk_pixbuf_new_from_resource_at_scale(ASSETS "afardesk.svg", 64, 64, TRUE, NULL);
    if (mark) {
        gtk_window_set_icon(GTK_WINDOW(ui->window), mark);
        g_autoptr(GdkPixbuf) small = gdk_pixbuf_scale_simple(mark, 32, 32, GDK_INTERP_BILINEAR);
        pack(brand, gtk_image_new_from_pixbuf(small), FALSE);
    }
    pack(brand, label("AfarDesk", "brand"), FALSE);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(bar), brand);
}

static GtkWidget *menu_content(GtkWidget *trigger, int width) {
    GtkWidget *popover = style(gtk_popover_new(trigger), "desk-popover");
    GtkWidget *box = column(8);
    inset(box, 16, 14);
    gtk_widget_set_size_request(box, width, -1);
    gtk_container_add(GTK_CONTAINER(popover), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(trigger), popover);
    return box;
}

static GtkWidget *header_menu(Desktop *ui, const char *symbol, const char *title) {
    GtkWidget *bar = gtk_window_get_titlebar(GTK_WINDOW(ui->window));
    GtkWidget *menu = style(style(gtk_menu_button_new(), "minor"), "quiet");
    GtkWidget *line = row(7);
    pack(line, icon(symbol, 16), FALSE);
    pack(line, label(title, NULL), FALSE);
    gtk_container_add(GTK_CONTAINER(menu), line);
    gtk_widget_set_valign(menu, GTK_ALIGN_CENTER);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(bar), menu);
    return menu;
}

static void ssh_menu(Desktop *ui) {
    ui->ssh_menu = header_menu(ui, "utilities-terminal-symbolic", T(ssh_connect));
    GtkWidget *form = menu_content(ui->ssh_menu, 264);
    gtk_box_set_spacing(GTK_BOX(form), 12);
    inset(form, 18, 18);
    pack(form, label(T(connect_title), "heading"), FALSE);
    ui->address = pack(form, text_entry(), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->address), T(ssh_host));
    ui->password = pack(form, text_entry(), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->password), T(session_code));
    gtk_entry_set_visibility(GTK_ENTRY(ui->password), FALSE);
    gtk_entry_set_max_length(GTK_ENTRY(ui->password), 8);
    ui->connect_btn = pack(form, button(T(connect), "blue"), FALSE);
    gtk_widget_show_all(form);
}

const char *desktop_access_summary(unsigned mask) {
    if (!(mask & PC_VIEW)) return mask & PC_TERMINAL ? T(terminal_only) : T(awaiting_access);
    if (mask & PC_TERMINAL) return mask & PC_CONTROL ? T(control_terminal) : T(view_terminal);
    return mask & PC_CONTROL ? T(desktop_control) : T(desktop_view);
}

static GtkWidget *permission_item(GtkWidget *box, const char *name) {
    GtkWidget *line = pack(box, row(14), FALSE);
    gtk_widget_set_size_request(line, -1, 31);
    pack(line, label(name, "secondary"), TRUE);
    return pack(line, label("", "permission"), FALSE);
}

static void permission(GtkWidget *item, gboolean allowed, AccessPhase phase) {
    const char *state = phase == ACCESS_PROPOSED ? (allowed ? T(proposed) : T(excluded)) :
                        !allowed ? T(denied) : phase == ACCESS_TEMPORARY ? T(temporary) : T(granted);
    gtk_label_set_text(GTK_LABEL(item), state);
    GtkStyleContext *css = gtk_widget_get_style_context(item);
    if (allowed) gtk_style_context_add_class(css, "allowed");
    else gtk_style_context_remove_class(css, "allowed");
}

void desktop_permissions(GtkWidget *box, unsigned mask, AccessPhase phase) {
    GtkWidget *list = pack(box, column(0), FALSE);
    permission(permission_item(list, T(view_desktop)), mask & PC_VIEW, phase);
    permission(permission_item(list, T(input_control)), mask & PC_CONTROL, phase);
    permission(permission_item(list, T(terminal_access)), mask & PC_TERMINAL, phase);
}

void desktop_phone_access(Desktop *ui, unsigned mask, AccessPhase phase) {
    permission(ui->phone_view, mask & PC_VIEW, phase);
    permission(ui->phone_control, mask & PC_CONTROL, phase);
    const char *scope = phase == ACCESS_TEMPORARY ? T(temporary_prefix) :
                        phase == ACCESS_PROPOSED ? T(proposed_prefix) : "";
    g_autofree char *summary = g_strconcat(scope, desktop_access_summary(mask), NULL);
    gtk_label_set_text(GTK_LABEL(ui->phone_summary), summary);
}

static void language_menu(Desktop *ui) {
    ui->language_menu = header_menu(ui, "web-browser-symbolic", T(language_code));
    gtk_widget_set_tooltip_text(ui->language_menu, T(language));
    atk_object_set_name(gtk_widget_get_accessible(ui->language_menu), T(language));
    GtkWidget *box = menu_content(ui->language_menu, 174);
    pack(box, label(T(language), "secondary"), FALSE);
    const char *labels[] = {T(follow_system), "English", "简体中文"};
    for (unsigned i = 0; i < LANG_COUNT; i++) {
        GtkWidget *item = ui->languages[i] = pack(box, style(gtk_button_new(), "choice"), FALSE);
        GtkWidget *line = row(12);
        gtk_container_add(GTK_CONTAINER(item), line);
        pack(line, label(labels[i], "row-title"), TRUE);
        if (language_preference() == i) pack(line, icon("object-select-symbolic", 16), FALSE);
        g_signal_connect_swapped(item, "clicked", G_CALLBACK(gtk_popover_popdown), gtk_widget_get_parent(box));
    }
    gtk_widget_show_all(box);
}

GtkWidget *desktop_details(GtkWidget *line, const char *name, const char *direction) {
    GtkWidget *more = pack(line, style(style(gtk_menu_button_new(), "quiet"), "icon"), FALSE);
    gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(more), icon("view-more-horizontal-symbolic", 18));
    g_autofree char *tip = g_strdup_printf(T(manage_hint), name, direction);
    gtk_widget_set_tooltip_text(more, tip);
    atk_object_set_name(gtk_widget_get_accessible(more), tip);
    GtkWidget *box = menu_content(more, 230);
    GtkWidget *heading = pack(box, column(3), FALSE);
    GtkWidget *title = pack(heading, label(name, "device-title"), FALSE);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 24);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(title, name);
    pack(heading, label(direction, "secondary"), FALSE);
    return box;
}

GtkWidget *desktop_menu_action(GtkWidget *box, const char *text, const char *css) {
    GtkWidget *action = pack(box, button(text, css), FALSE);
    g_signal_connect_swapped(action, "clicked", G_CALLBACK(gtk_popover_popdown), gtk_widget_get_parent(box));
    return action;
}

static void phone_card(Desktop *ui, GtkWidget *panel) {
    ui->phone_card = pack(panel, row(10), FALSE);
    inset(ui->phone_card, 16, 16);
    GtkWidget *phone = pack(ui->phone_card, style(icon("phone-symbolic", 21), "phone-icon"), FALSE);
    ui->qr_image = pack(ui->phone_card, style(gtk_image_new(), "qr"), FALSE);
    gtk_widget_set_margin_end(ui->qr_image, 10);
    gtk_widget_set_valign(ui->qr_image, GTK_ALIGN_CENTER);
    g_object_bind_property(ui->qr_image, "visible", phone, "visible", G_BINDING_INVERT_BOOLEAN);
    GtkWidget *line = ui->phone_line = pack(ui->phone_card, row(10), TRUE);
    gtk_widget_set_valign(line, GTK_ALIGN_CENTER);
    GtkWidget *name = pack(line, column(4), TRUE);
    gtk_widget_set_valign(name, GTK_ALIGN_CENTER);
    ui->phone = pack(name, label("", "device-title"), FALSE);
    ui->phone_summary = pack(name, label("", "secondary"), FALSE);
    gtk_label_set_line_wrap(GTK_LABEL(ui->phone_summary), TRUE);
    ui->invitation = pack(line, column(10), FALSE);
    GtkWidget *tip = pack(ui->invitation, label(T(phone_scan), "secondary"), FALSE);
    gtk_label_set_line_wrap(GTK_LABEL(tip), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(tip), 23);
    gtk_widget_set_margin_top(tip, 5);
    GtkWidget *configure = pack(ui->invitation, style(button(T(sharing_settings), "aux"), "minor"), FALSE);
    gtk_widget_set_halign(configure, GTK_ALIGN_START);
    ui->path = pack(line, label("", "path"), FALSE);
    gtk_widget_set_valign(ui->path, GTK_ALIGN_CENTER);
    GtkWidget *actions = pack(line, row(10), FALSE);
    ui->share = pack(actions, style(button(T(show_qr), "outline"), "minor"), FALSE);
    GtkWidget *box = ui->phone_menu = desktop_details(actions, T(sharing_access), T(incoming));
    ui->phone_detail = pack(box, label("", "desc"), FALSE);
    GtkWidget *list = pack(box, column(0), FALSE);
    ui->phone_view = permission_item(list, T(view_desktop));
    ui->phone_control = permission_item(list, T(input_control));
    gtk_label_set_text(GTK_LABEL(permission_item(list, T(terminal_access))), T(unsupported));
    divider(box);
    ui->settings_btn = desktop_menu_action(box, T(sharing_settings), "choice");
    ui->forget = desktop_menu_action(box, T(unpair), "stop");
    gtk_widget_set_tooltip_text(ui->forget, T(unpair_hint));
    gtk_widget_show_all(box);

    g_signal_connect_swapped(configure, "clicked", G_CALLBACK(gtk_button_clicked), ui->settings_btn);
}

static GtkWidget *device_menu(Desktop *ui) {
    GtkWidget *add = style(gtk_menu_button_new(), "blue");
    GtkWidget *title = row(7);
    pack(title, icon("list-add-symbolic", 16), FALSE);
    pack(title, label(T(add_device), NULL), FALSE);
    gtk_container_add(GTK_CONTAINER(add), title);
    GtkWidget *menu = style(gtk_popover_new(add), "desk-popover");
    GtkWidget *choices = column(4);
    inset(choices, 7, 7);
    gtk_container_add(GTK_CONTAINER(menu), choices);
    ui->add_pc = pack(choices, symbol_button("computer-symbolic", T(add_computer), "choice"), FALSE);
    divider(choices);
    ui->invite_pc = pack(choices, symbol_button("list-add-symbolic", T(invite_computer), "choice"), FALSE);
    ui->add_phone = pack(choices, style(gtk_button_new(), "choice"), FALSE);
    GtkWidget *phone = row(7);
    pack(phone, icon("phone-symbolic", 16), FALSE);
    ui->phone_action = pack(phone, label(T(add_phone), NULL), FALSE);
    gtk_container_add(GTK_CONTAINER(ui->add_phone), phone);
    g_signal_connect_swapped(ui->add_pc, "clicked", G_CALLBACK(gtk_popover_popdown), menu);
    g_signal_connect_swapped(ui->invite_pc, "clicked", G_CALLBACK(gtk_popover_popdown), menu);
    g_signal_connect_swapped(ui->add_phone, "clicked", G_CALLBACK(gtk_popover_popdown), menu);
    gtk_widget_show_all(choices);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(add), menu);
    return add;
}

static GtkWidget *device_group(GtkWidget *list, GtkWidget **group, const char *title, gboolean incoming) {
    *group = pack(list, column(9), FALSE);
    GtkWidget *heading = pack(*group, row(7), FALSE);
    GtkWidget *arrow = icon("afardesk-arrow-symbolic", 14);
    pack(heading, style(arrow, incoming ? "incoming" : "outgoing"), FALSE);
    pack(heading, label(title, "direction"), FALSE);
    return pack(*group, style(column(0), "panel"), FALSE);
}

static void devices(Desktop *ui) {
    GtkWidget *left = pack(ui->home, column(20), TRUE);
    gtk_widget_set_size_request(left, 400, -1);
    GtkWidget *header = pack(left, row(10), FALSE);
    pack(header, label(T(devices), "section-title"), FALSE);
    ui->count = pack(header, label("", "device-count"), FALSE);
    gtk_widget_set_tooltip_text(ui->count, T(count_hint));
    gtk_widget_set_valign(ui->count, GTK_ALIGN_CENTER);
    ui->add = device_menu(ui);
    gtk_box_pack_end(GTK_BOX(header), ui->add, FALSE, FALSE, 0);
    GtkWidget *scroll = ui->device_scroll = pack(left, gtk_scrolled_window_new(NULL, NULL), TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 310);
    ui->devices = column(22);
    gtk_container_add(GTK_CONTAINER(scroll), ui->devices);
    gtk_widget_set_margin_bottom(ui->devices, 4);
    ui->remotes = device_group(ui->devices, &ui->outgoing, T(outgoing), FALSE);
    GtkWidget *incoming = device_group(ui->devices, &ui->incoming, T(incoming), TRUE);
    phone_card(ui, incoming);
    ui->phone_divider = divider(incoming);
    ui->guests = pack(incoming, column(0), FALSE);
}

static void startup_settings(Desktop *ui, GtkWidget *access) {
    ui->startup = pack(access, style(style(gtk_menu_button_new(), "quiet"), "startup"), FALSE);
    GtkWidget *title = row(12);
    pack(title, icon("preferences-system-symbolic", 18), FALSE);
    pack(title, label(T(startup), "row-title"), TRUE);
    pack(title, icon("go-next-symbolic", 13), FALSE);
    gtk_container_add(GTK_CONTAINER(ui->startup), title);
    GtkWidget *prefs = menu_content(ui->startup, 290);
    pack(prefs, label(T(startup), "heading"), FALSE);
    ui->login = setting_switch(setting(prefs, "avatar-default-symbolic", T(desktop_login), NULL),
                               T(desktop_login));
    divider(prefs);
    GtkWidget *line = setting(prefs, "system-shutdown-symbolic", T(terminal_boot), T(before_login));
    ui->linger_btn = pack(line, style(button(T(configure), "aux"), "minor"), FALSE);
    g_signal_connect_swapped(ui->linger_btn, "clicked", G_CALLBACK(gtk_popover_popdown), gtk_widget_get_parent(prefs));
    gtk_widget_show_all(prefs);
}

static void local_computer(Desktop *ui) {
    GtkWidget *card = pack(ui->home, style(column(0), "panel"), FALSE);
    gtk_widget_set_size_request(card, 292, -1);
    gtk_widget_set_valign(card, GTK_ALIGN_START);
    GtkWidget *sky = pack(card, style(column(0), "landscape"), FALSE);
    gtk_widget_set_size_request(sky, -1, 156);
    GtkWidget *caption = pack(sky, column(4), TRUE);
    gtk_widget_set_valign(caption, GTK_ALIGN_END);
    inset(caption, 20, 17);
    GtkWidget *host = pack(caption, label(g_get_host_name(), "hostname"), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(host), PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(host, g_get_host_name());
    GtkWidget *os = pack(caption, row(7), FALSE);
    pack(os, icon("video-display-symbolic", 15), FALSE);
    pack(os, label(using_wayland() ? T(wayland) : T(x11), "system"), FALSE);
    GtkWidget *access = pack(card, column(0), FALSE);
    inset(access, 19, 8);
    GtkWidget *title = pack(access, label(T(local_services), "heading"), FALSE);
    gtk_widget_set_margin_top(title, 10);
    ui->service_btn = service_line(access, "video-display-symbolic", T(desktop), &ui->badge);
    gtk_widget_set_tooltip_text(ui->service_btn, T(desktop_hint));
    divider(access);
    ui->terminal_btn = service_line(access, "utilities-terminal-symbolic", T(terminal), &ui->terminal_badge);
    gtk_widget_set_tooltip_text(ui->terminal_btn, T(terminal_hint));
    divider(access);
    startup_settings(ui, access);
}

static void settings(Desktop *ui) {
    ui->options = gtk_dialog_new_with_buttons(T(sharing_settings), GTK_WINDOW(ui->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT | GTK_DIALOG_USE_HEADER_BAR,
        T(done), GTK_RESPONSE_CLOSE, NULL);
    style_dialog(ui->options);
    gtk_window_set_resizable(GTK_WINDOW(ui->options), FALSE);
    g_signal_connect_swapped(ui->settings_btn, "clicked", G_CALLBACK(gtk_window_present), ui->options);
    g_signal_connect_swapped(ui->options, "response", G_CALLBACK(gtk_widget_hide), ui->options);
    g_signal_connect(ui->options, "delete-event", G_CALLBACK(gtk_widget_hide_on_delete), NULL);
    GtkWidget *panel = pack(gtk_dialog_get_content_area(GTK_DIALOG(ui->options)), style(column(0), "panel"), TRUE);
    inset(panel, 14, 14);
    GtkWidget *content = pack(panel, column(0), TRUE);
    inset(content, 21, 12);
    gtk_widget_set_size_request(content, 344, -1);
    GtkWidget *status = pack(content, row(9), FALSE);
    ui->service_note = pack(status, label("", "secondary"), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(ui->service_note), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(ui->service_note), 23);
    ui->refresh = pack(status, symbol_button("view-refresh-symbolic", NULL, "quiet"), FALSE);
    gtk_widget_set_tooltip_text(ui->refresh, T(refresh_service));
    gtk_widget_set_margin_bottom(status, 8);
    divider(content);
    GtkWidget *access = setting(content, "input-mouse-symbolic", T(allow_control), T(control_hint));
    ui->renew = pack(access, style(button(T(renew), "aux"), "minor"), FALSE);
    gtk_widget_set_tooltip_text(ui->renew, T(renew_hint));
    ui->allow = setting_switch(access, T(allow_control));
    ui->paste_row = pack(content, column(0), FALSE);
    divider(ui->paste_row);
    ui->paste = setting_switch(setting(ui->paste_row, "edit-paste-symbolic", T(paste_input),
        T(paste_hint)), T(paste_input));
    divider(content);
    ui->remember = setting_switch(setting(content, "security-high-symbolic", T(remember),
        T(remember_hint)), T(remember));
    ui->direct_row = pack(content, column(0), FALSE);
    divider(ui->direct_row);
    ui->direct = setting_switch(setting(ui->direct_row, "network-transmit-receive-symbolic",
        T(direct_only), T(direct_hint)), T(direct_only));
    gtk_switch_set_active(GTK_SWITCH(ui->direct), TRUE);
    divider(content);
    GtkWidget *line = setting(content, "network-workgroup-symbolic", T(connection), NULL);
    ui->transport = pack(line, gtk_combo_box_text_new(), FALSE);
    gtk_widget_set_valign(ui->transport, GTK_ALIGN_CENTER);
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->transport), T(automatic));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->transport), T(custom_relay));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->transport), T(share_ssh));
    gtk_widget_set_tooltip_text(ui->transport, T(automatic_hint));
    ui->relay = pack(content, text_entry(), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->relay), T(relay_address));
    gtk_widget_set_margin_bottom(ui->relay, 9);
    gtk_widget_show_all(gtk_dialog_get_content_area(GTK_DIALOG(ui->options)));
}

void desktop_path(Desktop *ui, SessionPath path, gboolean waiting) {
    GtkStyleContext *style = gtk_widget_get_style_context(ui->path);
    gtk_style_context_remove_class(style, "direct");
    gtk_style_context_remove_class(style, "relay");
    if (path == PATH_DIRECT) gtk_style_context_add_class(style, "direct");
    if (path == PATH_RELAY) gtk_style_context_add_class(style, "relay");
    gtk_label_set_text(GTK_LABEL(ui->path),
        path == PATH_DIRECT ? T(direct) :
        path == PATH_RELAY ? T(relayed) :
        path == PATH_UNKNOWN ? T(unknown_route) : T(waiting));
    gtk_widget_set_visible(ui->path, waiting || path != PATH_IDLE);
}

gboolean desktop_confirm(const Desktop *ui, const char *title, const char *detail, const char *accept) {
    // The markup constructor escapes %s and leaves title sizing and weight to CSS.
    GtkWidget *dialog = gtk_message_dialog_new_with_markup(GTK_WINDOW(ui->window), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", title);
    style(gtk_message_dialog_get_message_area(GTK_MESSAGE_DIALOG(dialog)), "message");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", detail);
    gtk_dialog_add_buttons(GTK_DIALOG(dialog), T(cancel), GTK_RESPONSE_CANCEL, accept, GTK_RESPONSE_OK, NULL);
    style_dialog(dialog);
    int response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return response == GTK_RESPONSE_OK;
}

void desktop_message(Desktop *ui, MessageId notice) {
    ui->notice = notice;
    gtk_label_set_text(GTK_LABEL(ui->status), translate(notice));
}

void desktop_service_status(GtkWidget *badge, const char *text, gboolean active) {
    gtk_label_set_text(GTK_LABEL(badge), text);
    GtkStyleContext *ctx = gtk_widget_get_style_context(badge);
    if (active) gtk_style_context_add_class(ctx, "running");
    else gtk_style_context_remove_class(ctx, "running");
}

// Replace the translated controls inside the existing window. Restore the
// live inputs before connecting signals so a language change has no side effects.
static void restore_inputs(Desktop *ui, const Desktop *old) {
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->transport), gtk_combo_box_get_active(GTK_COMBO_BOX(old->transport)));
    gtk_entry_set_text(GTK_ENTRY(ui->relay), gtk_entry_get_text(GTK_ENTRY(old->relay)));
    gtk_entry_set_text(GTK_ENTRY(ui->address), gtk_entry_get_text(GTK_ENTRY(old->address)));
    gtk_entry_set_text(GTK_ENTRY(ui->password), gtk_entry_get_text(GTK_ENTRY(old->password)));
    gtk_switch_set_active(GTK_SWITCH(ui->direct), gtk_switch_get_active(GTK_SWITCH(old->direct)));
    gtk_switch_set_active(GTK_SWITCH(ui->allow), gtk_switch_get_active(GTK_SWITCH(old->allow)));
    gtk_switch_set_active(GTK_SWITCH(ui->remember), gtk_switch_get_active(GTK_SWITCH(old->remember)));
    gtk_switch_set_active(GTK_SWITCH(ui->paste), gtk_switch_get_active(GTK_SWITCH(old->paste)));
    if (gtk_widget_get_visible(old->qr_image)) {
        gtk_image_set_from_pixbuf(GTK_IMAGE(ui->qr_image), gtk_image_get_pixbuf(GTK_IMAGE(old->qr_image)));
        gtk_widget_show(ui->qr_image);
    }
    gtk_widget_destroy(old->options);
    gtk_widget_destroy(old->ssh_menu);
    gtk_widget_destroy(old->language_menu);
    gtk_widget_destroy(gtk_bin_get_child(GTK_BIN(old->window)));
}

Desktop desktop_new(const Desktop *previous) {
    Desktop ui = {0};
    if (previous) ui.window = previous->window;
    else {
        ui.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        gtk_window_set_title(GTK_WINDOW(ui.window), "AfarDesk");
        gtk_window_set_default_size(GTK_WINDOW(ui.window), 896, 470);
        theme(ui.window);
        titlebar(&ui);
    }
    ssh_menu(&ui);
    language_menu(&ui);
    GtkWidget *root = column(14);
    inset(root, 26, 23);
    gtk_widget_set_margin_bottom(root, 15);
    ui.home = pack(root, row(24), TRUE);
    devices(&ui);
    local_computer(&ui);
    settings(&ui);
    GtkWidget *foot = pack(root, row(9), FALSE);
    pack(foot, style(icon("security-high-symbolic", 16), "glyph"), FALSE);
    ui.notice = previous ? previous->notice : MSG_p2p_only;
    ui.status = pack(foot, label(translate(ui.notice), "foot"), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(ui.status), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(ui.status), 55);
    gtk_label_set_selectable(GTK_LABEL(ui.status), TRUE);
    gtk_widget_show_all(root);
    gtk_widget_show_all(gtk_window_get_titlebar(GTK_WINDOW(ui.window)));
    gtk_widget_hide(ui.invitation);
    gtk_widget_hide(ui.qr_image);
    if (previous) restore_inputs(&ui, previous);
    gtk_container_add(GTK_CONTAINER(ui.window), root);
    return ui;
}
