// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host-status.h"
#include <glib.h>

typedef struct _GstElement GstElement;
typedef struct _GstAppSink GstAppSink;

typedef struct {
    GKeyFile *file;
    const char *relay;
    gboolean allow_relay;
    GMainLoop *loop;
    GSourceFunc request_capture;
    void (*release_capture)(void);
} Mobile;

typedef struct {
    GstElement *pipeline;
    GstAppSink *sink;
    int width, height;
    void (*tap)(int x, int y, int button);
    gboolean scroll, paste;
    void (*keyboard)(guint key, const char *text);
    GSourceFunc cancel_input;
} Capture;

void mobile_start(Mobile options);
void mobile_ready(Capture capture);
void mobile_disconnect(void);
void mobile_paste_consumed(void);
HostStatus mobile_stop(void);
