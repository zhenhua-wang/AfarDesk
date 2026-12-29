// SPDX-License-Identifier: GPL-2.0-or-later
#define _GNU_SOURCE
#include "afarnet.h"
#include "pc-protocol.h"
#include "pairing.h"
#include "host-status.h"
#include <fcntl.h>
#include <glib-unix.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef HAVE_SYSTEMD
#include <systemd/sd-daemon.h>
#endif

typedef struct {
    GSubprocess *child;
    char id[PC_ID + 1];
    int fd;
    guint watch;
} Session;

typedef struct {
    int fd, remote;
    guint watch, timeout, disconnected;
    gint64 deadline;
    PcTicket ticket;
    PcRequest request;
    PcGrant grant;
} Invitation;

static GMainLoop *loop;
static AfarNet *network;
static GThread *worker;
static guint8 public_id[PC_KEY];
static int hint = -1;
static unsigned role; // One process, one endpoint, one permitted session type.
static gboolean ensure_network(void);
static gboolean start_phone(gpointer unused);
static GSubprocess *phone;
static Invitation *offer;
static Session session;
static int pending;
static gint quitting;

static gboolean random_bytes(void *buffer, size_t size) {
    return getrandom(buffer, size, 0) == (ssize_t)size;
}

static void status(void) {
    const char *state = !session.child ? "waiting" : role == PC_VIEW ? "desktop" : "terminal";
    g_print("%s\n", state);
    fflush(stdout);
#ifdef HAVE_SYSTEMD
    // The phone worker reports its own path to the desktop unit.
    if (role == PC_TERMINAL) sd_notifyf(0, "STATUS=AfarDesk %s", state);
#endif
}

static void child_done(GObject *obj, GAsyncResult *res, gpointer data) {
    Session *s = data;
    g_subprocess_wait_finish(G_SUBPROCESS(obj), res, NULL);
    g_clear_handle_id(&s->watch, g_source_remove);
    close(s->fd);
    g_clear_object(&s->child);
    *s = (Session){0};
    status();
}

static void end_session(Session *s) {
    if (!s->child) return;
    shutdown(s->fd, SHUT_RDWR);
    g_subprocess_send_signal(s->child, SIGTERM);
}

static gboolean peer_left(int fd G_GNUC_UNUSED, GIOCondition condition G_GNUC_UNUSED, gpointer data) {
    Session *s = data;
    s->watch = 0;
    end_session(s);
    return G_SOURCE_REMOVE;
}

static GSubprocess *start_desktop(int fd, const char *id) {
    g_autofree char *path = pc_sibling("afardesk-host");
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_NONE);
    if (!path || (!g_getenv("DISPLAY") && !g_getenv("WAYLAND_DISPLAY"))) return NULL;
    int copy = fcntl(fd, F_DUPFD_CLOEXEC, 3);
    if (copy < 0) return NULL;
    g_subprocess_launcher_take_fd(launcher, copy, 3);
    if (!pc_send(fd, "Y")) return NULL;
    return g_subprocess_launcher_spawn(launcher, NULL, path, "--pc-desktop", id, NULL);
}

static gboolean start_session(int fd, PcRequest *req) {
    if (req->action != (role == PC_VIEW ? 'D' : 'T')) return FALSE;
    Session *s = &session;
    if (s->child) return FALSE;
    g_autofree char *id = g_compute_checksum_for_data(G_CHECKSUM_SHA256, req->secret, PC_KEY);
    g_autoptr(GKeyFile) allowed = pc_load(PC_GUEST, id);
    if (!allowed) return FALSE;
    unsigned access = g_key_file_get_integer(allowed, "device", "access", NULL);
    if (!(access & role)) return FALSE;
    s->child = role == PC_VIEW ? start_desktop(fd, id) : pc_start_shell(fd, id);
    if (!s->child) return FALSE;
    g_strlcpy(s->id, id, sizeof s->id);
    s->fd = fd;
    s->watch = g_unix_fd_add(fd, G_IO_ERR | G_IO_HUP, peer_left, s);
    g_subprocess_wait_async(s->child, NULL, child_done, s);
    status();
    return TRUE;
}

