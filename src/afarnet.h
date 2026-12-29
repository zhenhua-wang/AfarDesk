// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdbool.h>

// network/src/lib.rs owns the endpoint. Each accepted fd belongs to the caller.
typedef struct AfarNet AfarNet;
enum { AFAR_CHECKING, AFAR_DIRECT, AFAR_RELAY, AFAR_NO_DIRECT };
// Convert the host's gboolean (libvncserver defines TRUE as -1) to C bool.
AfarNet *afarnet_open(const unsigned char key[32], unsigned char id[32], bool allow_relay);
// Separate ALPN, always direct. A dialed fd yields a local 1 once pinned.
AfarNet *afarnet_computers(const unsigned char key[32], unsigned char id[32]);
void afarnet_public(const unsigned char key[32], unsigned char id[32]);
typedef struct AfarDial AfarDial;
// The fd is borrowed until afarnet_hangup closes it and joins the worker.
AfarDial *afarnet_dial_pc(const unsigned char id[32], int hint, int *fd);
void afarnet_hangup(AfarDial *dial);
int afarnet_online(AfarNet *host);
int afarnet_accept(AfarNet *host, unsigned int timeout_seconds);
int afarnet_route(AfarNet *host);
void afarnet_stop(AfarNet *host);
void afarnet_close(AfarNet *host);
