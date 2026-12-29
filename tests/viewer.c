// SPDX-License-Identifier: GPL-2.0-or-later
#define main afardesk_main
#include "../src/main.c"
#undef main

static gboolean started_test, received;
static const char *test_code;

static gboolean respond(gpointer response) {
    g_autoptr(GList) windows = gtk_window_list_toplevels();
    for (GList *it = windows; it; it = it->next) {
        if (GTK_IS_MESSAGE_DIALOG(it->data) && gtk_widget_get_visible(it->data)) {
            gtk_dialog_response(GTK_DIALOG(it->data), GPOINTER_TO_INT(response));
            return G_SOURCE_REMOVE;
        }
    }
    g_assert_not_reached();
}

static void approve_button(GtkWidget *button) {
    g_assert_true(gtk_widget_is_sensitive(button));
    g_idle_add(respond, GINT_TO_POINTER(GTK_RESPONSE_OK));
    if (GTK_IS_SWITCH(button)) gtk_switch_set_active(GTK_SWITCH(button), !checked(button));
    else gtk_button_clicked(GTK_BUTTON(button));
}

static GtkWidget *find_text(GtkWidget *widget, const char *text) {
    if (!gtk_widget_get_visible(widget)) return NULL;
    if (GTK_IS_LABEL(widget) && !strcmp(gtk_label_get_text(GTK_LABEL(widget)), text)) return widget;
    if (!GTK_IS_CONTAINER(widget)) return NULL;
    g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(widget));
    for (GList *it = children; it; it = it->next) {
        GtkWidget *found = find_text(it->data, text);
        if (found) return found;
    }
    return NULL;
}

static GtkWidget *computer_card(const char *action) {
    GtkWidget *widget = find_text(ui.devices, action);
    while (widget && !g_object_get_data(G_OBJECT(widget), "computer"))
        widget = gtk_widget_get_parent(widget);
    g_assert_nonnull(widget);
    return widget;
}

static void assert_permission(GtkWidget *menu, const char *name, const char *state) {
    GtkWidget *item = find_text(menu, name);
    g_assert_nonnull(item);
    g_assert_nonnull(find_text(gtk_widget_get_parent(item), state));
}

static GtkWidget *open_details(GtkWidget *row) {
    g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(row));
    for (GList *it = children; it; it = it->next) {
        if (!GTK_IS_MENU_BUTTON(it->data)) continue;
        GtkPopover *menu = gtk_menu_button_get_popover(GTK_MENU_BUTTON(it->data));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(it->data), TRUE);
        g_assert_true(gtk_widget_get_visible(GTK_WIDGET(menu)));
        return GTK_WIDGET(menu);
    }
    g_assert_not_reached();
}

static void switch_language(Language language) {
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.language_menu), TRUE);
    gtk_button_clicked(GTK_BUTTON(ui.languages[language]));
    g_assert_cmpint(language_preference(), ==, language);
#if PANGO_VERSION_CHECK(1, 44, 0)
    // Rebuilding the UI also replaces the entry and the share button's label.
    GtkWidget *share = gtk_bin_get_child(GTK_BIN(ui.share));
    PangoLayout *layouts[] = {
        gtk_label_get_layout(GTK_LABEL(ui.status)),
        gtk_entry_get_layout(GTK_ENTRY(ui.address)),
        gtk_label_get_layout(GTK_LABEL(share)),
    };
    for (guint i = 0; i < G_N_ELEMENTS(layouts); i++)
        g_assert_false(pango_context_get_round_glyph_positions(pango_layout_get_context(layouts[i])));
#endif
}

