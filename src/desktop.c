// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktop.h"
#include "computers.h"
#include "pairing.h"
#include "widgets.h"

#define ASSETS "/org/afardesk/"

static void theme(GtkWidget *window) {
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
    ui->ssh_menu = style(style(gtk_menu_button_new(), "minor"), "quiet");
    GtkWidget *title = row(7);
    pack(title, icon("utilities-terminal-symbolic", 16), FALSE);
    pack(title, gtk_label_new("SSH 连接"), FALSE);
    gtk_container_add(GTK_CONTAINER(ui->ssh_menu), title);
    gtk_widget_set_valign(ui->ssh_menu, GTK_ALIGN_CENTER);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(bar), ui->ssh_menu);
    GtkWidget *popover = style(gtk_popover_new(ui->ssh_menu), "desk-popover");
    GtkWidget *form = column(12);
    gtk_widget_set_size_request(form, 264, -1);
    inset(form, 18, 18);
    gtk_container_add(GTK_CONTAINER(popover), form);
    pack(form, label("连接到其他电脑", "heading"), FALSE);
    ui->address = pack(form, gtk_entry_new(), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->address), "用户名@主机 或 SSH 别名");
    ui->password = pack(form, gtk_entry_new(), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->password), "8 位会话码");
    gtk_entry_set_visibility(GTK_ENTRY(ui->password), FALSE);
    gtk_entry_set_max_length(GTK_ENTRY(ui->password), 8);
    ui->connect_btn = pack(form, button("连接", "blue"), FALSE);
    gtk_widget_show_all(form);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(ui->ssh_menu), popover);
}

const char *desktop_access_summary(unsigned mask) {
    if (!(mask & PC_VIEW)) return mask & PC_TERMINAL ? "仅限终端" : "等待授权";
    if (mask & PC_TERMINAL) return mask & PC_CONTROL ? "桌面可控 · 终端可用" : "桌面只读 · 终端可用";
    return mask & PC_CONTROL ? "可查看和控制桌面" : "仅可查看桌面";
}

static GtkWidget *permission_item(GtkWidget *box, const char *name) {
    GtkWidget *line = pack(box, row(14), FALSE);
    gtk_widget_set_size_request(line, -1, 31);
    pack(line, label(name, "secondary"), TRUE);
    return pack(line, label("", "permission"), FALSE);
}

static void permission(GtkWidget *item, gboolean allowed, AccessPhase phase) {
    const char *state = phase == ACCESS_PROPOSED ? (allowed ? "拟授权" : "不授予") :
                        !allowed ? "未授权" : phase == ACCESS_TEMPORARY ? "仅本次" : "已授权";
    gtk_label_set_text(GTK_LABEL(item), state);
    GtkStyleContext *css = gtk_widget_get_style_context(item);
    if (allowed) gtk_style_context_add_class(css, "allowed");
    else gtk_style_context_remove_class(css, "allowed");
}

void desktop_permissions(GtkWidget *box, unsigned mask, AccessPhase phase) {
    GtkWidget *list = pack(box, column(0), FALSE);
    permission(permission_item(list, "查看桌面"), mask & PC_VIEW, phase);
    permission(permission_item(list, "键鼠控制"), mask & PC_CONTROL, phase);
    permission(permission_item(list, "终端访问"), mask & PC_TERMINAL, phase);
}

void desktop_phone_access(Desktop *ui, unsigned mask, AccessPhase phase) {
    permission(ui->phone_view, mask & PC_VIEW, phase);
    permission(ui->phone_control, mask & PC_CONTROL, phase);
    const char *scope = phase == ACCESS_TEMPORARY ? "仅本次 · " :
                        phase == ACCESS_PROPOSED ? "拟授权 · " : "";
    g_autofree char *summary = g_strconcat(scope, desktop_access_summary(mask), NULL);
    gtk_label_set_text(GTK_LABEL(ui->phone_summary), summary);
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

GtkWidget *desktop_details(GtkWidget *line, const char *name, const char *direction) {
    GtkWidget *more = pack(line, style(style(gtk_menu_button_new(), "quiet"), "icon"), FALSE);
    gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(more), icon("view-more-horizontal-symbolic", 18));
    g_autofree char *tip = g_strdup_printf("%s · %s · 权限与管理", name, direction);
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
    ui->invitation = pack(line, column(10), FALSE);
    GtkWidget *tip = pack(ui->invitation, label("用手机打开 AfarDesk\n点「扫码添加电脑」", "secondary"), FALSE);
    gtk_widget_set_margin_top(tip, 5);
    GtkWidget *configure = pack(ui->invitation, style(button("共享设置", "aux"), "minor"), FALSE);
    gtk_widget_set_halign(configure, GTK_ALIGN_START);
    ui->path = pack(line, label("", "path"), FALSE);
    gtk_widget_set_valign(ui->path, GTK_ALIGN_CENTER);
    GtkWidget *actions = pack(line, row(10), FALSE);
    ui->share = pack(actions, style(button("显示二维码", "outline"), "minor"), FALSE);
    GtkWidget *box = ui->phone_menu = desktop_details(actions, "共享权限", "对方访问本机");
    ui->phone_detail = pack(box, label("", "desc"), FALSE);
    GtkWidget *list = pack(box, column(0), FALSE);
    ui->phone_view = permission_item(list, "查看桌面");
    ui->phone_control = permission_item(list, "键鼠控制");
    gtk_label_set_text(GTK_LABEL(permission_item(list, "终端访问")), "不支持");
    divider(box);
    ui->settings_btn = desktop_menu_action(box, "共享设置", "choice");
    ui->forget = desktop_menu_action(box, "解除配对", "stop");
    gtk_widget_set_tooltip_text(ui->forget, "请先停止手机共享，再解除配对");
    gtk_widget_show_all(box);

    g_signal_connect_swapped(configure, "clicked", G_CALLBACK(gtk_button_clicked), ui->settings_btn);
}

