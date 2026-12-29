// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host-status.h"
#include <gst/app/gstappsink.h>

typedef struct {
    GKeyFile *file;
    const char *relay;
    GMainLoop *loop;
    GSourceFunc request_capture;
    void (*release_capture)(void);
} Mobile;

typedef struct {
    GstElement *pipeline;
    GstAppSink *sink;
    int width, height;
    void (*tap)(int x, int y, int button);
    void (*keyboard)(guint key, const char *text);
    GSourceFunc cancel_input;
} Capture;

void mobile_start(Mobile options);
void mobile_ready(Capture capture);
void mobile_disconnect(void);
HostStatus mobile_stop(void);
