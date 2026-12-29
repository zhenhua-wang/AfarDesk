// SPDX-License-Identifier: GPL-2.0-or-later
#include "pairing.h"
#include <glib/gstdio.h>
#include <errno.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

gboolean valid_relay(const char *address) {
    if (!g_strcmp0(address, AUTO_RELAY)) return TRUE;
    if (!address || !g_regex_match_simple("^[A-Za-z0-9]([A-Za-z0-9.-]{0,251}[A-Za-z0-9])?:[0-9]{1,5}\\z",
                                          address, 0, 0) || strstr(address, "..")) return FALSE;
    guint64 port = g_ascii_strtoull(strrchr(address, ':') + 1, NULL, 10);
    return port > 0 && port <= 65535;
}

gboolean using_wayland(void) {
    return g_getenv("WAYLAND_DISPLAY") || !g_strcmp0(g_getenv("XDG_SESSION_TYPE"), "wayland");
}

static char *pairing_path(void) {
    return g_build_filename(g_get_user_config_dir(), "afardesk", "phone.ini", NULL);
}

static int pairing_lock(void) {
    g_autofree char *path = pairing_path();
    g_autofree char *dir = g_path_get_dirname(path);
    g_autofree char *name = g_strconcat(path, ".lock", NULL);
    if (g_mkdir_with_parents(dir, 0700)) return -1;
    int fd = g_open(name, O_CREAT | O_CLOEXEC | O_RDWR | O_NOFOLLOW, 0600);
    if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB)) {
        int result = errno == EWOULDBLOCK ? PAIRING_BUSY : -1;
        close(fd);
        return result;
    }
    return fd;
}

GKeyFile *pairing_load(void) {
    g_autofree char *path = pairing_path();
    GKeyFile *file = g_key_file_new();
    g_key_file_load_from_file(file, path, G_KEY_FILE_NONE, NULL);
    return file;
}

gboolean pairing_save(GKeyFile *file) {
    g_autofree char *path = pairing_path();
    g_autofree char *contents = g_key_file_to_data(file, NULL, NULL);
    return g_file_set_contents_full(path, contents, -1,
        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
}

// This is a local preference for one paired phone. The host holds the lock
// while sharing, so the setting cannot change underneath an active session.
static gboolean set_preference(const char *name, gboolean enabled) {
    int fd = pairing_lock();
    if (fd < 0) return FALSE;
    g_autoptr(GKeyFile) file = pairing_load();
    gboolean ok = g_key_file_has_group(file, "pair");
    if (ok) {
        g_key_file_set_boolean(file, "pair", name, enabled);
        ok = pairing_save(file);
    }
    close(fd);
    return ok;
}

gboolean pairing_set_paste(gboolean enabled) {
    return set_preference("paste", enabled);
}

// Missing (including pre-upgrade pairings) or malformed means direct only.
gboolean pairing_allows_relay(GKeyFile *file) {
    return g_key_file_get_boolean(file, "pair", "allow-relay", NULL);
}

gboolean pairing_set_relay(gboolean enabled) {
    return set_preference("allow-relay", enabled);
}

gboolean pairing_forget(gboolean revoke) {
    g_autofree char *path = pairing_path();
    int fd = pairing_lock();
    if (fd < 0) return FALSE;
    gboolean ok = TRUE;
    if (revoke) ok = !g_unlink(path);
    else {
        g_autoptr(GKeyFile) file = pairing_load();
        if (g_key_file_remove_group(file, "auto", NULL)) ok = pairing_save(file);
    }
    close(fd);
    return ok;
}

gboolean pairing_auto(GKeyFile *file, const char *relay) {
    g_autofree char *saved = g_key_file_get_string(file, "pair", "relay", NULL);
    if (!valid_relay(relay) || g_strcmp0(saved, relay)) return FALSE;
    g_autoptr(GError) error = NULL;
    g_key_file_get_boolean(file, "auto", "control", &error);
    if (error) return FALSE;
    if (!using_wayland()) return !g_key_file_has_key(file, "auto", "restore", NULL);
    g_autofree char *token = g_key_file_get_string(file, "auto", "restore", NULL);
    return token && *token;
}

int pairing_acquire(GKeyFile *file, const char *relay, ShareMode mode, gboolean control) {
    int fd = pairing_lock();
    if (fd < 0) return fd;
    g_autofree char *path = pairing_path();
    g_autoptr(GError) error = NULL;
    gboolean exists = g_key_file_load_from_file(file, path, G_KEY_FILE_NONE, &error);
    g_autofree char *saved = g_key_file_get_string(file, "pair", "relay", NULL);
    gboolean valid = exists ? !g_strcmp0(saved, relay) : g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT);
    gboolean same = pairing_auto(file, relay) &&
        control == g_key_file_get_boolean(file, "auto", "control", NULL);
    if (!valid || (mode == RESUME && !same)) {
        close(fd);
        return -1;
    }
    if (mode == MANUAL || !same) g_key_file_remove_group(file, "auto", NULL);
    return fd;
}

// New pairings are only committed after the authenticated phone accepts the token.
gboolean pairing_granted(GKeyFile *file, ShareMode mode, gboolean control, const char *token) {
    g_key_file_remove_group(file, "auto", NULL);
    if (mode != MANUAL && (!using_wayland() || (token && *token))) {
        g_key_file_set_boolean(file, "auto", "control", control);
        if (token) g_key_file_set_string(file, "auto", "restore", token);
    }
    return !g_key_file_has_group(file, "pair") || pairing_save(file);
}
