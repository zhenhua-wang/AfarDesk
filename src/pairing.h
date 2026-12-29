// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <glib.h>

#define AUTO_RELAY "auto"
#define PAIRING_BUSY (-2)

typedef enum { MANUAL, REMEMBER, RESUME } ShareMode;

gboolean valid_relay(const char *address);
gboolean using_wayland(void);
GKeyFile *pairing_load(void);
gboolean pairing_save(GKeyFile *file);
gboolean pairing_set_paste(gboolean enabled);
gboolean pairing_allows_relay(GKeyFile *file);
gboolean pairing_set_relay(gboolean enabled);
gboolean pairing_forget(gboolean revoke);
gboolean pairing_auto(GKeyFile *file, const char *relay);
// The host holds the fd until sharing ends. PAIRING_BUSY denotes lock contention.
int pairing_acquire(GKeyFile *file, const char *relay, ShareMode mode, gboolean control);
gboolean pairing_granted(GKeyFile *file, ShareMode mode, gboolean control, const char *token);
