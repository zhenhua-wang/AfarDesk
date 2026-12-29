// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/frame-diff.h"
#include <string.h>

// Include an uneven last block, bottom band, and unrelated row padding.
enum { W = 647, H = 383, PITCH = W * 4 + 12 };
static guint8 src[H][PITCH], viewer[H][PITCH];
static FrameHistory history;

static void paint(int offset) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            guint32 pixel = ((guint32)(y - offset) * 11939) ^ (x * 37);
            memcpy(src[y] + x * 4, &pixel, 4);
        }
}

static FrameUpdate apply(int step, int shift) {
    Pixels current = {src[0], W, H, PITCH};
    FrameUpdate change = frame_changes(&history, current, step);
    g_assert_cmpint(change.dy, ==, shift);
    g_assert_cmpint(change.count, <=, MAX_PATCHES);
    if (shift) {
        FrameRect r;
        g_assert_cmpint(frame_scroll((Pixels){viewer[0], W, H, PITCH}, current, &r), ==, shift);
        g_assert_cmpmem(&r, sizeof r, &change.scroll, sizeof change.scroll);
        g_assert_true(r.x >= 0 && r.y >= 0 && r.x + r.width <= W && r.y + r.height <= H);
        g_assert_true(r.width > 0 && r.height > ABS(shift));
        for (int i = 0; i < r.height - ABS(shift); i++) {
            int y = r.y + (shift > 0 ? r.height - 1 - i : i);
            memcpy(viewer[y] + 4 * r.x, viewer[y - shift] + 4 * r.x, 4 * r.width);
        }
    }
    for (int i = 0; i < change.count; i++) {
        FrameRect r = change.rects[i];
        g_assert_true(r.x >= 0 && r.y >= 0 && !(r.x % 16) && !(r.y % 16));
        g_assert_true(r.width > 0 && r.height > 0 && r.x + r.width <= W && r.y + r.height <= H);
        for (int y = r.y; y < r.y + r.height; y++)
            memcpy(viewer[y] + 4 * r.x, src[y] + 4 * r.x, 4 * r.width);
    }
    for (int y = 0; y < H; y++)
        g_assert_cmpmem(viewer[y], 4 * W, src[y], 4 * W);
    return change;
}

static void full(FrameUpdate change) {
    g_assert_cmpint(change.count, ==, 1);
    g_assert_cmpint(change.rects[0].width, ==, W);
    g_assert_cmpint(change.rects[0].height, ==, H);
}

int main(void) {
    full(apply(1, 0));
    src[0][PITCH - 1] = 7;
    g_assert_cmpint(apply(1, 0).count, ==, 0);
    src[H - 1][4 * W - 2] = 42;
    src[0][0] = 1;
    g_assert_cmpint(apply(1, 0).count, ==, 2);
    src[2][10] = 2;
    full(apply(0, 0)); // no opt-in
    paint(0);
    full(apply(1, 0));
    paint(-7);
    memset(src[0], 0, 4 * W); // fixed toolbar
    src[100][500] ^= 42; // pointer overlay
    apply(1, -7);
    paint(17);
    apply(4, 24);
    paint(20);
    full(apply(2, 0)); // non-integral displacement at half resolution
    // Scroll a single editor pane, keeping the surroundings unchanged.
    for (int y = 48; y < 304; y++)
        memcpy(src[y] + 128 * 4, viewer[y + 16] + 128 * 4, 384 * 4);
    src[0][0] ^= 1;
    FrameUpdate pane = apply(1, -16);
    g_assert_cmpint(pane.scroll.x, ==, 128);
    g_assert_cmpint(pane.scroll.width, ==, 384);
    g_assert_cmpint(pane.scroll.y, ==, 48);
    g_assert_cmpint(pane.scroll.height, ==, 272);
    // The two exposed strips of a non-aligned window must stay cheap.
    for (int y = 48; y < 288; y++)
        memcpy(src[y] + 128 * 4, viewer[y + 7] + 128 * 4, 353 * 4);
    pane = apply(1, -7);
    int encoded = 0;
    for (int i = 0; i < pane.count; i++)
        encoded += pane.rects[i].width * pane.rects[i].height;
    g_assert_cmpint(encoded, <, 353 * 240 / 2);
    for (int i = 0; i < MAX_PATCHES + 1; i++) src[i * 32][0]++;
    FrameUpdate strip = apply(1, 0);
    g_assert_cmpint(strip.count, ==, 1);
    g_assert_cmpint(strip.rects[0].width, ==, BLOCK);
    for (int i = 0; i < MAX_PATCHES + 1; i++) src[i * 32][i % 2 ? 512 : 0]++;
    full(apply(1, 0)); // excessive fragmentation
    frame_history_clear(&history);
    full(apply(1, 0)); // a reconnect must always start fresh
    frame_history_clear(&history);
}
