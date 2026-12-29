// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/wayland-input.h"
#include "../src/keyboard.h"
#include <glib-unix.h>
#include <linux/input-event-codes.h>
#ifdef HAVE_LIBEI
#include <libeis.h>
#endif

static GString *events;
void mobile_paste_consumed(void) { g_assert_not_reached(); }
static const PointerSpace fallback = {320, 240};

static void position(double x, double y) {
    g_string_append_printf(events, "(%d,%d)", (int)x, (int)y);
}

static void button(int code, gboolean pressed) {
    g_assert_true(code == BTN_LEFT || code == BTN_RIGHT);
    g_string_append_c(events, pressed ? (code == BTN_LEFT ? 'L' : 'R') : '-');
}

// Stub only the portal boundary. No desktop, user session or capture is opened.
void xdp_session_pointer_position(XdpSession *session G_GNUC_UNUSED, guint node, double x, double y) {
    g_assert_cmpuint(node, ==, 17);
    position(x, y);
}

void xdp_session_pointer_button(XdpSession *session G_GNUC_UNUSED, int code, XdpButtonState state) {
    button(code, state == XDP_BUTTON_PRESSED);
}

void xdp_session_pointer_axis_discrete(XdpSession *session G_GNUC_UNUSED, XdpDiscreteAxis axis, int steps) {
    g_assert_cmpint(axis, ==, 0);
    g_string_append_printf(events, "W%d", steps);
}

static void wait_for(const char *expected) {
    gint64 deadline = g_get_monotonic_time() + G_USEC_PER_SEC;
    while (events->len < strlen(expected) && g_get_monotonic_time() < deadline) {
        g_main_context_iteration(NULL, FALSE);
        g_usleep(500);
    }
    g_assert_cmpstr(events->str, ==, expected);
    g_string_truncate(events, 0);
}

static void two_taps(WaylandInput *input) {
    wayland_input_tap(input, 0, 0, 1, fallback);
    wayland_input_tap(input, 65535, 65535, 4, fallback);
}

static void scroll_both_ways(WaylandInput *input) {
    g_assert_true(wayland_input_can_scroll(input));
    wayland_input_tap(input, 0, 0, 16, fallback);
    wayland_input_tap(input, 65535, 65535, 8, fallback);
}

#ifdef HAVE_LIBEI
static struct eis *server;
static struct eis_device *device;
static gboolean native_text;

int xdp_session_connect_to_eis(XdpSession *session G_GNUC_UNUSED, GError **error G_GNUC_UNUSED) {
    return eis_backend_fd_add_client(server);
}

static gboolean serve(int fd G_GNUC_UNUSED, GIOCondition condition G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED) {
    eis_dispatch(server);
    struct eis_event *event;
    while ((event = eis_get_event(server))) {
        switch (eis_event_get_type(event)) {
        case EIS_EVENT_CLIENT_CONNECT: {
            struct eis_client *client = eis_event_get_client(event);
            eis_client_connect(client);
            struct eis_seat *seat = eis_client_new_seat(client, "test");
            eis_seat_configure_capability(seat, EIS_DEVICE_CAP_POINTER_ABSOLUTE);
            eis_seat_configure_capability(seat, EIS_DEVICE_CAP_BUTTON);
            eis_seat_configure_capability(seat, EIS_DEVICE_CAP_SCROLL);
            eis_seat_configure_capability(seat, EIS_DEVICE_CAP_KEYBOARD);
#ifdef HAVE_LIBEI_TEXT
            if (native_text) eis_seat_configure_capability(seat, EIS_DEVICE_CAP_TEXT);
#endif
            eis_seat_add(seat);
            eis_seat_unref(seat);
            break;
        }
        case EIS_EVENT_SEAT_BIND:
            device = eis_seat_new_device(eis_event_get_seat(event));
            eis_device_configure_type(device, EIS_DEVICE_TYPE_VIRTUAL);
            eis_device_configure_name(device, "test");
            eis_device_configure_capability(device, EIS_DEVICE_CAP_POINTER_ABSOLUTE);
            eis_device_configure_capability(device, EIS_DEVICE_CAP_BUTTON);
            g_assert_true(eis_event_seat_has_capability(event, EIS_DEVICE_CAP_SCROLL));
            eis_device_configure_capability(device, EIS_DEVICE_CAP_SCROLL);
            eis_device_configure_capability(device, EIS_DEVICE_CAP_KEYBOARD);
#ifdef HAVE_LIBEI_TEXT
            if (native_text) {
                g_assert_true(eis_event_seat_has_capability(event, EIS_DEVICE_CAP_TEXT));
                eis_device_configure_capability(device, EIS_DEVICE_CAP_TEXT);
            }
#endif
            for (int i = 0; i < 2; i++) {
                struct eis_region *r = eis_device_new_region(device);
                eis_region_set_offset(r, i * 1692, 0);
                eis_region_set_size(r, 1692, 1128);
                eis_region_set_physical_scale(r, 4.0 / 3);
                eis_region_set_mapping_id(r, i ? "shared" : "other");
                eis_region_add(r);
                eis_region_unref(r);
            }
            eis_device_add(device);
            eis_device_resume(device);
            break;
        case EIS_EVENT_POINTER_MOTION_ABSOLUTE:
            position(eis_event_pointer_get_absolute_x(event), eis_event_pointer_get_absolute_y(event));
            break;
        case EIS_EVENT_BUTTON_BUTTON:
            button(eis_event_button_get_button(event), eis_event_button_get_is_press(event));
            break;
        case EIS_EVENT_SCROLL_DISCRETE:
            g_assert_cmpint(eis_event_scroll_get_discrete_dx(event), ==, 0);
            g_string_append_printf(events, "W%d", eis_event_scroll_get_discrete_dy(event));
            break;
        case EIS_EVENT_KEYBOARD_KEY:
            g_string_append_printf(events, "%c%u", eis_event_keyboard_get_key_is_press(event) ? '+' : '-',
                                   eis_event_keyboard_get_key(event));
            break;
#ifdef HAVE_LIBEI_TEXT
        case EIS_EVENT_TEXT_UTF8:
            g_string_append(events, eis_event_text_get_utf8(event));
            break;
#endif
        default:
            break;
        }
        eis_event_unref(event);
    }
    return G_SOURCE_CONTINUE;
}

