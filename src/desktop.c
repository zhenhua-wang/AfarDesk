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

static GtkWidget *permission_bar(GtkWidget *box) {
    GtkWidget *bar = pack(box, row(6), FALSE);
    gtk_box_set_homogeneous(GTK_BOX(bar), TRUE);
    return bar;
}

static GtkWidget *permission_label(GtkWidget *bar, const char *text) {
    GtkWidget *item = pack(bar, label(text, "permission"), TRUE);
    gtk_label_set_xalign(GTK_LABEL(item), .5);
    return item;
}

static void permission(GtkWidget *item, const char *name, gboolean allowed, AccessPhase phase) {
    const char *state = phase == ACCESS_PROPOSED ? (allowed ? "拟授权" : "不授予") :
                        !allowed ? "未授权" : phase == ACCESS_TEMPORARY ? "仅本次" : "已授权";
    g_autofree char *text = g_strconcat(name, "  ", state, NULL);
    gtk_label_set_text(GTK_LABEL(item), text);
    GtkStyleContext *css = gtk_widget_get_style_context(item);
    if (allowed) gtk_style_context_add_class(css, "allowed");
    else gtk_style_context_remove_class(css, "allowed");
}

void desktop_access_row(GtkWidget *box, unsigned mask, AccessPhase phase) {
    GtkWidget *bar = permission_bar(box);
    permission(permission_label(bar, ""), "查看桌面", mask & PC_VIEW, phase);
    permission(permission_label(bar, ""), "键鼠控制", mask & PC_CONTROL, phase);
    permission(permission_label(bar, ""), "终端访问", mask & PC_TERMINAL, phase);
}

void desktop_phone_access(Desktop *ui, unsigned mask, AccessPhase phase) {
    permission(ui->phone_view, "查看桌面", mask & PC_VIEW, phase);
    permission(ui->phone_control, "键鼠控制", mask & PC_CONTROL, phase);
}

