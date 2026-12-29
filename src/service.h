// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gio/gio.h>

typedef enum {
    SERVICE_CHECK, SERVICE_START, SERVICE_STOP, SERVICE_ENABLE, SERVICE_DISABLE, SERVICE_DISCONNECT
} ServiceAction;

typedef enum { PATH_IDLE, PATH_UNKNOWN, PATH_DIRECT, PATH_RELAY } SessionPath;

typedef struct {
    gboolean available, installed, enabled, running, failed, retrying, needs_reload;
    SessionPath path;
    int exit_code, phone_error;
} ServiceInfo;

typedef void (*ServiceChanged)(ServiceInfo info, gboolean action_failed);
SessionPath session_path(const char *event);
ServiceInfo service_parse_status(const char *output);
void service_watch(ServiceChanged changed);
void service_refresh(void);
void service_request(ServiceAction action);
