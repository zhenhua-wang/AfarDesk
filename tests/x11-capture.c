// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/x11-capture.h"
#include <X11/Xlib.h>

static void check_release(gboolean reconnect) {
    g_autoptr(GError) error = NULL;
    GstElement *pipeline = gst_parse_launch(
        "ximagesrc name=desktop ! video/x-raw,framerate=25/1 ! videoconvert ! "
        "video/x-raw,format=BGRx ! appsink name=frames sync=false max-buffers=1 drop=true", &error);
    g_assert_no_error(error);
    GstAppSink *sink = GST_APP_SINK(gst_bin_get_by_name(GST_BIN(pipeline), "frames"));
    GstElement *source = gst_bin_get_by_name(GST_BIN(pipeline), "desktop");
    GWeakRef live;
    g_weak_ref_init(&live, source);
    gst_object_unref(source);

    for (int i = 0; i < (reconnect ? 3 : 1); i++) {
        gst_element_set_state(pipeline, GST_STATE_PLAYING);
        GstSample *frame = gst_app_sink_try_pull_sample(sink, 2 * GST_SECOND);
        g_assert_nonnull(frame);
        gst_sample_unref(frame);
        // Let another frame reach the sink while no viewer is reading.
        g_usleep(80000);
        capture_idle_x11(pipeline, sink);
    }
    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_clear_object(&sink);
    gst_clear_object(&pipeline);
    g_assert_null(g_weak_ref_get(&live));
    g_weak_ref_clear(&live);
}

int main(void) {
    XInitThreads();
    gst_init(NULL, NULL);
    check_release(FALSE);
    check_release(TRUE);
    return 0;
}