static void phone_card(Desktop *ui) {
    ui->phone_card = pack(ui->devices, style(column(0), "panel"), FALSE);
    GtkWidget *body = pack(ui->phone_card, column(11), FALSE);
    inset(body, 16, 14);
    GtkWidget *head = pack(body, row(10), FALSE);
    pack(head, style(icon("phone-symbolic", 23), "phone-icon"), FALSE);
    GtkWidget *name = pack(head, column(3), TRUE);
    gtk_widget_set_valign(name, GTK_ALIGN_CENTER);
    GtkWidget *title = pack(name, row(8), FALSE);
    ui->phone = pack(title, label("Android 手机", "device-title"), FALSE);
    pack(title, style(label("对方访问本机", "direction"), "incoming"), FALSE);
    ui->phone_detail = pack(name, label("", "secondary"), FALSE);
    ui->path = pack(head, label("", "path"), FALSE);
    gtk_widget_set_valign(ui->path, GTK_ALIGN_CENTER);
    ui->forget = pack(head, style(button("解除配对", "quiet"), "minor"), FALSE);
    gtk_widget_set_tooltip_text(ui->forget, "解除手机配对");
    atk_object_set_name(gtk_widget_get_accessible(ui->forget), "解除手机配对");

    GtkWidget *bar = permission_bar(body);
    ui->phone_view = permission_label(bar, "");
    ui->phone_control = permission_label(bar, "");
    permission_label(bar, "终端访问  不支持");
    ui->invitation = pack(body, column(6), FALSE);
    ui->qr_image = pack(ui->invitation, style(gtk_image_new(), "qr"), FALSE);
    gtk_widget_set_halign(ui->qr_image, GTK_ALIGN_CENTER);
    GtkWidget *tip = pack(ui->invitation, label("在手机端点「扫码添加电脑」", "secondary"), FALSE);
    gtk_label_set_xalign(GTK_LABEL(tip), .5);
    GtkWidget *actions = pack(body, row(9), FALSE);
    ui->share = pack(actions, button("显示二维码", "blue"), FALSE);
    ui->settings_btn = pack(actions, symbol_button("preferences-system-symbolic", "共享设置", "aux"), FALSE);
    ui->guide = pack(actions, label("在手机端点「连接」", "secondary"), TRUE);
    gtk_label_set_xalign(GTK_LABEL(ui->guide), 1);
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

static void devices(Desktop *ui) {
    GtkWidget *left = pack(ui->home, column(14), TRUE);
    gtk_widget_set_size_request(left, 454, -1);
    GtkWidget *header = pack(left, row(10), FALSE);
    pack(header, label("我的设备", "section-title"), FALSE);
    ui->count = pack(header, style(label("", "badge"), "device-count"), FALSE);
    gtk_widget_set_tooltip_text(ui->count, "按访问方向统计配对记录。同名设备不会自动合并。");
    gtk_widget_set_valign(ui->count, GTK_ALIGN_CENTER);
    ui->add = device_menu(ui);
    gtk_box_pack_end(GTK_BOX(header), ui->add, FALSE, FALSE, 0);
    GtkWidget *scroll = ui->device_scroll = pack(left, gtk_scrolled_window_new(NULL, NULL), TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 390);
    ui->devices = column(13);
    gtk_container_add(GTK_CONTAINER(scroll), ui->devices);
    gtk_widget_set_margin_bottom(ui->devices, 6);
    phone_card(ui);
}

static void local_computer(Desktop *ui) {
    ui->sidebar = pack(ui->home, column(14), FALSE);
    gtk_widget_set_size_request(ui->sidebar, 358, -1);
    GtkWidget *header = pack(ui->sidebar, row(10), FALSE);
    gtk_widget_set_size_request(header, -1, 40);
    pack(header, label("本机服务", "section-title"), TRUE);
    pack(header, label("仅限已授权设备", "secondary"), FALSE);
    GtkWidget *card = pack(ui->sidebar, style(column(0), "panel"), FALSE);
    GtkWidget *sky = pack(card, style(column(0), "landscape"), FALSE);
    gtk_widget_set_size_request(sky, -1, 130);
    GtkWidget *caption = pack(sky, column(4), TRUE);
    gtk_widget_set_valign(caption, GTK_ALIGN_END);
    inset(caption, 20, 17);
    GtkWidget *host = pack(caption, label(g_get_host_name(), "hostname"), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(host), PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(host, g_get_host_name());
    GtkWidget *os = pack(caption, row(7), FALSE);
    pack(os, icon("video-display-symbolic", 15), FALSE);
    pack(os, label(using_wayland() ? "本机   ·   Linux / Wayland" : "本机   ·   Linux / X11", "system"), FALSE);
    GtkWidget *access = pack(card, column(0), FALSE);
    inset(access, 18, 5);
    ui->service_btn = service_line(access, "video-display-symbolic", "远程桌面", "允许手机和电脑连接", &ui->badge);
    gtk_widget_set_tooltip_text(ui->service_btn, "启停手机和电脑的远程桌面连接");
    divider(access);
    ui->terminal_btn = service_line(access, "utilities-terminal-symbolic", "远程终端",
                                    "仅已授权的电脑", &ui->terminal_badge);
    gtk_widget_set_tooltip_text(ui->terminal_btn, "启停通过 P2P 连接的系统终端");
    GtkWidget *startup = pack(ui->sidebar, style(column(0), "panel"), FALSE);
    access = pack(startup, column(0), FALSE);
    inset(access, 18, 12);
    pack(access, label("启动设置", "heading"), FALSE);
    ui->login = setting_switch(setting(access, "avatar-default-symbolic", "登录后启动桌面服务", NULL),
                               "登录后启动桌面服务");
    divider(access);
    GtkWidget *line = setting(access, "system-shutdown-symbolic", "终端开机可用", "登录桌面前可连接");
    ui->linger_btn = pack(line, style(button("设置", "quiet"), "minor"), FALSE);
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

void desktop_badge(Desktop *ui, const char *text, gboolean active) {
    gtk_label_set_text(GTK_LABEL(ui->badge), text);
    GtkStyleContext *ctx = gtk_widget_get_style_context(ui->badge);
    if (active) gtk_style_context_add_class(ctx, "running");
    else gtk_style_context_remove_class(ctx, "running");
    GtkStyleContext *btn = gtk_widget_get_style_context(ui->service_btn);
    gtk_style_context_remove_class(btn, active ? "aux" : "stop");
    gtk_style_context_add_class(btn, active ? "stop" : "aux");
}

Desktop desktop_new(void) {
    Desktop ui = {0};
    ui.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ui.window), "AfarDesk");
    gtk_window_set_default_size(GTK_WINDOW(ui.window), 890, 604);
    theme(ui.window);
    titlebar(&ui);
    GtkWidget *root = column(14);
    inset(root, 24, 21);
    gtk_widget_set_margin_bottom(root, 15);
    gtk_container_add(GTK_CONTAINER(ui.window), root);
    ui.home = pack(root, row(20), TRUE);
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