static void finish_offer(const char *result) {
    if (!offer) return;
    if (offer->grant.access && g_strcmp0(result, "ok")) {
        g_autofree char *id = g_compute_checksum_for_data(G_CHECKSUM_SHA256, offer->grant.token, PC_KEY);
        pc_remove(PC_GUEST, id);
    }
    if (result) pc_send(offer->fd, result);
    g_clear_handle_id(&offer->watch, g_source_remove);
    g_clear_handle_id(&offer->timeout, g_source_remove);
    g_clear_handle_id(&offer->disconnected, g_source_remove);
    close(offer->fd);
    if (offer->remote >= 0) close(offer->remote);
    OPENSSL_cleanse(offer, sizeof *offer);
    g_clear_pointer(&offer, g_free);
}

static gboolean expired(gpointer unused G_GNUC_UNUSED) {
    offer->timeout = 0;
    finish_offer("expired");
    return G_SOURCE_REMOVE;
}

static gboolean pairing_reply(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer unused G_GNUC_UNUSED) {
    offer->disconnected = 0;
    char reply;
    gboolean saved = offer->grant.access && recv(fd, &reply, 1, MSG_DONTWAIT) == 1 && reply == 'Y';
    finish_offer(saved ? "ok" : "cancelled");
    return G_SOURCE_REMOVE;
}

// The invitation is consumed by one matching request. No terminal or screen
// is opened here. An explicit decision on the host is required before saving.
static gboolean pair_request(int fd, PcRequest *req) {
    if (!offer || offer->remote >= 0 || g_get_monotonic_time() >= offer->deadline ||
        CRYPTO_memcmp(offer->ticket.secret, req->secret, PC_KEY) ||
        req->name[PC_NAME-1] || !pc_name_valid(req->name) ||
        ((offer->ticket.access & PC_TERMINAL) && !pc_ssh_key_valid(req->ssh))) return FALSE;
    guint32 number;
    if (!random_bytes(&number, sizeof number)) return FALSE;
    char check[7];
    g_snprintf(check, sizeof check, "%06u", number % 1000000);
    g_autofree char *prompt = g_strdup_printf("check %s %s", check, req->name);
    if (!pc_send(fd, check) || !pc_send(offer->fd, prompt)) return FALSE;
    offer->remote = fd;
    offer->request = *req;
    offer->disconnected = g_unix_fd_add(fd, G_IO_IN | G_IO_HUP | G_IO_ERR, pairing_reply, NULL);
    return TRUE;
}

static gboolean approve(void) {
    if (offer->remote < 0 || g_get_monotonic_time() >= offer->deadline) return FALSE;
    PcGrant *grant = &offer->grant;
    if (!random_bytes(grant->token, PC_KEY)) return FALSE;
    grant->access = offer->ticket.access;
    g_strlcpy(grant->name, pc_name_valid(g_get_host_name()) ? g_get_host_name() : "Linux", PC_NAME);
    g_autofree char *id = g_compute_checksum_for_data(G_CHECKSUM_SHA256, grant->token, PC_KEY);
    if (grant->access & PC_TERMINAL) {
        g_strlcpy(grant->user, g_get_user_name(), PC_NAME);
        if (!pc_write_key(PC_GUEST, id, offer->request.ssh)) return FALSE;
    }
    g_autoptr(GKeyFile) guest = g_key_file_new();
    g_key_file_set_string(guest, "device", "name", offer->request.name);
    g_key_file_set_integer(guest, "device", "access", grant->access);
    if (!pc_save(PC_GUEST, id, guest)) return FALSE;
    if (send(offer->remote, grant, sizeof *grant, MSG_NOSIGNAL) != sizeof *grant) {
        pc_remove(PC_GUEST, id);
        return FALSE;
    }
    return TRUE;
}

