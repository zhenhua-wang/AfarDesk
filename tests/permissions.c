// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/pairing.h"
#include <glib/gstdio.h>
#include <unistd.h>

static const char *relay = "example.org:8443";

static void addresses(void) {
    g_assert_true(valid_relay(AUTO_RELAY));
    g_assert_false(valid_relay(""));
    g_assert_true(valid_relay(relay));
    g_assert_true(valid_relay("127.0.0.1:65535"));
    g_assert_false(valid_relay("example.org:65536"));
    g_assert_false(valid_relay("example.org:0"));
    g_assert_false(valid_relay("https://example.org:443"));
    g_assert_false(valid_relay("example.org:80\n"));
}

static void permissions(void) {
    g_autoptr(GKeyFile) file = g_key_file_new();
    g_setenv("XDG_SESSION_TYPE", "x11", TRUE);
    g_unsetenv("WAYLAND_DISPLAY");
    g_assert_false(pairing_auto(file, relay));
    g_assert_false(pairing_allows_relay(file));
    g_assert_false(pairing_set_relay(TRUE));
    g_assert_false(pairing_set_paste(TRUE));
    g_assert_cmpint(pairing_acquire(file, relay, RESUME, FALSE), ==, -1);
    int lock = pairing_acquire(file, relay, REMEMBER, FALSE);
    g_assert_cmpint(lock, >=, 0);
    g_assert_cmpint(pairing_acquire(file, relay, MANUAL, FALSE), ==, PAIRING_BUSY);
    g_assert_true(pairing_granted(file, REMEMBER, FALSE, NULL));
    g_autoptr(GKeyFile) empty = pairing_load();
    g_assert_false(g_key_file_has_group(empty, "auto"));

    g_key_file_set_string(file, "pair", "relay", relay);
    g_key_file_set_string(file, "pair", "token", "synthetic-token");
    g_assert_true(pairing_save(file));
    g_assert_false(pairing_set_paste(TRUE));
    g_assert_false(pairing_set_relay(TRUE));
    g_assert_false(pairing_forget(TRUE));
    g_assert_false(pairing_forget(FALSE));
    close(lock);
    g_assert_true(pairing_set_paste(TRUE));
    g_autoptr(GKeyFile) saved = pairing_load();
    g_assert_false(pairing_allows_relay(saved));
    g_assert_true(pairing_set_relay(TRUE));
    g_autoptr(GKeyFile) opt_in = pairing_load();
    g_assert_true(pairing_allows_relay(opt_in));
    g_assert_true(pairing_auto(opt_in, relay));
    g_assert_true(pairing_set_relay(FALSE));
    g_autoptr(GKeyFile) direct = pairing_load();
    g_assert_false(pairing_allows_relay(direct));
    g_autofree char *original = g_key_file_get_string(direct, "pair", "token", NULL);
    g_assert_cmpstr(original, ==, "synthetic-token");
    g_key_file_set_string(direct, "pair", "allow-relay", "invalid");
    g_assert_false(pairing_allows_relay(direct));
    g_assert_true(g_key_file_get_boolean(saved, "pair", "paste", NULL));
    g_assert_true(pairing_set_paste(FALSE));
    g_assert_true(pairing_auto(saved, relay));
    g_assert_false(pairing_auto(saved, AUTO_RELAY));
    g_assert_false(pairing_auto(saved, "other.org:8443"));
    g_assert_false(g_key_file_get_boolean(saved, "auto", "control", NULL));
    g_assert_cmpint(pairing_acquire(saved, relay, RESUME, TRUE), ==, -1);
    g_assert_cmpint(pairing_acquire(saved, "other.org:8443", MANUAL, FALSE), ==, -1);
    lock = pairing_acquire(saved, relay, RESUME, FALSE);
    g_assert_cmpint(lock, >=, 0);
    close(lock);
    g_key_file_set_string(saved, "auto", "control", "invalid");
    g_assert_false(pairing_auto(saved, relay));
    g_key_file_set_boolean(saved, "auto", "control", FALSE);

    g_setenv("XDG_SESSION_TYPE", "wayland", TRUE);
    g_assert_false(pairing_auto(saved, relay));
    g_key_file_set_string(saved, "auto", "restore", "");
    g_assert_false(pairing_auto(saved, relay));
    g_assert_cmpint(pairing_acquire(saved, relay, RESUME, FALSE), ==, -1);
    g_assert_true(pairing_granted(file, REMEMBER, TRUE, "first"));
    g_assert_true(pairing_granted(file, RESUME, TRUE, "next"));
    g_autoptr(GKeyFile) restored = pairing_load();
    g_autofree char *token = g_key_file_get_string(restored, "auto", "restore", NULL);
    g_assert_cmpstr(token, ==, "next");
    g_assert_true(pairing_auto(restored, relay));
    g_assert_true(pairing_granted(file, RESUME, TRUE, NULL));
    g_assert_false(pairing_auto(file, relay));
    g_assert_true(pairing_granted(file, REMEMBER, FALSE, "another"));
    g_assert_true(pairing_forget(FALSE));
    g_autoptr(GKeyFile) disabled = pairing_load();
    g_assert_false(g_key_file_has_group(disabled, "auto"));
    g_assert_true(g_key_file_has_group(disabled, "pair"));
    g_assert_true(pairing_forget(TRUE));
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
    g_test_add_func("/relay/addresses", addresses);
    g_test_add_func("/phone/permissions", permissions);
    return g_test_run();
}