static void await_device(WaylandInput *input, gboolean ready) {
    gint64 deadline = g_get_monotonic_time() + G_USEC_PER_SEC;
    while (wayland_input_ready(input) != ready && g_get_monotonic_time() < deadline) {
        g_main_context_iteration(NULL, FALSE);
        g_usleep(500);
    }
    g_assert_cmpint(wayland_input_ready(input), ==, ready);
}

static void test_ei(void) {
    server = eis_new(NULL);
    g_assert_cmpint(eis_setup_backend_fd(server), ==, 0);
    guint watch = g_unix_fd_add(eis_get_fd(server), G_IO_IN, serve, NULL);
    g_autoptr(GVariant) properties = g_variant_ref_sink(g_variant_new("{sv}", "mapping_id", g_variant_new_string("shared")));
    g_autoptr(GVariant) stream = g_variant_ref_sink(g_variant_new_array(G_VARIANT_TYPE("{sv}"), &properties, 1));
    WaylandInput *input = wayland_input_new(NULL, 17, stream, TRUE, NULL);
    await_device(input, TRUE);
    g_assert_true(wayland_input_can_type(input));
    wayland_input_tap(input, 0, 0, 1, fallback);
    wayland_input_type(input, 0, native_text ? "Az!中文🙂" : "Az!");
    wayland_input_type(input, KEY_ENTER, "");
    wait_for(native_text ? "(1692,0)L-Az!中文🙂+28-28" : "(1692,0)L-+42+30-30-42+44-44+42+2-2-42+28-28");
    two_taps(input);
    wait_for("(1692,0)L-(3383,1127)R-");
    scroll_both_ways(input);
    wait_for("(1692,0)W120(3383,1127)W-120");
    // Never complete a cancelled tap from a late compositor acknowledgement.
    two_taps(input);
    wayland_input_type(input, KEY_ENTER, "");
    wayland_input_cancel(input);
    wayland_input_tap(input, 32768, 32768, 4, fallback);
    wait_for("(1692,0)(2538,564)R-");
    eis_device_pause(device);
    await_device(input, FALSE);
    g_assert_false(wayland_input_can_type(input));
    g_assert_false(wayland_input_can_scroll(input));
    wayland_input_type(input, KEY_ENTER, "");
    two_taps(input);
    eis_device_resume(device);
    await_device(input, TRUE);
    two_taps(input);
    wait_for("(1692,0)L-(3383,1127)R-");
    wayland_input_free(input);
    g_source_remove(watch);
    eis_device_unref(device);
    eis_unref(server);
}
#endif

int main(void) {
    g_setenv("XKB_DEFAULT_LAYOUT", "us", TRUE);
    g_assert_true(keyboard_key_allowed(KEY_TAB));
    g_assert_false(keyboard_key_allowed(KEY_LEFTCTRL));
    g_assert_false(keyboard_key_allowed(KEY_PASTE));
    g_assert_false(keyboard_key_allowed(KEY_POWER));
    g_assert_true(keyboard_text_valid("Hi 中文🙂", strlen("Hi 中文🙂")));
    g_assert_false(keyboard_text_valid("", 0));
    g_assert_false(keyboard_text_valid("x", 4097));
    g_assert_false(keyboard_text_valid("\xff", 1));
    g_assert_false(keyboard_text_valid("x\0y", 3));
    g_assert_false(keyboard_text_valid("a\nb", 3));
    g_assert_false(keyboard_text_valid("\u2028", 3));
    events = g_string_new(NULL);
    g_autoptr(GVariant) empty = g_variant_ref_sink(g_variant_new_array(G_VARIANT_TYPE("{sv}"), NULL, 0));
    WaylandInput *input = wayland_input_new(NULL, 17, empty, FALSE, NULL);
    g_assert_false(wayland_input_can_type(input));
    wayland_input_type(input, KEY_TAB, "");
    two_taps(input);
    wait_for("(0,0)(0,0)L-(319,239)R-");
    scroll_both_ways(input);
    wait_for("(0,0)W1(319,239)W-1");
    two_taps(input);
    wayland_input_cancel(input);
    wayland_input_tap(input, 32768, 32768, 4, fallback);
    wait_for("(0,0)(160,120)R-");
    wayland_input_free(input);
#ifdef HAVE_LIBEI
    test_ei();
#ifdef HAVE_LIBEI_TEXT
    native_text = TRUE;
    test_ei();
#endif
#endif
    g_string_free(events, TRUE);
    return 0;
}
