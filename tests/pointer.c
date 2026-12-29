// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/pointer.h"

int main(void) {
    // GNOME at 4/3 scale advertises 1692 x 1128 while streaming 2256 x 1504.
    g_auto(GVariantDict) props;
    g_variant_dict_init(&props, NULL);
    g_variant_dict_insert(&props, "size", "(ii)", 1692, 1128);
    g_autoptr(GVariant) monitor = g_variant_ref_sink(g_variant_dict_end(&props));
    PointerSpace gnome = pointer_space(monitor, "ubuntu:GNOME");
    PointerSpace other = pointer_space(monitor, "KDE");
    double x = tap_pixel(32768, 2256);
    double y = tap_pixel(49151, 1504);
    g_assert_cmpfloat_with_epsilon(absolute_position(x, 2256, gnome.width) / (4.0/3), 846, .02);
    g_assert_cmpfloat_with_epsilon(absolute_position(y, 1504, gnome.height) / (4.0/3), 846, .02);
    g_assert_cmpfloat_with_epsilon(absolute_position(x, 2256, other.width), 846, .02);
    g_assert_cmpfloat_with_epsilon(absolute_position(y, 1504, other.height), 846, .02);
    g_assert_cmpfloat(tap_pixel(0, 2256), ==, 0);
    g_assert_cmpfloat(tap_pixel(65535, 2256), ==, 2255);
    g_assert_cmpfloat(tap_pixel(65535, 1), ==, 0);
    g_variant_dict_init(&props, monitor);
    g_variant_dict_insert(&props, "logical_size", "(ii)", 900, 600);
    g_autoptr(GVariant) explicit = g_variant_ref_sink(g_variant_dict_end(&props));
    g_assert_cmpint(pointer_space(explicit, "GNOME").width, ==, 900);
    return 0;
}