static gboolean invitation_input(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer unused G_GNUC_UNUSED) {
    char reply[2];
    if (recv(fd, reply, sizeof reply, 0) == 1 && reply[0] == 'Y' &&
        !offer->grant.access && approve()) return G_SOURCE_CONTINUE;
    offer->watch = 0;
    finish_offer("cancelled");
    return G_SOURCE_REMOVE;
}

// Publish both endpoint keys in one approved grant. The two systemd units
// can start simultaneously, so serialize first-time key creation.
static gboolean identity(unsigned which, guint8 key[PC_KEY]) {
    g_autofree char *path = pc_config_path(which == PC_VIEW ? "identity" : "terminal.identity");
    g_autofree char *lock = pc_config_path("identity.lock");
    int guard = open(lock, O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_RDWR, 0600);
    if (guard < 0) return FALSE;
    gboolean ok = FALSE;
    if (!flock(guard, LOCK_EX)) {
        int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd >= 0) {
            struct stat st;
            ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == getuid() &&
                !(st.st_mode & 0077) && st.st_size == PC_KEY && read(fd, key, PC_KEY) == PC_KEY;
            close(fd);
        } else if (errno == ENOENT && random_bytes(key, PC_KEY)) {
            ok = g_file_set_contents_full(path, (const char *)key, PC_KEY,
                G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
        }
    }
    close(guard);
    return ok;
}

static gboolean issue_ticket(void) {
    offer->ticket.hint = hint;
    memcpy(offer->ticket.endpoint, public_id, PC_KEY);
    g_autofree char *code = pc_code(&offer->ticket);
    if (!pc_send(offer->fd, code)) return FALSE;
    offer->deadline = g_get_monotonic_time() + PC_TTL * G_TIME_SPAN_SECOND;
    offer->timeout = g_timeout_add_seconds(PC_TTL, expired, NULL);
    return TRUE;
}

static gboolean new_offer(int fd, int mask) {
    if (offer || !pc_access_valid(mask) || role != ((mask & PC_VIEW) ? PC_VIEW : PC_TERMINAL)) return FALSE;
    g_autofree Invitation *inv = g_new0(Invitation, 1);
    inv->fd = fd;
    inv->remote = -1;
    inv->ticket.access = mask;
    if ((mask & PC_TERMINAL) && (!pc_name_valid(g_get_user_name()) ||
        !pc_ssh_key(TRUE, inv->grant.ssh))) {
        pc_send(fd, "ssh-missing");
        return FALSE;
    }
    if (!random_bytes(inv->ticket.secret, PC_KEY) || !ensure_network()) return FALSE;
    guint8 key[PC_KEY];
    if (role == PC_VIEW) {
        memcpy(inv->grant.desktop, public_id, PC_KEY);
        if (mask & PC_TERMINAL) {
            if (!identity(PC_TERMINAL, key)) return FALSE;
            afarnet_public(key, inv->grant.terminal);
        }
    } else {
        memcpy(inv->grant.terminal, public_id, PC_KEY);
        if (!identity(PC_VIEW, key)) return FALSE;
        afarnet_public(key, inv->grant.desktop);
    }
    OPENSSL_cleanse(key, sizeof key);
    offer = g_steal_pointer(&inv);
    offer->watch = g_unix_fd_add(fd, G_IO_IN | G_IO_HUP | G_IO_ERR, invitation_input, NULL);
    if (hint >= 0 && !issue_ticket()) finish_offer("cancelled");
    return TRUE;
}

static gboolean local_request(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer unused G_GNUC_UNUSED) {
    char cmd[96] = {0};
    ssize_t n = recv(fd, cmd, sizeof cmd - 1, MSG_TRUNC);
    if (n == 1 && cmd[0] == '?') {
        g_autofree char *state = g_strdup_printf("ready %s", session.child ? session.id : "-");
        pc_send(fd, state);
    } else if (n == 2 && cmd[0] == '+' && new_offer(fd, cmd[1] - '0')) {
        return G_SOURCE_REMOVE;
    } else if (n == PC_ID + 1 && cmd[0] == '-' && pc_id_valid(cmd + 1)) {
        if (!strcmp(session.id, cmd+1)) end_session(&session);
        pc_send(fd, "ok");
    } else if (n == 1 && cmd[0] == 'M' && role == PC_VIEW) {
        start_phone(NULL);
        pc_send(fd, "ok");
    } else pc_send(fd, "busy");
    close(fd);
    return G_SOURCE_REMOVE;
}

