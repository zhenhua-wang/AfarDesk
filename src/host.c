// SPDX-License-Identifier: GPL-2.0-or-later
#include "mobile.h"
#include "computers.h"
#include "frame-diff.h"
#include "pairing.h"
#include "x11-capture.h"
#include "wayland-input.h"
#include "keyboard.h"
#include <X11/Xlib.h>
#include <X11/Xlib-xcb.h>
#include <X11/XKBlib.h>
#include <X11/extensions/XTest.h>
#include <xkbcommon/xkbcommon-x11.h>
#include <glib-unix.h>
#include <gst/app/gstappsink.h>
#include <gst/video/video.h>
#include <libportal/portal.h>
#include <linux/input-event-codes.h>
#include <rfb/rfb.h>
#include <rfb/rfbregion.h>
#include <sys/random.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

static GMainLoop *loop;
static const char *relay;
static const char *computer;
static int width, height;
static GKeyFile *phone;
static ShareMode sharing;
static GstElement *pipeline;
static GstAppSink *sink;
static XdpPortal *portal;
static XdpSession *session;
static int pipewire_fd = -1;
static guint node, bus_watch, tick_source;
static PointerSpace coordinates;
static WaylandInput *input;
static Keyboard xkeyboard;
static Display *display;
static rfbScreenInfoPtr screen;
static char code[9], *passwords[] = {code, NULL};
static int buttons;
static rfbClientPtr authenticated;
static GHashTable *keys;
static gboolean control, demo, offer, service, ending, authorize_only, renew_keyboard;
static gboolean paste, allow_relay;
static HostStatus failure;
static gint64 deadline;
static CaptureRate rate;
static gint64 next_sample;

