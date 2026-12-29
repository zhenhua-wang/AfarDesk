// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <X11/Xlib.h>
#include <gst/app/gstappsink.h>
#include <sys/socket.h>

// With local shared memory we can compare the snapshot directly.
// Avoid ximagesrc's extra desktop copy and per-region X11 round trips.
// Keep XDamage when a full snapshot would travel over the X connection.
static inline char *x11_source(Display *display) {
    Display *d = display ? display : XOpenDisplay(NULL);
    struct sockaddr_storage peer;
    socklen_t size = sizeof peer;
    int opcode, event, error;
    gboolean local = d && !getpeername(ConnectionNumber(d), (struct sockaddr *)&peer, &size) &&
        peer.ss_family == AF_UNIX && XQueryExtension(d, "MIT-SHM", &opcode, &event, &error);
    if (d && !display) XCloseDisplay(d);
    // If XShm is missing or attach fails, ask ximagesrc to fill the existing
    // XImage via XGetSubImage. XGetImage replaces it and leaks its allocation.
    return g_strconcat("ximagesrc name=desktop show-pointer=true remote=true", local ? " use-damage=false" : "",
                       " ! capsfilter name=capture-rate caps-change-mode=delayed"
                       " caps=video/x-raw,framerate=25/1", NULL);
}

typedef struct {
    gint64 active_until;
    gboolean idle;
} CaptureRate;

// Accept the in-flight frame at the previous rate while ximagesrc switches.
// For PipeWire only slow the consumer. Never throttle input or networking.
static inline void capture_rate(CaptureRate *rate, GstElement *x11, gint64 now, gboolean active) {
    if (active || !rate->active_until) rate->active_until = now + G_TIME_SPAN_SECOND / 2;
    gboolean idle = now >= rate->active_until;
    if (rate->idle == idle) return;
    rate->idle = idle;
    if (!x11) return;
    g_autoptr(GstElement) filter = gst_bin_get_by_name(GST_BIN(x11), "capture-rate");
    if (!filter) return;
    g_autoptr(GstCaps) caps = gst_caps_new_simple("video/x-raw", "framerate", GST_TYPE_FRACTION,
                                                 idle ? 10 : 25, 1, NULL);
    g_object_set(filter, "caps", caps, NULL);
}

// Return queued frames while ximagesrc still owns its X11 buffer pool.
// Temporary shares can already be idle when the host exits.
static inline void capture_idle_x11(GstElement *pipeline, GstAppSink *sink) {
    if (!pipeline || !sink) return;
    GstState state;
    gst_element_get_state(pipeline, &state, NULL, 0);
    if (state < GST_STATE_PAUSED) return;
    gst_element_set_state(pipeline, GST_STATE_PAUSED);
    gst_element_set_state(GST_ELEMENT(sink), GST_STATE_NULL);
    gst_element_set_state(pipeline, GST_STATE_READY);
}
