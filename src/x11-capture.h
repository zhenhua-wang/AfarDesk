// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gst/app/gstappsink.h>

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
