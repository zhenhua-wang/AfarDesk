// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <libportal/portal.h>
#include "pointer.h"

typedef struct WaylandInput WaylandInput;

// The portal wire protocol uses 0 for vertical. libportal 0.11 reverses the
// enum names and forwards the value unchanged to NotifyPointerAxisDiscrete.
static inline void wayland_scroll(XdpSession *session, int steps) {
    xdp_session_pointer_axis_discrete(session, 0, steps);
}

WaylandInput *wayland_input_new(XdpSession *session, guint node, GVariant *properties,
                                gboolean keyboard, const char *session_path);
gboolean wayland_input_ready(WaylandInput *input);
gboolean wayland_input_can_scroll(WaylandInput *input);
gboolean wayland_input_can_type(WaylandInput *input);
void wayland_input_type(WaylandInput *input, guint key, const char *text);
void wayland_input_tap(WaylandInput *input, guint16 x, guint16 y, int button, PointerSpace fallback);
void wayland_input_cancel(WaylandInput *input);
void wayland_input_free(WaylandInput *input);
