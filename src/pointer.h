// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <glib.h>

// Zero means that absolute motion coordinates use the video frame's pixels.
typedef struct { int width, height; } PointerSpace;

static inline PointerSpace pointer_space(GVariant *properties, const char *desktop) {
    PointerSpace space;
    if (!g_variant_lookup(properties, "logical_size", "(ii)", &space.width, &space.height)) {
        // Mutter divides stream positions by the scale itself. Its "size" is
        // already scaled, so applying that ratio here would scale taps twice.
        g_auto(GStrv) names = g_strsplit(desktop ?: "", ":", -1);
        for (char **name = names; *name; name++)
            if (!g_ascii_strcasecmp(*name, "GNOME") || !g_ascii_strcasecmp(*name, "GNOME-Classic"))
                return (PointerSpace){0};
        if (!g_variant_lookup(properties, "size", "(ii)", &space.width, &space.height))
            return (PointerSpace){0};
    }
    return space.width > 0 && space.height > 0 ? space : (PointerSpace){0};
}

// Android normalizes against the whole rectangle. Clamp the far edge only
// after mapping, so the centre and all intermediate positions stay aligned.
static inline double tap_pixel(guint16 value, int extent) {
    return MIN((double)value * extent / G_MAXUINT16, extent - 1);
}

static inline double absolute_position(double pixel, int extent, int logical) {
    return logical ? pixel * logical / extent : pixel;
}