static GtkWidget *device_menu(Desktop *ui) {
    GtkWidget *add = style(gtk_menu_button_new(), "blue");
    GtkWidget *title = row(7);
    pack(title, icon("list-add-symbolic", 16), FALSE);
    pack(title, gtk_label_new("添加设备"), FALSE);
    gtk_container_add(GTK_CONTAINER(add), title);
    GtkWidget *menu = style(gtk_popover_new(add), "desk-popover");
    GtkWidget *choices = column(4);
    inset(choices, 7, 7);
    gtk_container_add(GTK_CONTAINER(menu), choices);
    ui->add_pc = pack(choices, symbol_button("computer-symbolic", "连接其他电脑", "choice"), FALSE);
    divider(choices);
    ui->invite_pc = pack(choices, symbol_button("list-add-symbolic", "邀请电脑访问本机", "choice"), FALSE);
    ui->add_phone = pack(choices, style(gtk_button_new(), "choice"), FALSE);
    GtkWidget *phone = row(7);
    pack(phone, icon("phone-symbolic", 16), FALSE);
    ui->phone_action = pack(phone, gtk_label_new("用手机连接本机"), FALSE);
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
    GtkWidget *arrow = label(incoming ? "↙" : "↗", "arrow");
    pack(heading, style(arrow, incoming ? "incoming" : "outgoing"), FALSE);
    pack(heading, label(title, "direction"), FALSE);
    return pack(*group, style(column(0), "panel"), FALSE);
}

static void devices(Desktop *ui) {
    GtkWidget *left = pack(ui->home, column(20), TRUE);
    gtk_widget_set_size_request(left, 400, -1);
    GtkWidget *header = pack(left, row(10), FALSE);
    pack(header, label("我的设备", "section-title"), FALSE);
    ui->count = pack(header, label("", "device-count"), FALSE);
    gtk_widget_set_tooltip_text(ui->count, "按访问方向统计配对记录。同名设备不会自动合并。");
    gtk_widget_set_valign(ui->count, GTK_ALIGN_CENTER);
    ui->add = device_menu(ui);
    gtk_box_pack_end(GTK_BOX(header), ui->add, FALSE, FALSE, 0);
    GtkWidget *scroll = ui->device_scroll = pack(left, gtk_scrolled_window_new(NULL, NULL), TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 310);
    ui->devices = column(22);
    gtk_container_add(GTK_CONTAINER(scroll), ui->devices);
    gtk_widget_set_margin_bottom(ui->devices, 4);
    ui->remotes = device_group(ui->devices, &ui->outgoing, "本机访问对方", FALSE);
    GtkWidget *incoming = device_group(ui->devices, &ui->incoming, "对方访问本机", TRUE);
    phone_card(ui, incoming);
    ui->phone_divider = divider(incoming);
    ui->guests = pack(incoming, column(0), FALSE);
}

static void startup_settings(Desktop *ui, GtkWidget *access) {
    ui->startup = pack(access, style(style(gtk_menu_button_new(), "quiet"), "startup"), FALSE);
    GtkWidget *title = row(12);
    pack(title, icon("preferences-system-symbolic", 18), FALSE);
    pack(title, label("启动设置", "row-title"), TRUE);
    pack(title, icon("go-next-symbolic", 13), FALSE);
    gtk_container_add(GTK_CONTAINER(ui->startup), title);
    GtkWidget *prefs = menu_content(ui->startup, 290);
    pack(prefs, label("启动设置", "heading"), FALSE);
    ui->login = setting_switch(setting(prefs, "avatar-default-symbolic", "登录后启动桌面服务", NULL),
                               "登录后启动桌面服务");
    divider(prefs);
    GtkWidget *line = setting(prefs, "system-shutdown-symbolic", "终端开机可用", "登录桌面前可连接");
    ui->linger_btn = pack(line, style(button("设置", "aux"), "minor"), FALSE);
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
    pack(os, label(using_wayland() ? "本机  ·  Linux / Wayland" : "本机  ·  Linux / X11", "system"), FALSE);
    GtkWidget *access = pack(card, column(0), FALSE);
    inset(access, 19, 8);
    GtkWidget *title = pack(access, label("本机服务", "heading"), FALSE);
    gtk_widget_set_margin_top(title, 10);
    ui->service_btn = service_line(access, "video-display-symbolic", "远程桌面", &ui->badge);
    gtk_widget_set_tooltip_text(ui->service_btn, "允许已授权的手机和电脑连接桌面");
    divider(access);
    ui->terminal_btn = service_line(access, "utilities-terminal-symbolic", "远程终端", &ui->terminal_badge);
    gtk_widget_set_tooltip_text(ui->terminal_btn, "允许已授权的电脑通过 P2P 连接系统终端");
    divider(access);
    startup_settings(ui, access);
}

