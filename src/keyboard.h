// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <glib.h>
#include <xkbcommon/xkbcommon.h>

typedef struct {
    void (*emit)(gpointer target, guint code, gboolean down);
    gpointer target;
    struct xkb_keymap *map;
    guint group;
    gboolean caps;
} Keyboard;

gboolean keyboard_key_allowed(guint code);
gboolean keyboard_text_valid(const char *text, gsize size);
void keyboard_character(Keyboard *keyboard, gunichar c);
void keyboard_send(Keyboard *keyboard, guint key, const char *text);
void keyboard_paste(Keyboard *keyboard);
gboolean x11_paste_init(void);
void x11_paste(Keyboard *keyboard, const char *text);
void x11_paste_clear(void);