static gboolean stop(gpointer unused G_GNUC_UNUSED) {
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static gboolean fail(HostStatus reason, const char *message) {
    g_printerr("AfarDesk: %s\n", message);
    failure = reason;
    return stop(NULL);
}

static gboolean end_call(gpointer unused G_GNUC_UNUSED) {
    if (pipeline && !ending) {
        ending = TRUE;
        wayland_input_cancel(input);
        if (!width) g_source_remove(tick_source);
        mobile_disconnect();
    }
    return G_SOURCE_CONTINUE;
}

static void key(rfbBool down, rfbKeySym sym, rfbClientPtr client G_GNUC_UNUSED) {
    if (!control || !sym || sym > G_MAXINT) return;
    capture_rate(&rate, session ? NULL : pipeline, g_get_monotonic_time(), TRUE);
    gpointer id = GUINT_TO_POINTER(sym);
    if (down) {
        if (g_hash_table_size(keys) >= 256) return;
        g_hash_table_add(keys, id);
    } else if (!g_hash_table_remove(keys, id)) return;
    if (display) {
        KeyCode k = XKeysymToKeycode(display, sym);
        if (k) XTestFakeKeyEvent(display, k, down != 0, CurrentTime);
        XFlush(display);
    } else {
        xdp_session_keyboard_key(session, TRUE, sym, down ? XDP_KEY_PRESSED : XDP_KEY_RELEASED);
    }
}

static void change_buttons(int mask) {
    static const int codes[] = {BTN_LEFT, BTN_MIDDLE, BTN_RIGHT};
    for (int i = 0; i < 5; i++) {
        if (!((buttons ^ mask) & (1 << i))) continue;
        gboolean down = !!(mask & (1 << i));
        if (display)
            XTestFakeButtonEvent(display, i + 1, down, CurrentTime);
        else if (i < 3)
            xdp_session_pointer_button(session, codes[i], down ? XDP_BUTTON_PRESSED : XDP_BUTTON_RELEASED);
        else if (down)
            wayland_scroll(session, i == 3 ? -1 : 1);
    }
    buttons = mask;
    if (display) XFlush(display);
}

static void move_pointer(int mask, double x, double y) {
    if (!control || ending) return;
    if (display) {
        if (!XTestFakeMotionEvent(display, DefaultScreen(display), (int)x, (int)y, CurrentTime)) return;
    } else
        xdp_session_pointer_position(session, node,
            absolute_position(x, width, coordinates.width),
            absolute_position(y, height, coordinates.height));
    change_buttons(mask);
}

static void pointer(int mask, int x, int y, rfbClientPtr client G_GNUC_UNUSED) {
    capture_rate(&rate, session ? NULL : pipeline, g_get_monotonic_time(), TRUE);
    move_pointer(mask, CLAMP(x, 0, width - 1), CLAMP(y, 0, height - 1));
}

static void mobile_tap(int x, int y, int button) {
    if (!control || ending) return;
    if (input) {
        PointerSpace space = coordinates.width ? coordinates : (PointerSpace){width, height};
        wayland_input_tap(input, x, y, button, space);
        return;
    }
    move_pointer(button, tap_pixel(x, width), tap_pixel(y, height));
    change_buttons(0);
}

static gboolean cancel_input(gpointer unused G_GNUC_UNUSED) {
    wayland_input_cancel(input);
    x11_paste_clear();
    return G_SOURCE_REMOVE;
}

static void xkey(gpointer target, guint code, gboolean down) {
    XTestFakeKeyEvent(target, code + 8, down, CurrentTime);
}

static void mobile_keyboard(guint code, const char *text) {
    if (!control || ending) return;
    if (input) {
        wayland_input_type(input, code, text);
    } else if (display) {
        if (code == KEY_PASTE) {
            if (paste) x11_paste(&xkeyboard, text);
            XFlush(display);
            return;
        }
        XkbStateRec state;
        if (XkbGetState(display, XkbUseCoreKbd, &state) == Success) {
            xkeyboard.group = state.group;
            xkeyboard.caps = (state.locked_mods & LockMask) != 0;
        }
        keyboard_send(&xkeyboard, code, text);
        XFlush(display);
    }
}

static void init_xkeyboard(void) {
    xkeyboard = (Keyboard){.target = display, .emit = xkey};
    xcb_connection_t *connection = XGetXCBConnection(display);
    if (!xkb_x11_setup_xkb_extension(connection, 1, 0, XKB_X11_SETUP_XKB_EXTENSION_NO_FLAGS,
                                      NULL, NULL, NULL, NULL)) return;
    int id = xkb_x11_get_core_keyboard_device_id(connection);
    struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (id >= 0 && ctx)
        xkeyboard.map = xkb_x11_keymap_new_from_device(ctx, connection, id, XKB_KEYMAP_COMPILE_NO_FLAGS);
    xkb_context_unref(ctx);
}

static rfbBool authenticate(rfbClientPtr client, const char *response, int len) {
    if (authenticated || !rfbCheckPasswordByList(client, response, len)) return FALSE;
    authenticated = client;
    return TRUE;
}

static void release_input(rfbClientPtr client) {
    if (authenticated != client) return;
    authenticated = NULL;
    g_main_loop_quit(loop);
    if (!control) return;
    GList *held = g_hash_table_get_keys(keys);
    for (GList *p = held; p; p = p->next)
        key(FALSE, GPOINTER_TO_UINT(p->data), client);
    g_list_free(held);
    change_buttons(0);
}

static enum rfbNewClientAction accept_client(rfbClientPtr client) {
    if (computer) {
        if (authenticated || client->sock != 3) return RFB_CLIENT_REFUSE;
        authenticated = client;
        client->viewOnly = !control;
    }
    client->clientGoneHook = release_input;
    return RFB_CLIENT_ACCEPT;
}

static gboolean start_viewer(int w, int h) {
    screen = rfbGetScreen(NULL, NULL, w, h, 8, 3, 4);
    if (!screen) return fail(HOST_CAPTURE, "Cannot allocate screen");
    screen->frameBuffer = g_malloc0_n(h, screen->paddedWidthInBytes);
    screen->desktopName = "AfarDesk";
    screen->ipv6port = 0;
    if (computer) {
        // Only the authenticated, already-connected Unix stream. No TCP listener.
        screen->inetdSock = 3;
        screen->port = 0;
    } else {
        guint8 random[8];
        if (getrandom(random, sizeof random, 0) != sizeof random)
            return fail(HOST_FAILED, "Random source unavailable");
        for (int i = 0; i < 8; i++) code[i] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[random[i] & 31];
        screen->listenInterface = htonl(INADDR_LOOPBACK);
        screen->port = 5908;
        screen->passwordCheck = authenticate;
        screen->authPasswdData = passwords;
        screen->authPasswdFirstViewOnly = 1;
    }
    screen->neverShared = TRUE;
    screen->dontDisconnect = TRUE;
    screen->newClientHook = accept_client;
    screen->kbdAddEvent = key;
    screen->ptrAddEvent = pointer;
    // update() batches a complete capture before processing the network.
    screen->deferUpdateTime = 0;
    screen->maxClientWait = 3000;
    screen->serverFormat.redShift = 16;
    screen->serverFormat.greenShift = 8;
    screen->serverFormat.blueShift = 0;
    rfbInitServer(screen);
    if (computer) return TRUE;
    if (screen->listenSock < 0) return fail(HOST_PORT, "127.0.0.1:5908 unavailable");
    g_print("%s\n", code);
    fflush(stdout);
    return TRUE;
}

// LibVNCServer reads the buffer on this same thread. Only copy from an
// image the viewer has received, never from an outstanding update.
static gboolean update(GstVideoFrame *frame) {
    int pitch = screen->paddedWidthInBytes;
    guint8 *desktop = (guint8 *)screen->frameBuffer;
    Pixels pixels = {GST_VIDEO_FRAME_PLANE_DATA(frame, 0), width, height,
                     GST_VIDEO_FRAME_PLANE_STRIDE(frame, 0)};
    gboolean changed = FALSE;
    if (authenticated && authenticated->useCopyRect && sraRgnEmpty(authenticated->modifiedRegion) &&
        sraRgnEmpty(authenticated->copyRegion)) {
        FrameRect r;
        int dy = frame_scroll((Pixels){desktop, width, height, pitch}, pixels, &r);
        if (dy) {
            rfbDoCopyRect(screen, r.x, r.y + MAX(0, dy), r.x + r.width,
                          r.y + r.height + MIN(0, dy), 0, dy);
            changed = TRUE;
        }
    }
    // Skip unchanged scanlines. Coalesce adjacent dirty tiles into one
    // rectangle, including any corrections to a scroll prediction.
    for (int y = 0; y < height; y += BAND) {
        guint8 dirty[FRAME_COLUMNS] = {0};
        int end = MIN(y + BAND, height);
        int blocks = 0;
        for (int row = y; row < end; row++) {
            guint8 *dst = desktop + row * pitch;
            const guint8 *src = pixels.data + (gssize)row * pixels.stride;
            if (!memcmp(dst, src, width * 4)) continue;
            for (int x = 0; x < width; x += BLOCK) {
                int bytes = MIN(BLOCK, width - x) * 4;
                if (!memcmp(dst + 4 * x, src + 4 * x, bytes)) continue;
                memcpy(dst + 4 * x, src + 4 * x, bytes);
                blocks += !dirty[x / BLOCK];
                dirty[x / BLOCK] = 1;
            }
        }
        if (!blocks) continue;
        changed = TRUE;
        // Dense motion would otherwise produce hundreds of small updates.
        if (blocks * BLOCK * 3 >= width * 2) {
            rfbMarkRectAsModified(screen, 0, y, width, end);
            continue;
        }
        for (int x = 0; x < width; x += BLOCK) {
            if (!dirty[x / BLOCK]) continue;
            int left = x;
            while (x + BLOCK < width && dirty[x / BLOCK + 1]) x += BLOCK;
            rfbMarkRectAsModified(screen, left, y, MIN(width, x + BLOCK), end);
        }
    }
    return changed;
}

static gboolean tick(gpointer unused G_GNUC_UNUSED) {
    if (input && !wayland_input_ready(input)) {
        if (g_get_monotonic_time() > deadline) return fail(HOST_CONTROL, "No pointer for the shared monitor");
        return G_SOURCE_CONTINUE;
    }
    // Keep the last sent image as the reference while the viewer is busy.
    // The one-buffer appsink will give us the newest frame on its next request.
    if (authenticated && authenticated->state == RFB_NORMAL && sraRgnEmpty(authenticated->requestedRegion)) {
        rfbProcessEvents(screen, 0);
        if (!authenticated || sraRgnEmpty(authenticated->requestedRegion)) return G_SOURCE_CONTINUE;
    }
    gint64 now = g_get_monotonic_time();
    g_autoptr(GstSample) sample = session && rate.idle && now < next_sample
        ? NULL : gst_app_sink_try_pull_sample(sink, 0);
    if (sample) {
        GstVideoInfo info;
        GstVideoFrame frame;
        if (!gst_video_info_from_caps(&info, gst_sample_get_caps(sample)) ||
            info.width > FRAME_MAX_SIDE || info.height > FRAME_MAX_SIDE ||
            info.width * info.height > 40000000)
            return fail(HOST_RESOLUTION, "Unsupported screen size");
        if (width && (info.width != width || info.height != height))
            return fail(HOST_RESOLUTION, "Resolution changed. Restart sharing.");
        width = info.width;
        height = info.height;
        if (relay) {
            if (width * height > 16777216) return fail(HOST_RESOLUTION, "Mobile capture exceeds 16 megapixels");
            // Return the probe frame before the mobile worker can stop X11 capture.
            gst_clear_sample(&sample);
            mobile_ready((Capture){
                .pipeline = session ? NULL : pipeline, .sink = sink, .width = width, .height = height,
                .tap = control ? mobile_tap : NULL, .cancel_input = cancel_input,
                .scroll = control && (display || (input && wayland_input_can_scroll(input))),
                .paste = paste,
                .keyboard = control && (display || (input && wayland_input_can_type(input))) ? mobile_keyboard : NULL});
            return G_SOURCE_REMOVE;
        }
        if (!screen && !start_viewer(width, height)) return FALSE;
        if (!gst_video_frame_map(&frame, &info, gst_sample_get_buffer(sample), GST_MAP_READ))
            return fail(HOST_CAPTURE, "Cannot read capture buffer");
        gboolean changed = update(&frame);
        gst_video_frame_unmap(&frame);
        capture_rate(&rate, session ? NULL : pipeline, now, changed);
        next_sample = now + G_TIME_SPAN_SECOND / 10;
    }
    if (screen) rfbProcessEvents(screen, 0);
    else if (!width && g_get_monotonic_time() > deadline) return fail(HOST_CAPTURE, "No frames received");
    return TRUE;
}

static void session_closed(XdpSession *source G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED) {
    if (service && pipeline) end_call(NULL);
    else stop(NULL);
}

// A service keeps the network endpoint, but no Wayland session between calls.
static void release_capture(void) {
    x11_paste_clear();
    paste = FALSE;
    g_clear_pointer(&input, wayland_input_free);
    g_clear_pointer(&xkeyboard.map, xkb_keymap_unref);
    if (bus_watch) {
        g_source_remove(bus_watch);
        bus_watch = 0;
    }
    if (pipeline) {
        if (!session) capture_idle_x11(pipeline, sink);
        gst_element_set_state(pipeline, GST_STATE_NULL);
        gst_clear_object(&sink);
        gst_clear_object(&pipeline);
    }
    // pipewiresrc connects with a duplicate. We own the portal's original fd.
    if (pipewire_fd >= 0) {
        close(pipewire_fd);
        pipewire_fd = -1;
    }
    if (session) {
        g_signal_handlers_disconnect_by_func(session, session_closed, NULL);
        if (xdp_session_get_session_state(session) != XDP_SESSION_CLOSED) xdp_session_close(session);
        g_clear_object(&session);
    }
    g_clear_object(&portal);
    if (display) {
        XCloseDisplay(display);
        display = NULL;
    }
    width = height = 0;
    ending = FALSE;
}

static gboolean bus_message(GstBus *bus G_GNUC_UNUSED, GstMessage *msg, gpointer data G_GNUC_UNUSED) {
    if (service && (session || width) &&
        (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR || GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS))
        return end_call(NULL);
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
        g_autoptr(GError) error = NULL;
        gst_message_parse_error(msg, &error, NULL);
        bus_watch = 0;
        return fail(HOST_CAPTURE, error->message);
    }
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
        bus_watch = 0;
        return stop(NULL);
    }
    return TRUE;
}

