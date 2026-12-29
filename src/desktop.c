// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktop.h"
#include "pairing.h"

#define ASSETS "/org/afardesk/"

static GtkWidget *style(GtkWidget *widget, const char *name) {
    gtk_style_context_add_class(gtk_widget_get_style_context(widget), name);
    return widget;
}

static GtkWidget *pack(GtkWidget *box, GtkWidget *widget, gboolean grow) {
    gtk_box_pack_start(GTK_BOX(box), widget, grow, grow, 0);
    return widget;
}

static GtkWidget *column(int gap) {
    return gtk_box_new(GTK_ORIENTATION_VERTICAL, gap);
}

static GtkWidget *row(int gap) {
    return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, gap);
}

static void inset(GtkWidget *widget, int horizontal, int vertical) {
    gtk_widget_set_margin_start(widget, horizontal);
    gtk_widget_set_margin_end(widget, horizontal);
    gtk_widget_set_margin_top(widget, vertical);
    gtk_widget_set_margin_bottom(widget, vertical);
}

static GtkWidget *label(const char *text, const char *name) {
    GtkWidget *widget = style(gtk_label_new(text), name);
    gtk_label_set_xalign(GTK_LABEL(widget), 0);
    return widget;
}

static GtkWidget *icon(const char *name, int size) {
    GtkWidget *image = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(image), size);
    gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
    return image;
}

static GtkWidget *button(const char *text, const char *name) {
    GtkWidget *b = style(gtk_button_new_with_label(text), name);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    return b;
}

static GtkWidget *setting(GtkWidget *box, const char *image, const char *title, const char *detail) {
    GtkWidget *line = pack(box, row(12), TRUE);
    gtk_widget_set_size_request(line, -1, detail ? 61 : 50);
    pack(line, style(icon(image, 18), "glyph"), FALSE);
    GtkWidget *labels = pack(line, column(2), TRUE);
    gtk_widget_set_valign(labels, GTK_ALIGN_CENTER);
    pack(labels, label(title, "row-title"), FALSE);
    if (detail) pack(labels, label(detail, "desc"), FALSE);
    return line;
}

static GtkWidget *setting_switch(GtkWidget *line, const char *name) {
    GtkWidget *toggle = pack(line, gtk_switch_new(), FALSE);
    gtk_widget_set_valign(toggle, GTK_ALIGN_CENTER);
    atk_object_set_name(gtk_widget_get_accessible(toggle), name);
    return toggle;
}

static void divider(GtkWidget *box) {
    pack(box, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE);
}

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
    ui->ssh_menu = style(gtk_menu_button_new(), "minor");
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

