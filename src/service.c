// SPDX-License-Identifier: GPL-2.0-or-later
#include "service.h"

#define UNIT "afardesk.service"
#define MANAGER "org.freedesktop.systemd1"
#define MANAGER_PATH "/org/freedesktop/systemd1"
#define UNIT_PATH MANAGER_PATH "/unit/afardesk_2eservice"
#define PROPERTIES "--property=LoadState,ActiveState,UnitFileState,ExecMainStatus,StatusText,NeedDaemonReload"

static ServiceChanged notify;
static ServiceInfo info;
static char *local_unit;
static gboolean busy, failed;
static guint refresh_id;
static ServiceAction pending;
static GDBusConnection *session_bus;

SessionPath session_path(const char *event) {
    if (!strcmp(event, "direct")) return PATH_DIRECT;
    if (!strcmp(event, "relay")) return PATH_RELAY;
    if (!strcmp(event, "paired")) return PATH_UNKNOWN;
    return PATH_IDLE;
}

ServiceInfo service_parse_status(const char *output) {
    ServiceInfo state = {0};
    g_auto(GStrv) lines = g_strsplit(output, "\n", -1);
    for (char **line = lines; *line; line++) {
        const char *value = strchr(*line, '=');
        if (!value) continue;
        value++;
        if (g_str_has_prefix(*line, "LoadState=")) {
            state.available = TRUE;
            state.installed = !strcmp(value, "loaded");
        } else if (g_str_has_prefix(*line, "ActiveState=")) {
            state.running = !strcmp(value, "active") || !strcmp(value, "activating") ||
                            !strcmp(value, "reloading") || !strcmp(value, "deactivating");
            state.failed = !strcmp(value, "failed");
        } else if (g_str_has_prefix(*line, "StatusText=AfarDesk ")) {
            const char *event = value + strlen("AfarDesk ");
            state.path = session_path(event);
            state.retrying = !strcmp(event, "retrying");
            if (g_str_has_prefix(event, "phone-error "))
                state.phone_error = (int)g_ascii_strtoll(event + strlen("phone-error "), NULL, 10);
        } else if (g_str_has_prefix(*line, "NeedDaemonReload="))
            state.needs_reload = !strcmp(value, "yes");
        else if (g_str_has_prefix(*line, "UnitFileState="))
            state.enabled = !strcmp(value, "enabled");
        else if (g_str_has_prefix(*line, "ExecMainStatus="))
            state.exit_code = (int)g_ascii_strtoll(value, NULL, 10);
    }
    return state;
}

static void run(const char *verb, const char *unit, const char *option);

static void finished(GObject *object, GAsyncResult *result, gpointer data) {
    GSubprocess *cmd = G_SUBPROCESS(object);
    g_autofree char *out = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(cmd, result, &out, NULL, NULL) &&
                  g_subprocess_get_successful(cmd);
    const char *verb = data;
    if ((!strcmp(verb, "link") || !strcmp(verb, "daemon-reload")) && ok) {
        run("start", UNIT, NULL);
        return;
    }
    if (strcmp(verb, "show")) {
        failed = !ok;
        run("show", UNIT, PROPERTIES);
        return;
    }
    info = service_parse_status(out ?: "");
    busy = FALSE;
    if (pending != SERVICE_CHECK) {
        ServiceAction action = pending;
        pending = SERVICE_CHECK;
        service_request(action);
        return;
    }
    gboolean error = failed;
    failed = FALSE;
    notify(info, error);
}

static void run(const char *verb, const char *unit, const char *option) {
    busy = TRUE;
    g_autoptr(GSubprocess) cmd = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE |
        G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL, "systemctl", "--user", "--no-ask-password",
        "--no-pager", verb, unit, option, !strcmp(verb, "kill") ? "--kill-whom=main" : NULL, NULL);
    if (!cmd) {
        busy = FALSE;
        info = (ServiceInfo){0};
        notify(info, strcmp(verb, "show") != 0);
        return;
    }
    g_subprocess_communicate_utf8_async(cmd, NULL, NULL, finished, (gpointer)verb);
}

void service_request(ServiceAction action) {
    if (busy) {
        if (action != SERVICE_CHECK) pending = action;
        return;
    }
    switch (action) {
    case SERVICE_CHECK:
        run("show", UNIT, PROPERTIES);
        break;
    case SERVICE_START:
        // A build-tree unit can be linked just for this login without enabling it.
        if (!info.installed && local_unit) run("link", local_unit, "--runtime");
        else if (info.needs_reload) run("daemon-reload", NULL, NULL);
        else run("start", UNIT, NULL);
        break;
    case SERVICE_STOP: run("stop", UNIT, NULL); break;
    case SERVICE_ENABLE: run("enable", local_unit ?: UNIT, NULL); break;
    case SERVICE_DISABLE: run("disable", UNIT, NULL); break;
    case SERVICE_DISCONNECT:
        if (info.running && info.path != PATH_IDLE) run("kill", UNIT, "--signal=SIGUSR1");
        else service_refresh();
        break;
    }
}

static gboolean refresh(gpointer unused G_GNUC_UNUSED) {
    refresh_id = 0;
    service_request(SERVICE_CHECK);
    return G_SOURCE_REMOVE;
}

void service_refresh(void) {
    if (!refresh_id) refresh_id = g_timeout_add(120, refresh, NULL);
}

static void changed(GDBusConnection *bus G_GNUC_UNUSED, const char *sender G_GNUC_UNUSED,
                    const char *path G_GNUC_UNUSED, const char *interface G_GNUC_UNUSED,
                    const char *signal G_GNUC_UNUSED, GVariant *parameters G_GNUC_UNUSED,
                    gpointer data G_GNUC_UNUSED) {
    service_refresh();
}

static void watch_bus(GObject *source G_GNUC_UNUSED, GAsyncResult *result,
                      gpointer data G_GNUC_UNUSED) {
    GDBusConnection *bus = session_bus = g_bus_get_finish(result, NULL);
    if (!bus) return;
    g_dbus_connection_signal_subscribe(bus, MANAGER, "org.freedesktop.DBus.Properties",
        "PropertiesChanged", UNIT_PATH, NULL, 0, changed, NULL, NULL);
    g_dbus_connection_signal_subscribe(bus, MANAGER, MANAGER ".Manager",
        "UnitFilesChanged", MANAGER_PATH, NULL, 0, changed, NULL, NULL);
    g_dbus_connection_call(bus, MANAGER, MANAGER_PATH, MANAGER ".Manager", "Subscribe",
        NULL, NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, 3000, NULL, NULL, NULL);
}

void service_watch(ServiceChanged changed_callback) {
    notify = changed_callback;
    g_autofree char *self = g_file_read_link("/proc/self/exe", NULL);
    if (self) {
        g_autofree char *dir = g_path_get_dirname(self);
        g_autofree char *file = g_build_filename(dir, UNIT, NULL);
        if (g_file_test(file, G_FILE_TEST_IS_REGULAR)) local_unit = g_steal_pointer(&file);
    }
    g_bus_get(G_BUS_TYPE_SESSION, NULL, watch_bus, NULL);
    service_request(SERVICE_CHECK);
}
