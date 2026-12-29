// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/x11-capture.h"
#include <X11/Xlib.h>

static void expect_rate(GstAppSink *sink, int fps) {
    for (int i = 0; i < 6; i++) {
        g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample(sink, 2 * GST_SECOND);
        g_assert_nonnull(sample);
        GstStructure *format = gst_caps_get_structure(gst_sample_get_caps(sample), 0);
        int num, den;
        g_assert_true(gst_structure_get_fraction(format, "framerate", &num, &den));
        if (num == den * fps) return;
    }
    g_error("Source never switched to %d fps", fps);
}

static void check_release(gboolean reconnect) {
    g_autoptr(GError) error = NULL;
    g_autofree char *x11 = x11_source(NULL);
    g_autofree char *description = g_strconcat(x11, " ! videoconvert ! video/x-raw,format=BGRx ! "
                                               "appsink name=frames sync=false max-buffers=1 drop=true", NULL);
    GstElement *pipeline = gst_parse_launch(description, &error);
    g_assert_no_error(error);
    GstAppSink *sink = GST_APP_SINK(gst_bin_get_by_name(GST_BIN(pipeline), "frames"));
    GstElement *source = gst_bin_get_by_name(GST_BIN(pipeline), "desktop");
    gboolean damage, reuse;
    g_object_get(source, "use-damage", &damage, "remote", &reuse, NULL);
    g_assert_true(reuse);
    g_assert_cmpint(damage, ==, !!g_getenv("AFAR_TEST_NO_SHM"));
    GWeakRef live;
    g_weak_ref_init(&live, source);
    gst_object_unref(source);

    for (int i = 0; i < (reconnect ? 3 : 1); i++) {
        gst_element_set_state(pipeline, GST_STATE_PLAYING);
        expect_rate(sink, 25);
        CaptureRate rate = {0};
        capture_rate(&rate, pipeline, 0, TRUE);
        capture_rate(&rate, pipeline, G_TIME_SPAN_SECOND, FALSE);
        expect_rate(sink, 10);
        capture_rate(&rate, pipeline, G_TIME_SPAN_SECOND + 1, TRUE);
        expect_rate(sink, 25);
        // A wake-up can arrive while a frame at the old rate is in flight.
        capture_rate(&rate, pipeline, 2 * G_TIME_SPAN_SECOND, FALSE);
        g_usleep(15000);
        capture_rate(&rate, pipeline, 2 * G_TIME_SPAN_SECOND + 15000, TRUE);
        expect_rate(sink, 25);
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
