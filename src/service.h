// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gio/gio.h>

typedef enum {
    SERVICE_CHECK, SERVICE_START, SERVICE_STOP, SERVICE_ENABLE, SERVICE_DISABLE, SERVICE_DISCONNECT
} ServiceAction;

typedef struct {
    gboolean available, installed, enabled, running, failed, connected, retrying, needs_reload;
    int exit_code;
} ServiceInfo;

typedef void (*ServiceChanged)(ServiceInfo info, gboolean action_failed);
void service_watch(ServiceChanged changed);
void service_refresh(void);
void service_request(ServiceAction action);
