// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/i18n.h"
#include <glib/gstdio.h>

static void check(const char *locale, Language expected) {
    g_setenv("LANGUAGE", locale, TRUE);
    language_load();
    g_assert_cmpstr(T(language_code), ==, expected == LANG_CHINESE ? "中文" : "EN");
    g_assert_cmpstr(T(devices), ==, expected == LANG_CHINESE ? "我的设备" : "My devices");
    for (int i = 0; i < MSG_COUNT; i++) {
        const char *text = translate(i);
        g_assert_true(text && *text && g_utf8_validate(text, -1, NULL));
    }
}

int main(void) {
    g_autofree char *tmp = g_dir_make_tmp("afardesk-language-XXXXXX", NULL);
    g_assert_nonnull(tmp);
    g_setenv("XDG_CONFIG_HOME", tmp, TRUE);
    g_autofree char *dir = g_build_filename(tmp, "afardesk", NULL);
    g_autofree char *file = g_build_filename(dir, "language", NULL);

    check("zh_CN.UTF-8", LANG_CHINESE);
    check("zh-Hans", LANG_CHINESE);
    check("zh_TW:en", LANG_CHINESE);
    check("en_GB", LANG_ENGLISH);
    check("C", LANG_ENGLISH);
    check("fr_FR:zh_CN", LANG_ENGLISH);
    check("zhx", LANG_ENGLISH);
    g_assert_cmpint(language_preference(), ==, LANG_SYSTEM);
    g_assert_false(g_file_test(dir, G_FILE_TEST_EXISTS));

    g_assert_true(language_save(LANG_CHINESE));
    check("en_US", LANG_CHINESE);
    g_assert_true(language_save(LANG_ENGLISH));
    check("zh_CN", LANG_ENGLISH);
    g_assert_true(language_save(LANG_SYSTEM));
    check("zh_CN", LANG_CHINESE);
    check("de_DE", LANG_ENGLISH);

    g_assert_true(g_file_set_contents(file, "unknown", -1, NULL));
    check("zh", LANG_CHINESE);
    g_assert_cmpint(language_preference(), ==, LANG_SYSTEM);
    g_assert_cmpint(g_remove(file), ==, 0);
    g_assert_cmpint(g_rmdir(dir), ==, 0);
    g_assert_cmpint(g_rmdir(tmp), ==, 0);
    return 0;
}
