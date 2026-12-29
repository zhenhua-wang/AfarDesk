// SPDX-License-Identifier: GPL-2.0-or-later
#include "wayland-input.h"
#include "keyboard.h"
#include "mobile.h"
#include <glib-unix.h>
#include <linux/input-event-codes.h>
#include <unistd.h>
#ifdef HAVE_LIBEI
#include <libei.h>
#endif

typedef struct {
    double x, y;
    int button;
    int scroll;
    guint key;
    gsize offset;
    char text[];
} Action;

// Owned by one portal session. All operations run on the host main loop.
struct WaylandInput {
    XdpSession *session;
    GDBusConnection *bus;
    char *session_path;
    guint node, timer;
    gboolean positioned;
    gboolean keyboard_allowed, keyboard_started;
#ifdef HAVE_PORTAL_CLIPBOARD
    char *selection;
    gboolean owns_selection, paste_sent;
#endif
    Keyboard keyboard;
    GQueue pending;
#ifdef HAVE_LIBEI
    struct ei *ei;
    struct ei_device *device;
    struct ei_device *keys, *text;
    struct ei_region *region;
    struct ei_ping *motion;
    char *mapping;
    guint watch, sequence;
    gint64 keyboard_deadline;
#endif
};

static gboolean send_next(gpointer data);

#ifdef HAVE_PORTAL_CLIPBOARD
static const char *plain_text[] = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", NULL};

static void selection_changed(XdpSession *session G_GNUC_UNUSED, char **types G_GNUC_UNUSED,
                              gboolean owned, WaylandInput *input) {
    input->owns_selection = owned;
    Action *action = g_queue_peek_head(&input->pending);
    if (owned && action && action->key == KEY_PASTE && action->offset && input->timer) {
        g_clear_handle_id(&input->timer, g_source_remove);
        input->timer = g_idle_add(send_next, input);
    }
}

static void transfer(XdpSession *session, const char *type, guint serial, WaylandInput *input) {
    gboolean ok = FALSE;
    if (input->selection && g_strv_contains(plain_text, type)) {
        int fd = xdp_session_selection_write(session, serial);
        if (fd >= 0) {
            // One validated commit fits in a Linux pipe's atomic write limit.
            size_t size = strlen(input->selection);
            ok = write(fd, input->selection, size) == (ssize_t)size;
            close(fd);
        }
    }
    xdp_session_selection_write_done(session, serial, ok);
    if (ok && input->paste_sent) mobile_paste_consumed();
}

static void paste_text(WaylandInput *input, Action *action) {
    if (!xdp_session_is_clipboard_enabled(input->session)) return;
    // Never paste the previous owner's data. Wait for the compositor to
    // acknowledge our offer, leaving the main loop free to handle transfers.
    if (!action->offset) {
        g_free(input->selection);
        input->selection = g_strdup(action->text);
        input->owns_selection = input->paste_sent = FALSE;
        action->offset = 1;
        input->timer = g_timeout_add(500, send_next, input);
        xdp_session_set_selection(input->session, plain_text);
    } else if (input->owns_selection) {
        keyboard_paste(&input->keyboard);
        input->paste_sent = TRUE;
    } else g_clear_pointer(&input->selection, g_free);
}
#endif