static void check_access(void) {
    GtkWidget *window = ui.window;
    gtk_entry_set_text(GTK_ENTRY(ui.address), "demo");
    message(MSG_unpaired);
    switch_language(LANG_ENGLISH);
    g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(ui.status)), ==, T(unpaired));
    g_assert_true(ui.window == window);
    g_assert_nonnull(find_text(ui.home, "My devices"));
    g_assert_nonnull(find_text(ui.outgoing, "Computers I can access"));
    g_assert_nonnull(find_text(ui.incoming, "Access to this computer"));
    assert_permission(ui.phone_menu, "Terminal access", "Not supported");
    g_assert_true(checked(ui.allow) && checked(ui.remember) && checked(ui.direct));
    switch_language(LANG_SYSTEM);
    g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(ui.status)), ==, T(unpaired));
    g_assert_cmpstr(gtk_entry_get_text(GTK_ENTRY(ui.address)), ==, "demo");
    g_assert_nonnull(find_text(ui.home, "我的设备"));
    g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(ui.count)), ==, "3");
    g_assert_true(gtk_widget_is_ancestor(ui.phone_card, ui.incoming));
    g_assert_true(gtk_widget_get_visible(ui.phone_divider));
    assert_permission(ui.phone_menu, "终端访问", "不支持");
    g_assert_nonnull(find_text(ui.phone_card, "可查看和控制桌面"));
    g_assert_nonnull(find_text(ui.outgoing, "本机访问对方"));
    g_assert_nonnull(find_text(ui.incoming, "对方访问本机"));

    GtkWidget *remote = computer_card("桌面只读 · 终端可用");
    g_assert_true(gtk_widget_is_ancestor(remote, ui.outgoing));
    g_assert_nonnull(find_text(remote, "查看桌面"));
    g_assert_null(find_text(remote, "控制桌面"));
    g_assert_nonnull(find_text(remote, "打开终端"));
    GtkWidget *details = open_details(remote);
    g_assert_nonnull(find_text(details, "本机访问对方"));
    assert_permission(details, "查看桌面", "已授权");
    assert_permission(details, "键鼠控制", "未授权");
    assert_permission(details, "终端访问", "已授权");
    g_assert_nonnull(find_text(details, "移除记录"));
    g_assert_null(find_text(details, "撤销授权"));
    gtk_popover_popdown(GTK_POPOVER(details));

    GtkWidget *guest = computer_card("仅限终端");
    g_assert_true(gtk_widget_is_ancestor(guest, ui.incoming));
    g_assert_null(find_text(guest, "打开终端"));
    details = open_details(guest);
    g_assert_nonnull(find_text(details, "对方访问本机"));
    assert_permission(details, "查看桌面", "未授权");
    assert_permission(details, "键鼠控制", "未授权");
    assert_permission(details, "终端访问", "已授权");
    g_assert_null(find_text(details, "移除记录"));
    approve_button(gtk_widget_get_ancestor(find_text(details, "撤销授权"), GTK_TYPE_BUTTON));
    g_assert_nonnull(find_text(ui.outgoing, "打开终端"));
    g_assert_false(gtk_widget_get_visible(ui.guests));
    g_assert_false(gtk_widget_get_visible(ui.phone_divider));
}