static void settings(Desktop *ui) {
    ui->options = gtk_dialog_new_with_buttons("共享设置", GTK_WINDOW(ui->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT | GTK_DIALOG_USE_HEADER_BAR,
        "完成", GTK_RESPONSE_CLOSE, NULL);
    style(ui->options, "afardesk");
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
    gtk_widget_set_tooltip_text(ui->refresh, "刷新远程桌面服务状态");
    gtk_widget_set_margin_bottom(status, 8);
    divider(content);
    GtkWidget *access = setting(content, "input-mouse-symbolic", "允许远程控制", "允许使用鼠标和键盘");
    ui->renew = pack(access, style(button("更新授权", "aux"), "minor"), FALSE);
    gtk_widget_set_tooltip_text(ui->renew, "重新申请鼠标和键盘权限，保留手机配对");
    ui->allow = setting_switch(access, "允许远程控制");
    ui->paste_row = pack(content, column(0), FALSE);
    divider(ui->paste_row);
    ui->paste = setting_switch(setting(ui->paste_row, "edit-paste-symbolic", "中文兼容输入",
        "通过粘贴输入，会覆盖电脑剪贴板"), "中文兼容输入");
    divider(content);
    ui->remember = setting_switch(setting(content, "security-high-symbolic", "记住共享授权",
        "允许已配对的手机再次连接"), "记住共享授权");
    ui->direct_row = pack(content, column(0), FALSE);
    divider(ui->direct_row);
    ui->direct = setting_switch(setting(ui->direct_row, "network-transmit-receive-symbolic",
        "仅 P2P 直连", "不通过中继传输画面和操作"), "仅 P2P 直连");
    gtk_switch_set_active(GTK_SWITCH(ui->direct), TRUE);
    divider(content);
    GtkWidget *line = setting(content, "network-workgroup-symbolic", "连接方式", NULL);
    ui->transport = pack(line, gtk_combo_box_text_new(), FALSE);
    gtk_widget_set_valign(ui->transport, GTK_ALIGN_CENTER);
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->transport), "自动连接");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->transport), "自建中继");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->transport), "通过 SSH 共享");
    gtk_widget_set_tooltip_text(ui->transport, "自动连接使用 iroh 公共网络，无须填写中继地址");
    ui->relay = pack(content, gtk_entry_new(), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->relay), "中继地址，例如 relay.example.org:8443");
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
        path == PATH_DIRECT ? "P2P 直连" :
        path == PATH_RELAY ? "中继连接" :
        path == PATH_UNKNOWN ? "路径待确认" : "等待连接");
    gtk_widget_set_visible(ui->path, waiting || path != PATH_IDLE);
}

void desktop_service_status(GtkWidget *badge, const char *text, gboolean active) {
    gtk_label_set_text(GTK_LABEL(badge), text);
    GtkStyleContext *ctx = gtk_widget_get_style_context(badge);
    if (active) gtk_style_context_add_class(ctx, "running");
    else gtk_style_context_remove_class(ctx, "running");
}

Desktop desktop_new(void) {
    Desktop ui = {0};
    ui.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ui.window), "AfarDesk");
    gtk_window_set_default_size(GTK_WINDOW(ui.window), 896, 470);
    theme(ui.window);
    titlebar(&ui);
    GtkWidget *root = column(14);
    inset(root, 26, 23);
    gtk_widget_set_margin_bottom(root, 15);
    gtk_container_add(GTK_CONTAINER(ui.window), root);
    ui.home = pack(root, row(24), TRUE);
    devices(&ui);
    local_computer(&ui);
    settings(&ui);
    GtkWidget *foot = pack(root, row(9), FALSE);
    pack(foot, style(icon("security-high-symbolic", 16), "glyph"), FALSE);
    ui.status = pack(foot, label("电脑之间仅使用 P2P 直连。", "foot"), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(ui.status), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(ui.status), 55);
    gtk_label_set_selectable(GTK_LABEL(ui.status), TRUE);
    gtk_widget_show_all(root);
    gtk_widget_show_all(gtk_window_get_titlebar(GTK_WINDOW(ui.window)));
    gtk_widget_hide(ui.invitation);
    gtk_widget_hide(ui.qr_image);
    return ui;
}