// Legacy portals may dispatch concurrent Notify* calls on different workers.
// Wait for each state transition before sending the next one.
static gboolean notify(WaylandInput *input, const char *method, guint code, gboolean down) {
    g_autoptr(GVariant) reply = g_dbus_connection_call_sync(input->bus,
        "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.RemoteDesktop", method,
        g_variant_new("(oa{sv}iu)", input->session_path, NULL, (int)code, (guint)down),
        G_VARIANT_TYPE_UNIT, G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
    return reply != NULL;
}

void wayland_input_cancel(WaylandInput *input) {
    if (!input) return;
    g_clear_handle_id(&input->timer, g_source_remove);
#ifdef HAVE_PORTAL_CLIPBOARD
    g_clear_pointer(&input->selection, g_free);
#endif
#ifdef HAVE_LIBEI
    g_clear_pointer(&input->motion, ei_ping_unref);
#endif
    g_queue_clear_full(&input->pending, g_free);
}

static gboolean click(gpointer data) {
    WaylandInput *input = data;
    input->timer = 0;
    g_autofree Action *tap = g_queue_pop_head(&input->pending);
    if (tap->scroll) {
#ifdef HAVE_LIBEI
        if (input->ei) {
            // libei uses 120 units per wheel notch.
            ei_device_scroll_discrete(input->device, 0, 120 * tap->scroll);
            ei_device_frame(input->device, ei_now(input->ei));
        } else
#endif
            wayland_scroll(input->session, tap->scroll);
    } else {
#ifdef HAVE_LIBEI
        if (input->ei) {
            ei_device_button_button(input->device, tap->button, true);
            ei_device_frame(input->device, ei_now(input->ei));
            ei_device_button_button(input->device, tap->button, false);
            ei_device_frame(input->device, ei_now(input->ei));
        } else
#endif
        if (input->bus) {
            notify(input, "NotifyPointerButton", tap->button, TRUE);
            notify(input, "NotifyPointerButton", tap->button, FALSE);
        } else {
            xdp_session_pointer_button(input->session, tap->button, XDP_BUTTON_PRESSED);
            xdp_session_pointer_button(input->session, tap->button, XDP_BUTTON_RELEASED);
        }
    }
    send_next(input);
    return G_SOURCE_REMOVE;
}

static void emit_key(gpointer data, guint code, gboolean down) {
    WaylandInput *input = data;
#ifdef HAVE_LIBEI
    if (input->ei) {
        ei_device_keyboard_key(input->keys, code, down);
        ei_device_frame(input->keys, ei_now(input->ei));
        return;
    }
#endif
    if ((input->keyboard_allowed || !down) && !notify(input, "NotifyKeyboardKeycode", code, down))
        input->keyboard_allowed = FALSE;
}

static void send_keyboard(WaylandInput *input, Action *action) {
    if (!wayland_input_can_type(input)) return;
#ifdef HAVE_LIBEI_TEXT
    if (input->text && !action->key) {
        ei_device_text_utf8(input->text, action->text);
        ei_device_frame(input->text, ei_now(input->ei));
        return;
    }
#endif
    if (input->bus && !input->keyboard_started) {
        // Mutter creates the legacy virtual keyboard on its first event.
        // Let it establish focus with an unmapped key before the first stroke.
        input->keyboard_started = TRUE;
        notify(input, "NotifyKeyboardKeycode", KEY_UNKNOWN, TRUE);
        notify(input, "NotifyKeyboardKeycode", KEY_UNKNOWN, FALSE);
        input->timer = g_timeout_add(40, send_next, input);
        return;
    }
#ifdef HAVE_PORTAL_CLIPBOARD
    if (action->key == KEY_PASTE) {
        paste_text(input, action);
        return;
    }
#endif
    if (action->key || !input->bus) {
        keyboard_send(&input->keyboard, action->key, action->text);
        return;
    }
    // Yield between legacy calls so a long commit stays cancellable.
    const char *p = action->text + action->offset;
    keyboard_character(&input->keyboard, g_utf8_get_char(p));
    const char *end = g_utf8_next_char(p);
    if (*end) {
        action->offset = end - action->text;
        input->timer = g_idle_add(send_next, input);
    }
}

static gboolean send_next(gpointer data) {
    WaylandInput *input = data;
    input->timer = 0;
    // A text commit must not overtake the tap that focuses its destination.
    Action *tap;
    while ((tap = g_queue_peek_head(&input->pending)) && !tap->button && !tap->scroll) {
        send_keyboard(input, tap);
        if (input->timer) return G_SOURCE_REMOVE;
        g_free(g_queue_pop_head(&input->pending));
    }
    if (!tap) return G_SOURCE_REMOVE;
#ifdef HAVE_LIBEI
    if (input->ei) {
        ei_device_pointer_motion_absolute(input->device, tap->x, tap->y);
        ei_device_frame(input->device, ei_now(input->ei));
        // Wait for the compositor to process the motion before sending a button.
        input->motion = ei_new_ping(input->ei);
        ei_ping(input->motion);
        return G_SOURCE_REMOVE;
    }
#endif
    xdp_session_pointer_position(input->session, input->node, tap->x, tap->y);
    // Mutter can consume the first motion when creating its virtual pointer.
    // Reassert just that position, never the button, on the legacy portal.
    if (!input->positioned) {
        input->positioned = TRUE;
        input->timer = g_timeout_add(6, send_next, input);
    } else {
        // Notify* has no motion acknowledgement. Allow time for pointer focus.
        input->timer = g_timeout_add(16, click, input);
    }
    return G_SOURCE_REMOVE;
}

#ifdef HAVE_LIBEI
static void load_keymap(Keyboard *keyboard, struct ei_device *device) {
    struct ei_keymap *map = ei_device_keyboard_get_keymap(device);
    if (!map || ei_keymap_get_type(map) != EI_KEYMAP_TYPE_XKB) return;
    size_t size = ei_keymap_get_size(map);
    if (!size || size > 4 * 1024 * 1024) return;
    g_autofree char *data = g_malloc0(size + 1);
    if (pread(ei_keymap_get_fd(map), data, size, 0) != (ssize_t)size) return;
    struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!ctx) return;
    keyboard->map = xkb_keymap_new_from_string(ctx, data, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    xkb_context_unref(ctx);
}

static void resume_device(WaylandInput *input, struct ei_device *device) {
    if (input->keyboard_allowed && !input->keys && ei_device_has_capability(device, EI_DEVICE_CAP_KEYBOARD)) {
        input->keys = ei_device_ref(device);
        load_keymap(&input->keyboard, device);
        ei_device_start_emulating(device, ++input->sequence);
    }
#ifdef HAVE_LIBEI_TEXT
    if (input->keyboard_allowed && !input->text && ei_device_has_capability(device, EI_DEVICE_CAP_TEXT)) {
        input->text = ei_device_ref(device);
        if (device != input->keys) ei_device_start_emulating(device, ++input->sequence);
    }
#endif
    if (input->device || !ei_device_has_capability(device, EI_DEVICE_CAP_POINTER_ABSOLUTE) ||
        !ei_device_has_capability(device, EI_DEVICE_CAP_BUTTON)) return;
    struct ei_region *region;
    for (size_t i = 0; (region = ei_device_get_region(device, i)); i++) {
        if (g_strcmp0(ei_region_get_mapping_id(region), input->mapping)) continue;
        input->region = region;
        input->device = ei_device_ref(device);
        if (device != input->keys && device != input->text) ei_device_start_emulating(device, ++input->sequence);
        return;
    }
}

static void pause_device(WaylandInput *input, struct ei_device *device) {
    if (device && device != input->device && device != input->keys && device != input->text) return;
    wayland_input_cancel(input);
    if (!device || device == input->text) g_clear_pointer(&input->text, ei_device_unref);
    if (!device || device == input->device) {
        input->region = NULL;
        g_clear_pointer(&input->device, ei_device_unref);
    }
    if (!device || device == input->keys) {
        g_clear_pointer(&input->keys, ei_device_unref);
        g_clear_pointer(&input->keyboard.map, xkb_keymap_unref);
        input->keyboard.group = 0;
        input->keyboard.caps = FALSE;
    }
}

static gboolean dispatch(int fd G_GNUC_UNUSED, GIOCondition condition, gpointer data) {
    WaylandInput *input = data;
    gboolean connected = !(condition & (G_IO_HUP | G_IO_ERR));
    if (connected) ei_dispatch(input->ei);
    struct ei_event *event;
    while (connected && (event = ei_get_event(input->ei))) {
        switch (ei_event_get_type(event)) {
        case EI_EVENT_SEAT_ADDED:
            if (input->keyboard_allowed)
                ei_seat_bind_capabilities(ei_event_get_seat(event),
                    EI_DEVICE_CAP_POINTER_ABSOLUTE, EI_DEVICE_CAP_BUTTON, EI_DEVICE_CAP_SCROLL, EI_DEVICE_CAP_KEYBOARD,
#ifdef HAVE_LIBEI_TEXT
                    EI_DEVICE_CAP_TEXT,
#endif
                    NULL);
            else
                ei_seat_bind_capabilities(ei_event_get_seat(event),
                    EI_DEVICE_CAP_POINTER_ABSOLUTE, EI_DEVICE_CAP_BUTTON, EI_DEVICE_CAP_SCROLL, NULL);
            break;
        case EI_EVENT_DEVICE_RESUMED:
            resume_device(input, ei_event_get_device(event));
            break;
        case EI_EVENT_DEVICE_PAUSED:
        case EI_EVENT_DEVICE_REMOVED:
            pause_device(input, ei_event_get_device(event));
            break;
        case EI_EVENT_KEYBOARD_MODIFIERS:
            if (ei_event_get_device(event) == input->keys) {
                input->keyboard.group = ei_event_keyboard_get_xkb_group(event);
                input->keyboard.caps = (ei_event_keyboard_get_xkb_mods_locked(event) & 2) != 0;
            }
            break;
        case EI_EVENT_PONG:
            if (input->motion && ei_event_pong_get_ping(event) == input->motion) {
                g_clear_pointer(&input->motion, ei_ping_unref);
                click(input);
            }
            break;
        case EI_EVENT_DISCONNECT:
            connected = FALSE;
            break;
        default:
            break;
        }
        ei_event_unref(event);
    }
    if (!connected) {
        pause_device(input, NULL);
        input->watch = 0;
    }
    return connected;
}
#endif

WaylandInput *wayland_input_new(XdpSession *session, guint node, GVariant *properties G_GNUC_UNUSED,
                                gboolean keyboard, const char *session_path) {
    WaylandInput *input = g_new0(WaylandInput, 1);
    input->session = session;
    input->node = node;
    input->keyboard_allowed = keyboard;
    input->keyboard = (Keyboard){.target = input, .emit = emit_key};
#ifdef HAVE_PORTAL_CLIPBOARD
    if (session && keyboard && xdp_session_is_clipboard_enabled(session)) {
        g_signal_connect(session, "selection-owner-changed", G_CALLBACK(selection_changed), input);
        g_signal_connect(session, "selection-transfer", G_CALLBACK(transfer), input);
    }
#endif
#ifdef HAVE_LIBEI
    const char *mapping;
    if (g_variant_lookup(properties, "mapping_id", "&s", &mapping) && *mapping) {
        int fd = xdp_session_connect_to_eis(session, NULL);
        if (fd < 0) goto legacy;
        // Once connected the portal forbids mixing Notify* calls with EI.
        input->ei = ei_new_sender(NULL);
        ei_configure_name(input->ei, "AfarDesk");
        if (ei_setup_backend_fd(input->ei, fd) < 0) {
            wayland_input_free(input);
            return NULL;
        }
        input->mapping = g_strdup(mapping);
        input->keyboard_deadline = g_get_monotonic_time() + 350000;
        input->watch = g_unix_fd_add(ei_get_fd(input->ei), G_IO_IN | G_IO_HUP | G_IO_ERR, dispatch, input);
        return input;
    }
legacy:
#endif
    if (session_path) {
        input->session_path = g_strdup(session_path);
        input->bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    }
    return input;
}

gboolean wayland_input_ready(WaylandInput *input G_GNUC_UNUSED) {
#ifdef HAVE_LIBEI
    if (input->ei) return input->device && (!input->keyboard_allowed || input->keys ||
        g_get_monotonic_time() >= input->keyboard_deadline);
#endif
    return TRUE;
}

gboolean wayland_input_can_type(WaylandInput *input) {
#ifdef HAVE_LIBEI
    if (input->ei) return input->keys != NULL && input->device != NULL;
#endif
    return input->keyboard_allowed && input->bus;
}

gboolean wayland_input_can_scroll(WaylandInput *input G_GNUC_UNUSED) {
#ifdef HAVE_LIBEI
    if (input->ei) return input->device && ei_device_has_capability(input->device, EI_DEVICE_CAP_SCROLL);
#endif
    return TRUE;
}

void wayland_input_type(WaylandInput *input, guint key, const char *text) {
    if (!wayland_input_can_type(input) || input->pending.length >= 32) return;
    size_t size = strlen(text) + 1;
    Action *action = g_malloc0(sizeof *action + size);
    action->key = key;
    memcpy(action->text, text, size);
    g_queue_push_tail(&input->pending, action);
    if (input->pending.length == 1) send_next(input);
}

void wayland_input_tap(WaylandInput *input, guint16 x, guint16 y, int button, PointerSpace fallback) {
    if (!wayland_input_ready(input) || input->pending.length >= 32) return;
    gboolean scroll = button == 8 || button == 16;
    if (scroll ? !wayland_input_can_scroll(input) : (button != 1 && button != 4)) return;
    Action *tap = g_new0(Action, 1);
    if (scroll) tap->scroll = button == 8 ? -1 : 1;
    else tap->button = button == 4 ? BTN_RIGHT : BTN_LEFT;
#ifdef HAVE_LIBEI
    if (input->ei) {
        struct ei_region *r = input->region;
        tap->x = ei_region_get_x(r) + tap_pixel(x, ei_region_get_width(r));
        tap->y = ei_region_get_y(r) + tap_pixel(y, ei_region_get_height(r));
    } else
#endif
    {
        tap->x = tap_pixel(x, fallback.width);
        tap->y = tap_pixel(y, fallback.height);
    }
    g_queue_push_tail(&input->pending, tap);
    if (input->pending.length == 1) send_next(input);
}

void wayland_input_free(WaylandInput *input) {
    wayland_input_cancel(input);
    if (input->session) g_signal_handlers_disconnect_by_data(input->session, input);
    g_clear_pointer(&input->keyboard.map, xkb_keymap_unref);
    g_clear_object(&input->bus);
    g_free(input->session_path);
#ifdef HAVE_LIBEI
    g_clear_handle_id(&input->watch, g_source_remove);
    if (input->text) {
        if (input->text != input->keys && input->text != input->device) ei_device_stop_emulating(input->text);
        ei_device_unref(input->text);
    }
    if (input->keys) {
        if (input->keys != input->device) ei_device_stop_emulating(input->keys);
        ei_device_unref(input->keys);
    }
    if (input->device) {
        ei_device_stop_emulating(input->device);
        ei_device_unref(input->device);
    }
    g_clear_pointer(&input->ei, ei_unref);
    g_free(input->mapping);
#endif
    g_free(input);
}