static gboolean check_service(gpointer unused G_GNUC_UNUSED) {
    static int step;
    if (!checked_service || action != SERVICE_CHECK) return G_SOURCE_CONTINUE;
    if (!gtk_widget_get_sensitive(ui.terminal_btn)) return G_SOURCE_CONTINUE;
    g_assert_true(service.available);
    g_assert_null(host);
    switch (step++) {
    case 0:
        g_assert_true(paired && can_restore && service.enabled && !service.running);
        g_assert_true(pc_has_computers());
        g_assert_true(gtk_widget_get_mapped(ui.phone_card));
        check_access();
        g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(ui.count)), ==, "2");
        gtk_button_clicked(GTK_BUTTON(ui.settings_btn));
        g_assert_true(gtk_widget_get_visible(ui.options));
        gtk_dialog_response(GTK_DIALOG(ui.options), GTK_RESPONSE_CLOSE);
        g_assert_false(gtk_widget_get_visible(ui.options));
        g_assert_true(checked(ui.direct));
        g_assert_false(gtk_widget_get_visible(ui.path));
        gtk_switch_set_active(GTK_SWITCH(ui.direct), FALSE);
        read_pairing(TRUE);
        g_assert_false(checked(ui.direct));
        gtk_switch_set_active(GTK_SWITCH(ui.direct), TRUE);
        read_pairing(TRUE);
        g_assert_true(checked(ui.direct) && can_restore);
        g_assert_true(gtk_widget_get_sensitive(ui.service_btn));
        g_assert_true(gtk_widget_get_visible(ui.paste_row));
        g_assert_false(checked(ui.paste));
        gtk_switch_set_active(GTK_SWITCH(ui.paste), TRUE);
        read_pairing(TRUE);
        g_assert_true(checked(ui.paste));
        gtk_switch_set_active(GTK_SWITCH(ui.service_btn), !checked(ui.service_btn));
        break;
    case 1:
        g_assert_true(service.running && checked(ui.service_btn) && checked(ui.login));
        g_assert_false(gtk_widget_get_sensitive(ui.direct));
        g_assert_true(gtk_widget_get_visible(ui.path));
        g_assert_nonnull(strstr(gtk_label_get_text(GTK_LABEL(ui.path)), "等待连接"));
        g_assert_false(gtk_widget_get_sensitive(ui.forget));
        g_assert_false(gtk_widget_get_sensitive(ui.allow));
        g_assert_false(gtk_widget_get_sensitive(ui.paste));
        gtk_switch_set_active(GTK_SWITCH(ui.login), FALSE);
        break;
    case 2:
        g_assert_true(service.running && !service.enabled);
        gtk_switch_set_active(GTK_SWITCH(ui.login), TRUE);
        break;
    case 3:
        g_assert_true(service.enabled);
        g_assert_true(g_file_set_contents("connected", "direct", -1, NULL));
        gtk_button_clicked(GTK_BUTTON(ui.refresh));
        break;
    case 4:
        if (service.path == PATH_IDLE) { step--; break; }
        g_assert_true(service.path == PATH_DIRECT);
        g_assert_nonnull(strstr(gtk_label_get_text(GTK_LABEL(ui.path)), "P2P 直连"));
        g_assert_true(g_file_set_contents("connected", "relay", -1, NULL));
        gtk_button_clicked(GTK_BUTTON(ui.refresh));
        break;
    case 5:
        if (service.path != PATH_RELAY) { step--; break; }
        g_assert_nonnull(strstr(gtk_label_get_text(GTK_LABEL(ui.path)), "中继连接"));
        g_assert_true(gtk_widget_get_visible(ui.share));
        gtk_button_clicked(GTK_BUTTON(ui.share));
        break;
    case 6:
        g_assert_true(service.running && service.path == PATH_IDLE);
        g_assert_nonnull(strstr(gtk_label_get_text(GTK_LABEL(ui.path)), "等待连接"));
        g_assert_false(gtk_widget_get_visible(ui.share));
        gtk_switch_set_active(GTK_SWITCH(ui.service_btn), !checked(ui.service_btn));
        break;
    case 7:
        g_assert_true(!service.running && service.enabled);
        g_assert_false(checked(ui.service_btn));
        assert_permission(ui.phone_menu, "查看桌面", "已授权");
        assert_permission(ui.phone_menu, "键鼠控制", "已授权");
        g_assert_true(gtk_widget_get_sensitive(ui.allow));
        gtk_switch_set_active(GTK_SWITCH(ui.login), FALSE);
        break;
    case 8:
        g_assert_false(service.installed);
        gtk_switch_set_active(GTK_SWITCH(ui.service_btn), !checked(ui.service_btn));
        break;
    case 9:
        g_assert_true(service.running && !service.enabled);
        g_assert_true(g_file_set_contents("connected", "paired", -1, NULL));
        gtk_button_clicked(GTK_BUTTON(ui.refresh));
        break;
    case 10:
        if (service.path == PATH_IDLE) { step--; break; }
        g_assert_true(service.path == PATH_UNKNOWN);
        g_assert_nonnull(strstr(gtk_label_get_text(GTK_LABEL(ui.path)), "路径待确认"));
        g_assert_nonnull(strstr(gtk_label_get_text(GTK_LABEL(ui.status)), "重启后台服务"));
        g_assert_false(gtk_widget_get_sensitive(ui.linger_btn));
        g_assert_false(checked(ui.terminal_btn));
        g_idle_add(respond, GINT_TO_POINTER(GTK_RESPONSE_CANCEL));
        gtk_switch_set_active(GTK_SWITCH(ui.terminal_btn), TRUE);
        g_assert_false(checked(ui.terminal_btn));
        approve_button(ui.terminal_btn);
        break;
    case 11:
        g_assert_true(checked(ui.terminal_btn));
        approve_button(ui.linger_btn);
        break;
    case 12:
        g_assert_cmpstr(gtk_button_get_label(GTK_BUTTON(ui.linger_btn)), ==, "已开启");
        approve_button(ui.terminal_btn);
        break;
    case 13:
        g_assert_true(service.running);
        g_assert_false(checked(ui.terminal_btn));
        g_assert_cmpstr(gtk_button_get_label(GTK_BUTTON(ui.linger_btn)), ==, "仅账号驻留");
        approve_button(ui.linger_btn);
        break;
    case 14:
        g_assert_false(gtk_widget_get_sensitive(ui.linger_btn));
        gtk_main_quit();
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static gboolean check_portal_error(gpointer unused G_GNUC_UNUSED) {
    if (!started_test) {
        g_assert_cmpint(route(), ==, CUSTOM);
        g_assert_true(checked(ui.direct));
        g_assert_false(gtk_widget_get_sensitive(ui.share));
        gtk_switch_set_active(GTK_SWITCH(ui.direct), FALSE);
        started_test = TRUE;
        gtk_button_clicked(GTK_BUTTON(ui.share));
        g_assert_nonnull(host);
    }
    if (host) return G_SOURCE_CONTINUE;
    g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(ui.status)), ==, T(host_modes));
    g_assert_true(gtk_widget_get_sensitive(ui.share));
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}

