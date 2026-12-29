// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/pc-protocol.h"
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>

static void invitations(void) {
    PcTicket ticket = {.hint = 2}, decoded;
    memset(ticket.endpoint, 0xff, PC_KEY);
    memset(ticket.secret, 0xfa, PC_KEY);
    for (int mask = 0; mask <= 255; mask++) {
        gboolean valid = mask == 1 || mask == 3 || mask == 4 || mask == 5 || mask == 7;
        ticket.access = mask;
        g_autofree char *code = pc_code(&ticket);
        g_assert_cmpuint(strlen(code), ==, PC_CODE_LENGTH);
        g_assert_null(strpbrk(code, "+/= \n"));
        g_assert_cmpint(pc_parse_code(code, &decoded), ==, valid);
        if (valid) g_assert_cmpmem(&decoded, sizeof decoded, &ticket, sizeof ticket);
        code[PC_CODE_LENGTH - 1] = '!';
        g_assert_false(pc_parse_code(code, &decoded));
    }
    g_assert_false(pc_parse_code("afarpc1-", &decoded));
    g_assert_false(pc_name_valid("office\nassistant"));
    g_assert_false(pc_name_valid("../etc"));
    g_assert_false(pc_id_valid("a"));
    g_assert_null(pc_device_path(PC_GUEST, "../phone", ".ini"));
}

static void devices(void) {
    g_assert_true(pc_prepare());
    g_autofree char *id = g_compute_checksum_for_string(G_CHECKSUM_SHA256, "temporary", -1);
    g_autofree char *path = pc_device_path(PC_GUEST, id, ".ini");
    g_autofree char *restore = pc_device_path(PC_GUEST, id, ".restore");
    g_autofree char *pub = pc_device_path(PC_GUEST, id, ".pub");
    g_autofree char *known = pc_device_path(PC_REMOTE, id, ".known");
    g_autoptr(GKeyFile) file = g_key_file_new();
    g_key_file_set_string(file, "device", "name", "Studio-Linux");
    g_key_file_set_integer(file, "device", "access", PC_CONTROL);
    g_assert_true(pc_save(PC_GUEST, id, file));
    g_assert_null(pc_load(PC_GUEST, id));
    g_key_file_set_integer(file, "device", "access", PC_VIEW | PC_CONTROL);
    g_assert_true(pc_save(PC_GUEST, id, file));
    g_assert_true(pc_save(PC_REMOTE, id, file));
    struct stat st;
    g_assert_cmpint(stat(path, &st), ==, 0);
    g_assert_cmpuint(st.st_mode & 0777, ==, 0600);
    g_autoptr(GKeyFile) guest = pc_load(PC_GUEST, id);
    g_assert_nonnull(guest);
    g_assert_cmpint(g_chmod(path, 0644), ==, 0);
    g_assert_null(pc_load(PC_GUEST, id));

    guint8 blob[51] = "\0\0\0\x0bssh-ed25519\0\0\0\x20";
    memset(blob + 19, 7, 32);
    g_autofree char *key = g_base64_encode(blob, sizeof blob);
    g_assert_true(pc_ssh_key_valid(key));
    g_assert_true(pc_write_key(PC_GUEST, id, key));
    g_assert_true(pc_write_key(PC_REMOTE, id, key));
    g_autofree char *text = NULL;
    g_assert_true(g_file_get_contents(pub, &text, NULL, NULL));
    g_assert_true(g_str_has_prefix(text, "restrict,pty ssh-ed25519 "));
    g_autofree char *extra = g_strconcat(key, "\nssh-ed25519 ", key, NULL);
    g_assert_false(pc_write_key(PC_GUEST, id, extra));
    key[3] = '/';
    g_assert_false(pc_ssh_key_valid(key));

    g_assert_true(g_file_set_contents(restore, "test", -1, NULL));
    g_assert_true(pc_remove(PC_GUEST, id));
    g_assert_false(g_file_test(pub, G_FILE_TEST_EXISTS));
    g_assert_false(g_file_test(restore, G_FILE_TEST_EXISTS));
    g_assert_null(pc_load(PC_GUEST, id));
    g_assert_true(g_file_test(known, G_FILE_TEST_EXISTS));
    g_autoptr(GKeyFile) remote = pc_load(PC_REMOTE, id);
    g_assert_nonnull(remote);
    g_assert_true(pc_remove(PC_REMOTE, id));
    g_assert_false(g_file_test(known, G_FILE_TEST_EXISTS));
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
    g_test_add_func("/computers/invitations", invitations);
    g_test_add_func("/computers/devices", devices);
    return g_test_run();
}