static void capture(const char *source) {
    g_autofree char *description = g_strconcat(source,
        " ! videoconvert ! video/x-raw,format=BGRx ! appsink name=frames sync=false max-buffers=1 drop=true", NULL);
    g_autoptr(GError) error = NULL;
    pipeline = gst_parse_launch(description, &error);
    if (error) { fail(HOST_CAPTURE, error->message); return; }
    sink = GST_APP_SINK(gst_bin_get_by_name(GST_BIN(pipeline), "frames"));
    g_autoptr(GstBus) bus = gst_element_get_bus(pipeline);
    bus_watch = gst_bus_add_watch(bus, bus_message, NULL);
    gst_element_set_state(pipeline, GST_STATE_PLAYING);
    deadline = g_get_monotonic_time() + 15 * G_TIME_SPAN_SECOND;
    tick_source = g_timeout_add(8, tick, NULL);
}

static void started(GObject *obj, GAsyncResult *result, gpointer unused G_GNUC_UNUSED) {
    g_autoptr(GError) error = NULL;
    if (!xdp_session_start_finish(XDP_SESSION(obj), result, &error)) {
        fail(g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED) ||
             g_error_matches(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED)
             ? HOST_PERMISSION : HOST_PORTAL, error->message);
        return;
    }
    guint required = XDP_DEVICE_POINTER | (relay ? 0 : XDP_DEVICE_KEYBOARD);
    if (control && (xdp_session_get_devices(session) & required) != required) {
        fail(HOST_CONTROL, "Input access denied");
        return;
    }
    gboolean keyboard = control && (xdp_session_get_devices(session) & XDP_DEVICE_KEYBOARD);
