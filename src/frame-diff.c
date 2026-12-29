// SPDX-License-Identifier: GPL-2.0-or-later
#include "frame-diff.h"
#include <string.h>
#include <xxhash.h>

// Estimate a vertical shift from sparse matching strips. Both raw BGRx
// rows and rows of fingerprints have one entry per BLOCK pixels. Always
// check all blocks against the prediction before sending the corrections.
static int find_scroll(Pixels previous, Pixels current, int entry_size, FrameRect *area) {
    enum { RANGE = 256, SAMPLES = 32 };
    int columns = current.width / BLOCK;
    if (columns < 2 || current.height < SAMPLES * 4) return 0;
    int limit = MIN(RANGE, current.height / 3);
    guint8 votes[2 * RANGE + 1] = {0};
    int changed = 0, best = 0;
    for (int i = 0; i < SAMPLES; i++) {
        int y = (2 * i + 1) * current.height / (2 * SAMPLES);
        // A coprime step spreads probes across both axes and avoids
        // repeatedly straddling the same window boundary.
        int col = (2 * (i * 13 % SAMPLES) + 1) * columns / (2 * SAMPLES);
        int x = col * entry_size;
        const guint8 *now = current.data + (gssize)y * current.stride + x;
        const guint8 *old = previous.data + (gssize)y * previous.stride + x;
        if (!memcmp(now, old, entry_size)) continue;
        changed++;
        for (int dy = MAX(-limit, y - current.height + 1); dy <= MIN(limit, y); dy++) {
            if (memcmp(now, old - (gssize)dy * previous.stride, entry_size)) continue;
            int n = ++votes[RANGE + dy];
            if (n > votes[RANGE + best] || (n == votes[RANGE + best] && ABS(dy) < ABS(best)))
                best = dy;
        }
    }
    if (votes[RANGE + best] < MAX(6, changed / 2 + 1)) return 0;

    // Bound the scroll to matching content. Leave toolbars, other windows
    // and sidebars in place instead of encoding them again on every frame.
    int left = current.width, right = 0, top = current.height, bottom = 0;
    for (int y = MAX(0, best); y < current.height + MIN(0, best); y += 7) {
        const guint8 *now = current.data + (gssize)y * current.stride;
        const guint8 *old = previous.data + (gssize)y * previous.stride;
        const guint8 *from = old - (gssize)best * previous.stride;
        for (int x = 0; x < current.width; x += BLOCK) {
            int pos = x / BLOCK * entry_size;
            int n = entry_size == BLOCK * 4 ? MIN(BLOCK, current.width - x) * 4 : entry_size;
            if (!memcmp(now + pos, old + pos, n) || memcmp(now + pos, from + pos, n)) continue;
            left = MIN(left, x);
            right = MAX(right, x + BLOCK);
            top = MIN(top, MIN(y, y - best));
            bottom = MAX(bottom, MAX(y, y - best) + 1);
        }
    }
    if (left >= right) return 0;
    top = top / BAND * BAND;
    bottom = MIN(current.height, ((bottom + BAND - 1) / BAND) * BAND);
    *area = (FrameRect){left, top, MIN(current.width, right) - left, bottom - top};
    return best;
}

int frame_scroll(Pixels previous, Pixels current, FrameRect *area) {
    return find_scroll(previous, current, BLOCK * 4, area);
}

// Bridge small gaps in narrow strips. Avoid turning two perpendicular
// strips at the edge of a window into a full-window JPEG.
static gboolean add_band(FrameUpdate *update, int left, int top, int right, int bottom) {
    for (int i = 0; i < update->count; i++) {
        FrameRect *r = &update->rects[i];
        int gap = top - r->y - r->height;
        if (gap < 0 || gap > BAND || r->x >= right || r->x + r->width <= left) continue;
        int x = MIN(left, r->x), w = MAX(right, r->x + r->width) - x;
        int extra = w * (bottom - r->y) - r->width * r->height - (right - left) * (bottom - top);
        if (extra > 2 * BLOCK * BAND) continue;
        r->x = x;
        r->width = w;
        r->height = bottom - r->y;
        return TRUE;
    }
    if (update->count == MAX_PATCHES) return FALSE;
    update->rects[update->count++] = (FrameRect){left, top, right - left, bottom - top};
    return TRUE;
}

FrameUpdate frame_changes(FrameHistory *history, Pixels frame, int sample) {
    int cols = (frame.width + BLOCK - 1) / BLOCK;
    int count = frame.height * cols;
    gboolean first = !history->previous;
    if (first) {
        history->current = g_new(guint64, count);
        history->previous = g_new(guint64, count);
    }
    guint64 *old = history->previous, *now = history->current;
    history->previous = now;
    history->current = old;
    for (int y = 0; y < frame.height; y++) {
        const guint8 *row = frame.data + (gssize)y * frame.stride;
        for (int x = 0; x < frame.width; x += BLOCK)
            now[y * cols + x / BLOCK] = XXH3_64bits(row + 4 * x, 4 * MIN(BLOCK, frame.width - x));
    }

    FrameUpdate full = {.count = 1, .rects = {{0, 0, frame.width, frame.height}}};
    if (first) return full;
    if (!memcmp(old, now, count * sizeof *now)) return (FrameUpdate){0};
    if (!sample) return full;

    int pitch = cols * sizeof *now;
    FrameUpdate update = {0};
    int dy = find_scroll((Pixels){(const guint8 *)old, frame.width, frame.height, pitch},
                         (Pixels){(const guint8 *)now, frame.width, frame.height, pitch},
                         sizeof *now, &update.scroll);
    // A sampled phone cannot copy a fractional pixel without blurring text.
    update.dy = dy % sample ? 0 : dy;
    FrameRect r = update.scroll;
    int left_col = r.x / BLOCK, right_col = (r.x + r.width + BLOCK - 1) / BLOCK;
    for (int y = 0; y < frame.height; y += BAND) {
        int end = MIN(y + BAND, frame.height);
        guint8 dirty[FRAME_COLUMNS] = {0};
        gboolean moving = update.dy && y >= r.y && y < r.y + r.height;
        for (int row = y; row < end; row++) {
            int src = row - update.dy;
            if (src < r.y || src >= r.y + r.height) src = -1;
            for (int i = 0; i < cols; i++) {
                int ref = moving && i >= left_col && i < right_col ? src : row;
                dirty[i] |= ref < 0 || now[row * cols + i] != old[ref * cols + i];
            }
        }
        for (int i = 0; i < cols; i++) {
            if (!dirty[i]) continue;
            int left = i * BLOCK;
            while (i + 1 < cols && dirty[i + 1]) i++;
            if (!add_band(&update, left, y, MIN((i + 1) * BLOCK, frame.width), end)) return full;
        }
    }
    int area = 0;
    for (int i = 0; i < update.count; i++)
        area += update.rects[i].width * update.rects[i].height;
    return area > frame.width * frame.height * 3 / 4 ? full : update;
}

void frame_history_clear(FrameHistory *history) {
    g_clear_pointer(&history->previous, g_free);
    g_clear_pointer(&history->current, g_free);
}
