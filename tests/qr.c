// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/qr.h"
#include <stdio.h>

int main(int argc, char **argv) {
    char data[512];
    if (argc != 2 || !fgets(data, sizeof data, stdin)) return 1;
    g_autoptr(GdkPixbuf) image = pairing_image(g_strchomp(data));
    return !image || !gdk_pixbuf_save(image, argv[1], "png", NULL, NULL);
}
