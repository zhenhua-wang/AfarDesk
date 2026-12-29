// SPDX-License-Identifier: GPL-2.0-or-later
#include "pc-protocol.h"

char *pc_code(const PcTicket *ticket) {
    g_autofree char *text = g_base64_encode((const guint8 *)ticket, sizeof *ticket);
    g_strdelimit(text, "+", '-');
    g_strdelimit(text, "/", '_');
    return g_strconcat(PC_INVITE, text, NULL);
}

gboolean pc_parse_code(const char *code, PcTicket *ticket) {
    if (!code || strlen(code) != PC_CODE_LENGTH || !g_str_has_prefix(code, PC_INVITE)) return FALSE;
    g_autofree char *data = g_strdup(code + strlen(PC_INVITE));
    g_strdelimit(data, "-", '+');
    g_strdelimit(data, "_", '/');
    gsize len;
    g_autofree guint8 *raw = g_base64_decode(data, &len);
    if (len != sizeof *ticket) return FALSE;
    memcpy(ticket, raw, len);
    g_autofree char *canonical = pc_code(ticket);
    return !strcmp(canonical, code) && pc_access_valid(ticket->access);
}

// Accept exactly one Ed25519 public-key blob. Never accept key options,
// certificates, comments or additional authorized_keys lines from the wire.
gboolean pc_ssh_key_valid(const char key[PC_SSH]) {
    static const char prefix[] = "\0\0\0\x0bssh-ed25519\0\0\0\x20";
    if (strnlen(key, PC_SSH) != PC_SSH - 1) return FALSE;
    gsize n;
    g_autofree guchar *decoded = g_base64_decode(key, &n);
    if (n != sizeof prefix - 1 + 32 || memcmp(decoded, prefix, sizeof prefix - 1)) return FALSE;
    g_autofree char *canonical = g_base64_encode(decoded, n);
    return !strcmp(canonical, key);
}

gboolean pc_write_key(PcList list, const char *id, const char *key) {
    if (!pc_ssh_key_valid(key)) return FALSE;
    g_autofree char *path = pc_device_path(list, id, list == PC_GUEST ? ".pub" : ".known");
    g_autofree char *line = list == PC_GUEST ?
        g_strdup_printf("restrict,pty ssh-ed25519 %s\n", key) :
        g_strdup_printf("%s ssh-ed25519 %s\n", id, key);
    return path && g_file_set_contents_full(path, line, -1,
        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
}
