// SPDX-License-Identifier: GPL-2.0-or-later
#define main afardesk_main
#include "../src/main.c"
#undef main

static gboolean started_test, received;
static const char *test_code;

static gboolean check_service(gpointer unused G_GNUC_UNUSED) {
    static int step;
    if (!checked_service || action != SERVICE_CHECK) return G_SOURCE_CONTINUE;
    g_assert_true(service.available);
    g_assert_null(host);
    switch (step++) {
    case 0:
        g_assert_true(paired && can_restore && service.enabled && !service.running);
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
        gtk_button_clicked(GTK_BUTTON(ui.service_btn));
        break;
    case 1:
        g_assert_true(service.running && checked(ui.login));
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
        gtk_button_clicked(GTK_BUTTON(ui.service_btn));
        break;
    case 7:
        g_assert_true(!service.running && service.enabled);
        g_assert_true(gtk_widget_get_sensitive(ui.allow));
        gtk_switch_set_active(GTK_SWITCH(ui.login), FALSE);
        break;
    case 8:
        g_assert_false(service.installed);
        gtk_button_clicked(GTK_BUTTON(ui.service_btn));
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
    g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(ui.status)), ==, host_message(HOST_PORTAL_MODES));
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
        if (!gtk_widget_get_visible(ui.qr_image)) return G_SOURCE_CONTINUE;
        g_assert_nonnull(gtk_image_get_pixbuf(GTK_IMAGE(ui.qr_image)));
        if (!changed_policy) {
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
    test_code = g_getenv("TEST_CODE");
    GSourceFunc check = test_code ? check_frame : check_pairing;
    if (g_getenv("TEST_PORTAL")) check = check_portal_error;
    if (g_getenv("TEST_SERVICE")) check = check_service;
    g_timeout_add(100, check, NULL);
    afardesk_main(argc, argv);
    return received != (g_getenv("EXPECT_FRAME") != NULL);
}