static void device_card(Desktop *ui, GtkWidget *parent) {
    GtkWidget *card = pack(parent, style(column(0), "panel"), TRUE);
    gtk_widget_set_size_request(card, 334, -1);
    ui->device = pack(card, column(0), TRUE);
    GtkWidget *sky = pack(ui->device, style(column(0), "landscape"), TRUE);
    gtk_widget_set_size_request(sky, -1, 186);
    ui->path = pack(sky, label("", "path"), FALSE);
    gtk_widget_set_halign(ui->path, GTK_ALIGN_START);
    gtk_widget_set_margin_top(ui->path, 18);
    gtk_widget_set_margin_start(ui->path, 18);
    GtkWidget *caption = pack(sky, column(4), TRUE);
    gtk_widget_set_valign(caption, GTK_ALIGN_END);
    inset(caption, 23, 22);
    GtkWidget *host = pack(caption, label(g_get_host_name(), "hostname"), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(host), PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(host, g_get_host_name());
    GtkWidget *os = pack(caption, row(7), FALSE);
    pack(os, icon("video-display-symbolic", 15), FALSE);
    pack(os, label(using_wayland() ? "本机   ·   Linux / Wayland" : "本机   ·   Linux / X11", "system"), FALSE);

    GtkWidget *paired = pack(ui->device, row(13), FALSE);
    inset(paired, 22, 22);
    pack(paired, style(icon("phone-symbolic", 24), "phone-icon"), FALSE);
    GtkWidget *text = pack(paired, column(4), TRUE);
    ui->phone = pack(text, label("Android 手机", "heading"), FALSE);
    ui->phone_detail = pack(text, label("尚未配对", "secondary"), FALSE);
    ui->forget = pack(paired, style(button("解除配对", "quiet"), "minor"), FALSE);

    ui->invitation = pack(card, column(8), TRUE);
    gtk_widget_set_valign(ui->invitation, GTK_ALIGN_CENTER);
    GtkWidget *scan = pack(ui->invitation, label("扫码配对", "heading"), FALSE);
    gtk_widget_set_halign(scan, GTK_ALIGN_CENTER);
    ui->qr_image = pack(ui->invitation, style(gtk_image_new(), "qr"), FALSE);
    gtk_widget_set_halign(ui->qr_image, GTK_ALIGN_CENTER);
    GtkWidget *tip = pack(ui->invitation, label("打开手机端 AfarDesk，点「扫码添加电脑」", "secondary"), FALSE);
    gtk_widget_set_halign(tip, GTK_ALIGN_CENTER);

    ui->share = pack(card, button("开始共享", "aux"), FALSE);
    ui->guide = pack(card, label("在手机上选择这台电脑，点「连接」", "guide"), FALSE);
    gtk_label_set_xalign(GTK_LABEL(ui->guide), .5);
    inset(ui->share, 22, 0);
    inset(ui->guide, 22, 0);
    gtk_widget_set_margin_bottom(ui->share, 22);
    gtk_widget_set_margin_bottom(ui->guide, 22);
}

static void service_card(Desktop *ui, GtkWidget *parent) {
    GtkWidget *card = pack(parent, style(column(0), "panel"), FALSE);
    GtkWidget *content = pack(card, column(0), FALSE);
    inset(content, 21, 17);
    gtk_widget_set_margin_bottom(content, 6);
    GtkWidget *line = pack(content, row(10), FALSE);
    pack(line, label("后台服务", "heading"), FALSE);
    ui->badge = pack(line, label("检测中", "badge"), FALSE);
    gtk_widget_set_valign(ui->badge, GTK_ALIGN_CENTER);
    ui->refresh = style(style(gtk_button_new(), "quiet"), "icon");
    gtk_container_add(GTK_CONTAINER(ui->refresh), icon("view-refresh-symbolic", 15));
    gtk_widget_set_tooltip_text(ui->refresh, "刷新服务状态");
    gtk_widget_set_valign(ui->refresh, GTK_ALIGN_CENTER);
    pack(line, ui->refresh, FALSE);
    ui->service_btn = button("开启服务", "blue");
    gtk_box_pack_end(GTK_BOX(line), ui->service_btn, FALSE, FALSE, 0);
    ui->service_note = pack(content, label("正在查询服务状态…", "secondary"), FALSE);
    gtk_label_set_line_wrap(GTK_LABEL(ui->service_note), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(ui->service_note), 26);
    gtk_widget_set_margin_top(ui->service_note, 8);
    gtk_widget_set_margin_bottom(ui->service_note, 15);
    divider(content);
    ui->login = setting_switch(setting(content, "system-shutdown-symbolic", "登录时自动启动", NULL), "登录时自动启动");
}

static void settings(Desktop *ui, GtkWidget *parent) {
    GtkWidget *card = pack(parent, style(column(0), "panel"), TRUE);
    GtkWidget *content = pack(card, column(0), TRUE);
    inset(content, 21, 18);
    gtk_widget_set_margin_bottom(content, 8);
    GtkWidget *heading = pack(content, label("共享设置", "heading"), FALSE);
    gtk_widget_set_margin_bottom(heading, 5);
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
}

void desktop_path(Desktop *ui, SessionPath path, gboolean waiting) {
    GtkStyleContext *style = gtk_widget_get_style_context(ui->path);
    gtk_style_context_remove_class(style, "direct");
    gtk_style_context_remove_class(style, "relay");
    if (path == PATH_DIRECT) gtk_style_context_add_class(style, "direct");
    if (path == PATH_RELAY) gtk_style_context_add_class(style, "relay");
    gtk_label_set_text(GTK_LABEL(ui->path),
        path == PATH_DIRECT ? "●  P2P 直连  ·  端到端加密" :
        path == PATH_RELAY ? "●  中继连接  ·  端到端加密" :
        path == PATH_UNKNOWN ? "●  已连接  ·  路径待确认" : "○  等待连接");
    gtk_widget_set_visible(ui->path, waiting || path != PATH_IDLE);
}

void desktop_badge(Desktop *ui, const char *text, gboolean active) {
    gtk_label_set_text(GTK_LABEL(ui->badge), text);
    GtkStyleContext *ctx = gtk_widget_get_style_context(ui->badge);
    if (active) gtk_style_context_add_class(ctx, "running");
    else gtk_style_context_remove_class(ctx, "running");
    GtkStyleContext *btn = gtk_widget_get_style_context(ui->service_btn);
    gtk_style_context_remove_class(btn, active ? "blue" : "stop");
    gtk_style_context_add_class(btn, active ? "stop" : "blue");
}

Desktop desktop_new(void) {
    Desktop ui = {0};
    ui.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ui.window), "AfarDesk");
    gtk_window_set_default_size(GTK_WINDOW(ui.window), 830, 512);
    theme(ui.window);
    titlebar(&ui);
    GtkWidget *root = column(16);
    inset(root, 24, 22);
    gtk_widget_set_margin_bottom(root, 15);
    gtk_container_add(GTK_CONTAINER(ui.window), root);
    ui.home = pack(root, row(18), TRUE);
    device_card(&ui, ui.home);
    GtkWidget *right = pack(ui.home, column(16), TRUE);
    gtk_widget_set_size_request(right, 390, -1);
    service_card(&ui, right);
    settings(&ui, right);
    GtkWidget *foot = pack(root, row(8), FALSE);
    pack(foot, style(icon("dialog-information-symbolic", 16), "glyph"), FALSE);
    ui.status = pack(foot, label("", "foot"), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(ui.status), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(ui.status), 55);
    gtk_label_set_selectable(GTK_LABEL(ui.status), TRUE);
    gtk_widget_show_all(root);
    gtk_widget_show_all(gtk_window_get_titlebar(GTK_WINDOW(ui.window)));
    gtk_widget_hide(ui.invitation);
    gtk_widget_hide(ui.qr_image);
    return ui;
}
