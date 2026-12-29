// SPDX-License-Identifier: GPL-2.0-or-later
#include "i18n.h"
#include <string.h>

static const char *const messages[MSG_COUNT][2] = {
#define MESSAGE(key, en, zh) [MSG_##key] = {en, zh},
#include "messages.inc"
#undef MESSAGE
};
static const char *const codes[LANG_COUNT] = {"system", "en", "zh"};
static Language preference, current;

static void select_language(Language choice) {
    preference = choice;
    if (choice == LANG_SYSTEM) {
        // Honor the primary message locale, including zh-Hans and zh_CN.UTF-8.
        const char *locale = g_get_language_names()[0];
        gboolean chinese = !g_ascii_strncasecmp(locale, "zh", 2) &&
                           (!locale[2] || strchr("_-.@", locale[2]));
        choice = chinese ? LANG_CHINESE : LANG_ENGLISH;
    }
    current = choice;
}

// Keep this independent of the credentials and locks used by the services.
static char *language_path(void) {
    return g_build_filename(g_get_user_config_dir(), "afardesk", "language", NULL);
}

void language_load(void) {
    g_autofree char *path = language_path();
    g_autofree char *code = NULL;
    Language choice = LANG_SYSTEM;
    if (g_file_get_contents(path, &code, NULL, NULL)) {
        g_strstrip(code);
        for (int i = 0; i < LANG_COUNT; i++)
            if (!strcmp(code, codes[i])) choice = i;
    }
    select_language(choice);
}

gboolean language_save(Language choice) {
    if ((unsigned)choice >= LANG_COUNT) return FALSE;
    g_autofree char *path = language_path();
    g_autofree char *dir = g_path_get_dirname(path);
    if (g_mkdir_with_parents(dir, 0700) ||
        !g_file_set_contents_full(path, codes[choice], -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL))
        return FALSE;
    select_language(choice);
    return TRUE;
}

Language language_preference(void) { return preference; }

const char *translate(MessageId id) {
    return messages[id][current == LANG_CHINESE];
}
