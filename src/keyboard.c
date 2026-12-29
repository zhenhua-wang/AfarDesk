// SPDX-License-Identifier: GPL-2.0-or-later
#include "keyboard.h"
#include <linux/input-event-codes.h>

// The wire protocol carries complete strokes, never an unpaired key down.
gboolean keyboard_key_allowed(guint code) {
    switch (code) {
    case KEY_ESC: case KEY_TAB: case KEY_BACKSPACE: case KEY_ENTER: case KEY_DELETE:
    case KEY_LEFT: case KEY_RIGHT: case KEY_UP: case KEY_DOWN: case KEY_HOME: case KEY_END:
        return TRUE;
    default:
        return FALSE;
    }
}

gboolean keyboard_text_valid(const char *text, gsize size) {
    if (!size || size > 4096 || !g_utf8_validate(text, size, NULL)) return FALSE;
    // Return, Tab and other commands must be explicit key requests.
    for (const char *p = text; p < text + size; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);
        if (g_unichar_iscntrl(c) || c == 0x2028 || c == 0x2029) return FALSE;
    }
    return TRUE;
}

static void stroke(Keyboard *k, guint code, gboolean shifted) {
    if (shifted) k->emit(k->target, KEY_LEFTSHIFT, TRUE);
    k->emit(k->target, code, TRUE);
    k->emit(k->target, code, FALSE);
    if (shifted) k->emit(k->target, KEY_LEFTSHIFT, FALSE);
}

void keyboard_paste(Keyboard *k) {
    k->emit(k->target, KEY_LEFTCTRL, TRUE);
    stroke(k, KEY_V, FALSE);
    k->emit(k->target, KEY_LEFTCTRL, FALSE);
}

static gboolean type_character(Keyboard *k, gunichar c) {
    // XKB uses evdev codes plus eight. Look up the active layout instead of
    // assuming a US keyboard, and avoid triggering application shortcuts.
    xkb_keysym_t symbol = xkb_utf32_to_keysym(c);
    for (guint code = 9; code <= MIN(xkb_keymap_max_keycode(k->map), 255u); code++) {
        for (guint level = 0; level < 2; level++) {
            const xkb_keysym_t *syms;
            if (xkb_keymap_key_get_syms_by_level(k->map, code, k->group, level, &syms) == 1 &&
                syms[0] == symbol) {
                stroke(k, code - 8, level ^ (k->caps && g_unichar_isalpha(c)));
                return TRUE;
            }
        }
    }
    return FALSE;
}

void keyboard_character(Keyboard *k, gunichar c) {
    if (!k->map) {
        struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        if (!ctx) return;
        k->map = xkb_keymap_new_from_names(ctx, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
        xkb_context_unref(ctx);
        if (!k->map) return;
    }
    if (type_character(k, c)) return;
    // GTK and IBus accept Unicode via Ctrl+Shift+U, hex digits, Space.
    // Do not put typed text on the desktop clipboard.
    char hex[8];
    g_snprintf(hex, sizeof hex, "%x", c);
    k->emit(k->target, KEY_LEFTCTRL, TRUE);
    stroke(k, KEY_U, TRUE);
    k->emit(k->target, KEY_LEFTCTRL, FALSE);
    for (char *d = hex; *d; d++) type_character(k, *d);
    stroke(k, KEY_SPACE, FALSE);
}

void keyboard_send(Keyboard *k, guint key, const char *text) {
    if (key) {
        if (keyboard_key_allowed(key)) stroke(k, key, FALSE);
        return;
    }
    for (const char *p = text; *p; p = g_utf8_next_char(p))
        keyboard_character(k, g_utf8_get_char(p));
}
