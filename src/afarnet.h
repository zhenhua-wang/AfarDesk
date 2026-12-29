// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// network/src/lib.rs owns the endpoint. Each accepted fd belongs to the caller.
typedef struct AfarNet AfarNet;
AfarNet *afarnet_open(const unsigned char key[32], unsigned char id[32]);
int afarnet_online(AfarNet *host);
int afarnet_accept(AfarNet *host, unsigned int timeout_seconds);
void afarnet_stop(AfarNet *host);
void afarnet_close(AfarNet *host);