#ifdef HAVE_PORTAL_CLIPBOARD
    paste = paste && keyboard && xdp_session_is_clipboard_enabled(session);
#endif
    if (renew_keyboard && !keyboard) {
        fail(HOST_KEYBOARD, "Keyboard access denied");
        return;
    }
    GVariant *streams = xdp_session_get_streams(session);
    if (!streams || !g_variant_n_children(streams)) { fail(HOST_PERMISSION, "No monitor selected"); return; }
    g_autoptr(GVariant) properties = NULL;
    g_variant_get_child(streams, 0, "(u@a{sv})", &node, &properties);
    if (control) coordinates = pointer_space(properties, g_getenv("XDG_CURRENT_DESKTOP"));
    if (computer) {
        g_autofree char *path = pc_device_path(PC_GUEST, computer, ".restore");
        g_autofree char *token = xdp_session_get_restore_token(session);
        if (token && *token && !g_file_set_contents_full(path, token, -1,
            G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL)) {
            fail(HOST_CONFIG, "Cannot save computer display permission");
            return;
        }
    }
    if (phone) {
        g_autofree char *token = sharing == MANUAL ? NULL : xdp_session_get_restore_token(session);
        if (authorize_only && (!token || !*token)) {
            fail(HOST_NO_RESTORE, "The desktop did not save sharing permission");
            return;
        }
        if (!pairing_granted(phone, sharing, control, token)) {
            fail(HOST_CONFIG, "Cannot update sharing permission");
            return;
        }
        if (authorize_only) {
            stop(NULL);
            return;
        }
        if (sharing != MANUAL && (!token || !*token)) g_print("no-restore\n");
    }
    if (control && relay && !(input = wayland_input_new(session, node, properties, keyboard,
            g_object_get_data(G_OBJECT(portal), "session-path")))) {
        fail(HOST_CONTROL, "Cannot initialize the Wayland pointer");
        return;
    }
    pipewire_fd = xdp_session_open_pipewire_remote(session);
    if (pipewire_fd < 0) { fail(HOST_CAPTURE, "PipeWire unavailable"); return; }
    guint64 serial;
    g_autofree char *src = g_variant_lookup(properties, "pipewire-serial", "t", &serial)
        ? g_strdup_printf("pipewiresrc fd=%d target-object=%" G_GUINT64_FORMAT, pipewire_fd, serial)
        : g_strdup_printf("pipewiresrc fd=%d path=%u", pipewire_fd, node);
    capture(src);
}