static gboolean accept_local(int listener, GIOCondition condition G_GNUC_UNUSED, gpointer unused G_GNUC_UNUSED) {
    int fd = accept4(listener, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd >= 0) {
        if (pc_own_peer(fd))
            g_unix_fd_add(fd, G_IO_IN | G_IO_HUP | G_IO_ERR, local_request, NULL);
        else close(fd);
    }
    return G_SOURCE_CONTINUE;
}

typedef struct {
    PcRequest request;
    int fd;
    size_t used;
    guint watch, timeout;
} Pending;

static void discard(Pending *p) {
    g_clear_handle_id(&p->timeout, g_source_remove);
    g_clear_handle_id(&p->watch, g_source_remove);
    if (p->fd >= 0) close(p->fd);
    OPENSSL_cleanse(&p->request, sizeof p->request);
    g_free(p);
    g_atomic_int_add(&pending, -1);
}

static gboolean request_timeout(gpointer user) {
    Pending *p = user;
    p->timeout = 0;
    discard(p);
    return G_SOURCE_REMOVE;
}

static gboolean read_request(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer user) {
    Pending *p = user;
    ssize_t n = recv(fd, (char *)&p->request + p->used, sizeof p->request - p->used, MSG_DONTWAIT);
    if (n > 0) {
        p->used += n;
        if (p->used < sizeof p->request) return G_SOURCE_CONTINUE;
        gboolean taken = p->request.action == 'P' ? pair_request(fd, &p->request) :
                                                   start_session(fd, &p->request);
        if (taken) p->fd = -1;
    }
    p->watch = 0;
    discard(p);
    return G_SOURCE_REMOVE;
}

static gboolean incoming(gpointer user) {
    Pending *p = user;
    p->timeout = g_timeout_add_seconds(8, request_timeout, p);
    p->watch = g_unix_fd_add(p->fd, G_IO_IN | G_IO_HUP | G_IO_ERR, read_request, p);
    return G_SOURCE_REMOVE;
}

