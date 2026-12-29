// SPDX-License-Identifier: GPL-2.0-or-later
#define _GNU_SOURCE
#include "computers.h"
#include <glib/gstdio.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

gboolean pc_access_valid(unsigned mask) {
    return (mask & (PC_VIEW | PC_TERMINAL)) && !(mask & ~(PC_VIEW | PC_CONTROL | PC_TERMINAL)) &&
           (!(mask & PC_CONTROL) || (mask & PC_VIEW));
}

gboolean pc_id_valid(const char *id) {
    return id && strlen(id) == PC_ID && strspn(id, "0123456789abcdef") == PC_ID;
}

gboolean pc_name_valid(const char *name) {
    return name && *name && strlen(name) < PC_NAME &&
           strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == strlen(name);
}

char *pc_config_path(const char *file) {
    return g_build_filename(g_get_user_config_dir(), "afardesk", "computers", file, NULL);
}

char *pc_directory(PcList list) {
    return pc_config_path(list == PC_GUEST ? "guests" : "remotes");
}

static gboolean private_path(const char *path, gboolean directory) {
    struct stat st;
    return !lstat(path, &st) && st.st_uid == getuid() && !(st.st_mode & 0077) &&
           (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode));
}

static gboolean private_dir(const char *path) {
    return !g_mkdir_with_parents(path, 0700) && private_path(path, TRUE);
}

gboolean pc_prepare(void) {
    g_autofree char *root = pc_config_path(NULL);
    g_autofree char *allowed = pc_directory(PC_GUEST);
    g_autofree char *saved = pc_directory(PC_REMOTE);
    return private_dir(root) && private_dir(allowed) && private_dir(saved);
}

char *pc_device_path(PcList list, const char *id, const char *suffix) {
    if (!pc_id_valid(id)) return NULL;
    g_autofree char *dir = pc_directory(list);
    g_autofree char *file = g_strconcat(id, suffix, NULL);
    return g_build_filename(dir, file, NULL);
}

GKeyFile *pc_load(PcList list, const char *id) {
    g_autofree char *path = pc_device_path(list, id, ".ini");
    g_autoptr(GKeyFile) entry = g_key_file_new();
    if (!path || !private_path(path, FALSE) ||
        !g_key_file_load_from_file(entry, path, G_KEY_FILE_NONE, NULL)) return NULL;
    g_autofree char *name = g_key_file_get_string(entry, "device", "name", NULL);
    if (!pc_name_valid(name) ||
        !pc_access_valid(g_key_file_get_integer(entry, "device", "access", NULL))) return NULL;
    return g_steal_pointer(&entry);
}

gboolean pc_save(PcList list, const char *id, GKeyFile *device) {
    g_autofree char *path = pc_device_path(list, id, ".ini");
    g_autofree char *text = g_key_file_to_data(device, NULL, NULL);
    return path && g_file_set_contents_full(path, text, -1,
        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
}

gboolean pc_remove(PcList list, const char *id) {
    g_autofree char *file = pc_device_path(list, id, ".ini");
    if (!file) return FALSE;
    gboolean removed = g_unlink(file) == 0;
    if (!removed && errno != ENOENT) return FALSE;
    g_autofree char *keys = pc_device_path(list, id, list == PC_GUEST ? ".pub" : ".known");
    g_unlink(keys);
    if (list == PC_GUEST) {
        g_autofree char *restore = pc_device_path(list, id, ".restore");
        g_unlink(restore);
    }
    return removed;
}

char *pc_sibling(const char *binary) {
    g_autofree char *self = g_file_read_link("/proc/self/exe", NULL);
    if (!self) return NULL;
    g_autofree char *dir = g_path_get_dirname(self);
    return g_build_filename(dir, binary, NULL);
}

gboolean pc_own_peer(int fd) {
    struct ucred cred;
    socklen_t len = sizeof cred;
    return !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) && cred.uid == getuid();
}

// Local dashboard commands stay under the user's private runtime directory.
// One packet is one bounded message. The listener holds the process lock.
int pc_local_socket(unsigned role, gboolean listen_mode) {
    g_autofree char *dir = g_build_filename(g_get_user_runtime_dir(), "afardesk", NULL);
    g_autofree char *path = g_build_filename(dir, role == PC_VIEW ? "desktop.sock" : "terminal.sock", NULL);
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    if (strlen(path) >= sizeof addr.sun_path ||
        !(listen_mode ? private_dir(dir) : private_path(dir, TRUE))) return -1;
    g_strlcpy(addr.sun_path, path, sizeof addr.sun_path);
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return -1;
    if (listen_mode) {
        g_unlink(path);
        if (!bind(fd, (struct sockaddr *)&addr, sizeof addr) && !listen(fd, 8)) return fd;
    } else if (!connect(fd, (struct sockaddr *)&addr, sizeof addr) && pc_own_peer(fd)) return fd;
    close(fd);
    return -1;
}

gboolean pc_send(int fd, const char *message) {
    size_t n = strlen(message);
    return send(fd, message, n, MSG_NOSIGNAL) == (ssize_t)n;
}