// In a combined session only RemoteDesktop.SelectDevices accepts persistence.
// libportal 0.11 also copies those two keys to ScreenCast.SelectSources,
// which xdg-desktop-portal rejects. Leave devices and consent untouched.
static guint source_filter;
static GDBusMessage *source_options(GDBusConnection *bus G_GNUC_UNUSED, GDBusMessage *msg,
                                    gboolean incoming, gpointer owner) {
    if (incoming || g_strcmp0(g_dbus_message_get_destination(msg), "org.freedesktop.portal.Desktop") ||
        g_strcmp0(g_dbus_message_get_interface(msg), "org.freedesktop.portal.ScreenCast") ||
        g_strcmp0(g_dbus_message_get_member(msg), "SelectSources") ||
        g_strcmp0(g_dbus_message_get_signature(msg), "oa{sv}")) return msg;
    const char *handle;
    g_autoptr(GVariant) options = NULL;
    g_variant_get(g_dbus_message_get_body(msg), "(&o@a{sv})", &handle, &options);
    // libportal's Notify* helpers have no completion callback. Remember the
    // public session path to sequence legacy input on this same connection.
    g_object_set_data_full(owner, "session-path", g_strdup(handle), g_free);
    g_auto(GVariantDict) dict;
    g_variant_dict_init(&dict, options);
    gboolean changed = g_variant_dict_remove(&dict, "persist_mode");
    changed |= g_variant_dict_remove(&dict, "restore_token");
    if (!changed) return msg;
    GDBusMessage *copy = g_dbus_message_copy(msg, NULL);
    if (!copy) return msg;
    g_dbus_message_set_body(copy, g_variant_new("(o@a{sv})", handle, g_variant_dict_end(&dict)));
    g_object_unref(msg);
    return copy;
}

