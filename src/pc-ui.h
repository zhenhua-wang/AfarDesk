// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "desktop.h"

typedef void (*PcView)(const char *id, const char *name, gboolean control);
void pc_ui_init(Desktop *desktop, PcView open_view);
void pc_phone_status(gboolean paired, gboolean pairing);
gboolean pc_has_computers(void);
gboolean pc_launch_terminal(const char *id);
