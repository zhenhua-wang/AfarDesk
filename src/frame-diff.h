// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <glib.h>

typedef struct {
    const guint8 *data;
    int width, height, stride;
} Pixels;

typedef struct {
    int x, y, width, height;
} FrameRect;

// One band spans whole JPEG 4:2:0 blocks. Both capture paths check the
// frame size before processing any rows.
enum {
    FRAME_MAX_SIDE = 16384, BLOCK = 64, BAND = 16,
    FRAME_COLUMNS = (FRAME_MAX_SIDE + BLOCK - 1) / BLOCK, MAX_PATCHES = 8
};

typedef struct {
    int dy, count;
    FrameRect scroll;
    FrameRect rects[MAX_PATCHES];
} FrameUpdate;

// One fixed-resolution stream. VNC already has a full framebuffer.
typedef struct {
    guint64 *previous, *current;
} FrameHistory;

FrameUpdate frame_changes(FrameHistory *history, Pixels frame, int sample);
void frame_history_clear(FrameHistory *history);
int frame_scroll(Pixels previous, Pixels current, FrameRect *area);