static void created(GObject *obj, GAsyncResult *result, gpointer data) {
    g_autoptr(GDBusConnection) bus = data;
    if (bus) g_dbus_connection_remove_filter(bus, source_filter);
    g_autoptr(GError) error = NULL;
    session = control ?
        xdp_portal_create_remote_desktop_session_finish(XDP_PORTAL(obj), result, &error) :
        xdp_portal_create_screencast_session_finish(XDP_PORTAL(obj), result, &error);
    if (!session) { fail(HOST_PORTAL, error->message); return; }
    g_signal_connect(session, "closed", G_CALLBACK(session_closed), NULL);
#ifdef HAVE_PORTAL_CLIPBOARD
    if (paste) xdp_session_request_clipboard(session);
#endif
    xdp_session_start(session, NULL, NULL, started, NULL);
}

// An explicit zero mask can mean that the portal lost its compositor backend.
// Older portals omit AvailableCursorModes. Let libportal handle those versions.
static XdpCursorMode cursor_mode(GDBusConnection *bus) {
    g_autoptr(GError) error = NULL;
    g_autoptr(GVariant) reply = g_dbus_connection_call_sync(bus,
        "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
        "org.freedesktop.DBus.Properties", "GetAll",
        g_variant_new("(s)", "org.freedesktop.portal.ScreenCast"),
        G_VARIANT_TYPE("(a{sv})"), G_DBUS_CALL_FLAGS_NONE, 3000, NULL, &error);
    if (!reply) {
        fail(HOST_PORTAL, error->message);
        return 0;
    }
    g_autoptr(GVariant) props = g_variant_get_child_value(reply, 0);
    guint32 sources = XDP_OUTPUT_MONITOR, modes = XDP_CURSOR_MODE_EMBEDDED;
    g_variant_lookup(props, "AvailableSourceTypes", "u", &sources);
    g_variant_lookup(props, "AvailableCursorModes", "u", &modes);
    if (sources & XDP_OUTPUT_MONITOR) {
        if (modes & XDP_CURSOR_MODE_EMBEDDED) return XDP_CURSOR_MODE_EMBEDDED;
        if (modes & XDP_CURSOR_MODE_HIDDEN) return XDP_CURSOR_MODE_HIDDEN;
        if (modes & XDP_CURSOR_MODE_METADATA) return XDP_CURSOR_MODE_METADATA;
    }
    g_printerr("AfarDesk: Wayland portal reports source mask %u, cursor mask %u\n", sources, modes);
    fail(HOST_PORTAL_MODES, "No usable monitor or cursor mode");
    return 0;
}

