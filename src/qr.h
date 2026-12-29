// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <qrencode.h>

static GdkPixbuf *pairing_image(const char *payload) {
    QRcode *qr = QRcode_encodeString8bit(payload, 0, QR_ECLEVEL_M);
    if (!qr) return NULL;
    int width = qr->width + 8;
    GdkPixbuf *image = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, width, width);
    gdk_pixbuf_fill(image, 0xffffffff);
    for (int y = 0; y < qr->width; y++)
        for (int x = 0; x < qr->width; x++)
            if (qr->data[y * qr->width + x] & 1)
                memset(gdk_pixbuf_get_pixels(image) + (y+4)*gdk_pixbuf_get_rowstride(image) + (x+4)*3, 0, 3);
    QRcode_free(qr);
    int size = width * MIN(5, 282 / width);
    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(image, size, size, GDK_INTERP_NEAREST);
    g_object_unref(image);
    return scaled;
}