static gboolean stop_service(gpointer unused G_GNUC_UNUSED) {
    g_atomic_int_set(&quitting, 1);
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static gboolean online(gpointer value) {
    hint = GPOINTER_TO_INT(value);
    if (offer && !offer->deadline) {
        if (hint < 0) finish_offer("offline");
        else if (!issue_ticket()) finish_offer("cancelled");
    }
    return G_SOURCE_REMOVE;
}

static gpointer accept_loop(gpointer unused G_GNUC_UNUSED) {
    while (!g_atomic_int_get(&quitting)) {
        int location = afarnet_online(network);
        if (g_atomic_int_get(&quitting)) return NULL;
        g_idle_add(online, GINT_TO_POINTER(location));
        if (location >= 0) break;
    }
    while (!g_atomic_int_get(&quitting)) {
        int fd = afarnet_accept(network, 0);
        if (fd < 0) break;
        if (g_atomic_int_get(&pending) >= 16) { close(fd); continue; }
        Pending *p = g_new0(Pending, 1);
        p->fd = fd;
        g_atomic_int_inc(&pending);
        g_main_context_invoke(NULL, incoming, p);
    }
    if (!g_atomic_int_get(&quitting)) g_main_context_invoke(NULL, stop_service, NULL);
    return NULL;
}

// A phone-only desktop stays on its existing transport until a computer
// is invited. Network setup never blocks phone startup or local controls.
static gboolean ensure_network(void) {
    if (network) return TRUE;
    guint8 key[PC_KEY];
    if (!identity(role, key)) return FALSE;
    network = afarnet_computers(key, public_id);
    OPENSSL_cleanse(key, sizeof key);
    if (!network) return FALSE;
    worker = g_thread_new("pc-accept", accept_loop, NULL);
    return TRUE;
}

static void check_guests(void) {
    if (network) return;
    g_autofree char *dir = pc_directory(PC_GUEST);
    g_autoptr(GDir) files = g_dir_open(dir, 0, NULL);
    const char *entry;
    while (files && (entry = g_dir_read_name(files))) {
        if (strlen(entry) != PC_ID + 4 || !g_str_has_suffix(entry, ".ini")) continue;
        g_autofree char *id = g_strndup(entry, PC_ID);
        g_autoptr(GKeyFile) device = pc_load(PC_GUEST, id);
        if (device && (g_key_file_get_integer(device, "device", "access", NULL) & role)) {
            ensure_network();
            return;
        }
    }
}

static void phone_done(GObject *obj, GAsyncResult *result, gpointer unused G_GNUC_UNUSED) {
    g_subprocess_wait_finish(G_SUBPROCESS(obj), result, NULL);
    int code = g_subprocess_get_if_exited(phone) ? g_subprocess_get_exit_status(phone) : HOST_FAILED;
    g_clear_object(&phone);
#ifdef HAVE_SYSTEMD
    sd_notifyf(0, "STATUS=AfarDesk phone-error %d", code);
#endif
    if (code == HOST_NETWORK || code == HOST_BUSY) g_timeout_add_seconds(10, start_phone, NULL);
}

static gboolean start_phone(gpointer unused G_GNUC_UNUSED) {
    if (role != PC_VIEW || phone || g_atomic_int_get(&quitting)) return G_SOURCE_REMOVE;
    g_autoptr(GKeyFile) file = pairing_load();
    g_autofree char *saved = g_key_file_get_string(file, "pair", "relay", NULL);
    if (!pairing_auto(file, g_getenv("AFARDESK_RELAY") ?: saved)) return G_SOURCE_REMOVE;
    g_autofree char *binary = pc_sibling("afardesk-host");
    if (binary) phone = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL, binary, "--service", NULL);
    if (phone) g_subprocess_wait_async(phone, NULL, phone_done, NULL);
    return G_SOURCE_REMOVE;
}

static gboolean disconnect_phone(gpointer unused G_GNUC_UNUSED) {
    if (phone) g_subprocess_send_signal(phone, SIGUSR1);
    return G_SOURCE_CONTINUE;
}

int pc_serve(unsigned capability) {
    role = capability;
    g_autofree char *lock = pc_config_path(role == PC_VIEW ? "desktop.lock" : "terminal.lock");
    int guard = open(lock, O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_RDWR, 0600);
    if (guard < 0 || flock(guard, LOCK_EX | LOCK_NB)) return HOST_BUSY;
    int listener = pc_local_socket(role, TRUE);
    if (listener < 0) return HOST_CONFIG;
    loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, stop_service, NULL);
    g_unix_signal_add(SIGINT, stop_service, NULL);
    g_unix_fd_add(listener, G_IO_IN, accept_local, NULL);
    if (role == PC_VIEW) {
        g_unix_signal_add(SIGUSR1, disconnect_phone, NULL);
        start_phone(NULL);
    }
    g_autofree char *dir = pc_directory(PC_GUEST);
    g_autoptr(GFile) guests = g_file_new_for_path(dir);
    g_autoptr(GFileMonitor) monitor = g_file_monitor_directory(guests, G_FILE_MONITOR_NONE, NULL, NULL);
    if (monitor) g_signal_connect(monitor, "changed", G_CALLBACK(check_guests), NULL);
    check_guests();
    status();
    g_main_loop_run(loop);
    finish_offer(NULL);
    end_session(&session);
    if (phone) g_subprocess_send_signal(phone, SIGTERM);
    if (network) {
        afarnet_stop(network);
        g_thread_join(worker);
        afarnet_close(network);
    }
    if (phone) g_subprocess_wait(phone, NULL, NULL);
    close(listener);
    close(guard);
    g_main_loop_unref(loop);
    return 0;
}