static void capture_wayland(void) {
    g_autoptr(GError) error = NULL;
    portal = xdp_portal_initable_new(&error);
    if (!portal) { fail(HOST_PORTAL, error->message); return; }
    g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
    if (!bus) { fail(HOST_PORTAL, error->message); return; }
    XdpCursorMode cursor = cursor_mode(bus);
    if (!cursor) return;
    XdpPersistMode persist = sharing == MANUAL ? XDP_PERSIST_MODE_NONE : XDP_PERSIST_MODE_PERSISTENT;
    // A saved pointer-only grant can restore the old devices even when more
    // were requested. Only a deliberate local renewal prompts for a new grant.
    g_autofree char *token = phone && !renew_keyboard ?
        g_key_file_get_string(phone, "auto", "restore", NULL) : NULL;
    if (computer) {
        g_autofree char *path = pc_device_path(PC_GUEST, computer, ".restore");
        g_file_get_contents(path, &token, NULL, NULL);
    }
    if (control) {
        XdpDeviceType devices = XDP_DEVICE_POINTER | XDP_DEVICE_KEYBOARD;
        source_filter = g_dbus_connection_add_filter(bus, source_options, g_object_ref(portal), g_object_unref);
#ifdef HAVE_REMOTE_RESTORE
        xdp_portal_create_remote_desktop_session_full(portal, devices, XDP_OUTPUT_MONITOR,
            XDP_REMOTE_DESKTOP_FLAG_NONE, cursor, persist, token, NULL, created, g_steal_pointer(&bus));
#else
        xdp_portal_create_remote_desktop_session(portal, devices, XDP_OUTPUT_MONITOR,
            XDP_REMOTE_DESKTOP_FLAG_NONE, cursor, NULL, created, g_steal_pointer(&bus));
#endif
    } else {
        xdp_portal_create_screencast_session(portal, XDP_OUTPUT_MONITOR, XDP_SCREENCAST_FLAG_NONE,
            cursor, persist, token, NULL, created, NULL);
    }
}

static void begin_capture(void) {
    paste = control && !authorize_only && phone && g_key_file_get_boolean(phone, "pair", "paste", NULL);
#ifndef HAVE_PORTAL_CLIPBOARD
    if (using_wayland()) paste = FALSE;
#endif
    if (demo) {
        capture("videotestsrc is-live=true pattern=red ! video/x-raw,width=320,height=240,framerate=10/1");
    } else if (using_wayland()) {
        capture_wayland();
    } else {
        int event, error, major, minor;
        if (control && (!(display = XOpenDisplay(NULL)) ||
            !XTestQueryExtension(display, &event, &error, &major, &minor))) {
            fail(HOST_CONTROL, "XTest unavailable");
            return;
        }
        if (phone && sharing != RESUME && !pairing_granted(phone, sharing, control, NULL)) {
            fail(HOST_CONFIG, "Cannot update sharing permission");
            return;
        }
        if (relay && control && !authorize_only) init_xkeyboard();
        if (paste) paste = x11_paste_init();
        if (!authorize_only) {
            g_autofree char *source = x11_source(display);
            capture(source);
        }
    }
}

// The GUI leaves the access controls editable until the phone proves it scanned
// this invitation. Read the selected permissions from our private parent pipe.
static gboolean selected_access(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED) {
    unsigned char flags;
    if (read(fd, &flags, 1) != 1 || flags > 3) return fail(HOST_FAILED, "No access selection");
    control = (flags & 1) != 0;
    sharing = flags & 2 ? REMEMBER : MANUAL;
    begin_capture();
    return G_SOURCE_REMOVE;
}

static gboolean request_capture(gpointer unused G_GNUC_UNUSED) {
    if (service && !pairing_auto(phone, relay))
        return fail(HOST_CONFIG, "Sharing permission expired. Authorize sharing in AfarDesk.");
    if (offer) {
        g_unix_fd_add(STDIN_FILENO, G_IO_IN | G_IO_HUP | G_IO_ERR, selected_access, NULL);
        g_print("authorize\n");
        fflush(stdout);
    } else begin_capture();
    return G_SOURCE_REMOVE;
}