static gboolean check_pairing(gpointer unused G_GNUC_UNUSED) {
    static gboolean changed_policy;
    if (stopping) return G_SOURCE_CONTINUE;
    if (!started_test) {
        g_assert_nonnull(host);
        g_assert_true(offering);
        g_assert_cmpint(route(), ==, AUTOMATIC);
        g_assert_cmpint(checked(ui.direct), ==, !changed_policy);
        g_assert_false(gtk_widget_get_visible(ui.relay));
        g_assert_false(checked(ui.allow));
        g_assert_false(gtk_widget_get_visible(ui.paste_row));
        g_assert_false(checked(ui.remember));
        g_assert_nonnull(find_text(ui.phone_card, "拟授权 · 仅可查看桌面"));
        assert_permission(ui.phone_menu, "查看桌面", "拟授权");
        assert_permission(ui.phone_menu, "键鼠控制", "不授予");
        if (!gtk_widget_get_visible(ui.qr_image)) return G_SOURCE_CONTINUE;
        g_assert_nonnull(gtk_image_get_pixbuf(GTK_IMAGE(ui.qr_image)));
        if (!changed_policy) {
            GSubprocess *process = host;
            GdkPixbuf *qr = gtk_image_get_pixbuf(GTK_IMAGE(ui.qr_image));
            switch_language(LANG_ENGLISH);
            g_assert_true(host == process && offering && !stopping);
            g_assert_true(gtk_image_get_pixbuf(GTK_IMAGE(ui.qr_image)) == qr);
            g_assert_nonnull(find_text(ui.phone_card, "Proposed · View only"));
            switch_language(LANG_SYSTEM);
            g_assert_true(host == process && offering && !stopping);
            changed_policy = TRUE;
            gtk_switch_set_active(GTK_SWITCH(ui.direct), FALSE);
            g_assert_true(stopping);
            return G_SOURCE_CONTINUE;
        }
        started_test = TRUE;
        gtk_combo_box_set_active(GTK_COMBO_BOX(ui.transport), CUSTOM);
    }
    if (host) return G_SOURCE_CONTINUE;
    g_assert_false(gtk_widget_get_visible(ui.qr_image));
    g_assert_true(gtk_widget_get_visible(ui.relay));
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}

static gboolean check_frame(gpointer unused G_GNUC_UNUSED) {
    if (!started_test) {
        started_test = TRUE;
        gtk_entry_set_text(GTK_ENTRY(ui.address), "demo");
        gtk_entry_set_text(GTK_ENTRY(ui.password), test_code);
        gtk_button_clicked(GTK_BUTTON(ui.connect_btn));
        return TRUE;
    }
    if (!viewer) {
        gtk_main_quit();
        return FALSE;
    }
    if (vnc_display_get_width(VNC_DISPLAY(viewer)) != 320) return TRUE;
    g_autoptr(GdkPixbuf) frame = vnc_display_get_pixbuf(VNC_DISPLAY(viewer));
    if (!frame) return TRUE;
    const guchar *rgb = gdk_pixbuf_read_pixels(frame);
    if (rgb[0] > 220 && rgb[1] < 30 && rgb[2] < 30) {
        received = TRUE;
        gtk_window_close(GTK_WINDOW(session_window));
    }
    return TRUE;
}

int main(int argc, char **argv) {
    g_setenv("LANGUAGE", "zh_CN", TRUE);
    test_code = g_getenv("TEST_CODE");
    GSourceFunc check = test_code ? check_frame : check_pairing;
    if (g_getenv("TEST_PORTAL")) check = check_portal_error;
    if (g_getenv("TEST_SERVICE")) check = check_service;
    g_timeout_add(100, check, NULL);
    afardesk_main(argc, argv);
    return received != (g_getenv("EXPECT_FRAME") != NULL);
}
