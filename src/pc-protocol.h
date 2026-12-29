// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "computers.h"

// Only byte arrays and single bytes on the wire. All text is NUL terminated.
// No local pathname, port or shell command may come from a peer.
typedef struct {
    guint8 hint, access;
    guint8 endpoint[PC_KEY], secret[PC_KEY];
} PcTicket;
G_STATIC_ASSERT(sizeof(PcTicket) == 66);

enum { PC_SSH = 69 }; // base64 OpenSSH Ed25519 public key, without type or comment
typedef struct {
    guint8 action; // P = pair, D = desktop, T = terminal
    guint8 secret[PC_KEY];
    char name[PC_NAME], ssh[PC_SSH];
} PcRequest;

typedef struct {
    guint8 access, token[PC_KEY], desktop[PC_KEY], terminal[PC_KEY];
    char name[PC_NAME], user[PC_NAME], ssh[PC_SSH];
} PcGrant;

char *pc_code(const PcTicket *ticket);
gboolean pc_parse_code(const char *code, PcTicket *ticket);
gboolean pc_ssh_key_valid(const char key[PC_SSH]);
gboolean pc_ssh_key(gboolean server, char public_key[PC_SSH]);
gboolean pc_write_key(PcList list, const char *id, const char *key);
GSubprocess *pc_start_shell(int fd, const char *id);
int pc_ssh(const char *id);
int pc_serve(unsigned role);