static gboolean parse_options(int argc, char **argv) {
    int i = 1;
    if (i + 1 < argc && !strcmp(argv[i], "--relay")) {
        relay = argv[++i];
        if (!valid_relay(relay)) return FALSE;
        i++;
        if (i < argc && !strcmp(argv[i], "--allow-relay")) {
            allow_relay = TRUE;
            i++;
        }
        if (i < argc && !strcmp(argv[i], "--offer")) { offer = TRUE; i++; }
        else if (i < argc && (!strcmp(argv[i], "--authorize") || !strcmp(argv[i], "--authorize-keyboard"))) {
            renew_keyboard = !strcmp(argv[i], "--authorize-keyboard");
            authorize_only = TRUE;
            sharing = REMEMBER;
            i++;
        }
        else if (i < argc && !strcmp(argv[i], "--remember")) { sharing = REMEMBER; i++; }
        else if (i < argc && !strcmp(argv[i], "--resume")) { sharing = RESUME; i++; }
    }
    control = i < argc && !strcmp(argv[i], "--control");
    if (renew_keyboard && (!control || !using_wayland())) return FALSE;
    demo = i < argc && !strcmp(argv[i], "--demo");
    return !(authorize_only && demo) && i + (control || demo) == argc;
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    if (argc > 1 && (!strcmp(argv[1], "--desktop-service") || !strcmp(argv[1], "--terminal-service") ||
        (g_str_has_prefix(argv[1], "--pc-") && strcmp(argv[1], "--pc-desktop"))))
        return pc_command(argc, argv);
    if (argc == 3 && !strcmp(argv[1], "--pc-desktop")) {
        struct sockaddr_storage addr;
        socklen_t size = sizeof addr;
        g_autoptr(GKeyFile) guest = pc_load(PC_GUEST, argv[2]);
        if (!guest || getpeername(3, (struct sockaddr *)&addr, &size) || addr.ss_family != AF_UNIX)
            return HOST_CONFIG;
        int access = g_key_file_get_integer(guest, "device", "access", NULL);
        if (!(access & PC_VIEW)) return HOST_PERMISSION;
        computer = argv[2];
        control = (access & PC_CONTROL) != 0;
        sharing = REMEMBER;
    }
    XInitThreads();
    gst_init(NULL, NULL);
    service = argc == 2 && !strcmp(argv[1], "--service");
    g_autofree char *saved_relay = NULL;
    if (service) {
        // Only resume an approved pairing. pairing_acquire rechecks it under the lock.
        g_autoptr(GKeyFile) saved = pairing_load();
        saved_relay = g_key_file_get_string(saved, "pair", "relay", NULL);
        relay = g_getenv("AFARDESK_RELAY") ?: saved_relay;
        if (!pairing_auto(saved, relay)) {
            g_printerr("AfarDesk: no saved permission for this session. Open AfarDesk "
                       "and authorize the background service for your paired phone.\n");
            return HOST_CONFIG;
        }
        sharing = RESUME;
        control = g_key_file_get_boolean(saved, "auto", "control", NULL);
    } else if (!computer && !parse_options(argc, argv)) return HOST_USAGE;
    int lock_fd = -1;
    if (relay) {
        phone = g_key_file_new();
        lock_fd = pairing_acquire(phone, relay, sharing, control);
        if (lock_fd < 0) {
            if (lock_fd == PAIRING_BUSY) {
                g_printerr("Another AfarDesk instance holds the pairing lock\n");
                return HOST_BUSY;
            }
            g_printerr("Cannot open pairing or resume this permission\n");
            return HOST_CONFIG;
        }
        if (service) allow_relay = pairing_allows_relay(phone);
        if (!allow_relay && strcmp(relay, AUTO_RELAY)) {
            g_printerr("AfarDesk: a custom TCP relay requires explicit relay permission\n");
            return HOST_DIRECT_ONLY;
        }
    }
    if (authorize_only && !g_key_file_has_group(phone, "pair")) return HOST_CONFIG;
    loop = g_main_loop_new(NULL, FALSE);
    keys = g_hash_table_new(NULL, NULL);
    g_unix_signal_add(SIGTERM, stop, NULL);
    g_unix_signal_add(SIGINT, stop, NULL);
    if (service) g_unix_signal_add(SIGUSR1, end_call, NULL);
    gboolean pending = service || (relay && !strcmp(relay, AUTO_RELAY) &&
                                    !g_key_file_has_group(phone, "pair"));
    if (offer && !pending) return HOST_USAGE;
    if (relay && !authorize_only) mobile_start((Mobile){.file = phone, .relay = relay, .loop = loop,
        .allow_relay = allow_relay,
        .request_capture = pending ? request_capture : NULL,
        .release_capture = service ? release_capture : NULL});
    if (!pending) begin_capture();
    if (!failure && (!authorize_only || using_wayland())) g_main_loop_run(loop);
    HostStatus network_status = mobile_stop();
    if (lock_fd >= 0) close(lock_fd);
    g_clear_pointer(&phone, g_key_file_unref);
    if (screen) {
        rfbShutdownServer(screen, TRUE);
        g_free(screen->frameBuffer);
        rfbScreenCleanup(screen);
    }
    release_capture();
    g_hash_table_unref(keys);
    g_main_loop_unref(loop);
    return failure ? failure : network_status;
}
