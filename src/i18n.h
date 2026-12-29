// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <glib.h>

typedef enum { LANG_SYSTEM, LANG_ENGLISH, LANG_CHINESE, LANG_COUNT } Language;
typedef enum {
#define MESSAGE(key, en, zh) MSG_##key,
#include "messages.inc"
#undef MESSAGE
    MSG_COUNT
} MessageId;

void language_load(void);
gboolean language_save(Language choice);
Language language_preference(void);
const char *translate(MessageId id);
#define T(key) translate(MSG_##key)
