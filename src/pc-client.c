// SPDX-License-Identifier: GPL-2.0-or-later
#include "afarnet.h"
#include "pc-protocol.h"
#include <gio/gunixinputstream.h>
#include <gio/gunixoutputstream.h>
#include <signal.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

// Each short-lived helper owns a single connection. A cancelled dialog
// or a closing SSH client can interrupt even the initial blocking read.
static volatile sig_atomic_t active_fd = -1;

static void interrupt(int signum G_GNUC_UNUSED) {
    int fd = active_fd;
    if (fd >= 0) shutdown(fd, SHUT_RDWR);
}

static void hangup(AfarDial *peer) {
    active_fd = -1;
    afarnet_hangup(peer);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC(AfarDial, hangup)

static gboolean read_exact(int fd, void *data, size_t len) {
    return recv(fd, data, len, MSG_WAITALL) == (ssize_t)len;
}

static AfarDial *dial(const PcTicket *ticket, PcRequest *request, int *fd) {
    g_autoptr(AfarDial) peer = afarnet_dial_pc(ticket->endpoint, ticket->hint, fd);
    if (!peer) return NULL;
    active_fd = *fd;
    signal(SIGTERM, interrupt);
    signal(SIGHUP, interrupt);
    struct timeval timeout = {.tv_sec = 32};
    guint8 ready;
    memcpy(request->secret, ticket->secret, PC_KEY);
    if (setsockopt(*fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) ||
        !read_exact(*fd, &ready, 1) || ready != 1 ||
        send(*fd, request, sizeof *request, MSG_NOSIGNAL) != sizeof *request) return NULL;
    return g_steal_pointer(&peer);
}

static char *hex_id(const guint8 bytes[PC_KEY]) {
    char *id = g_malloc(PC_ID + 1);
    for (int i = 0; i < PC_KEY; i++) g_snprintf(id + 2 * i, 3, "%02x", bytes[i]);
    return id;
}

static gboolean save_remote(const PcTicket *ticket, const PcGrant *reply) {
    if (reply->access != ticket->access || reply->name[PC_NAME-1] || !pc_name_valid(reply->name)) return FALSE;
    const guint8 *origin = ticket->access & PC_VIEW ? reply->desktop : reply->terminal;
    if (memcmp(origin, ticket->endpoint, PC_KEY)) return FALSE;
    // The desktop identity names the saved computer even for terminal-only grants.
    g_autofree char *id = hex_id(reply->desktop);
    g_autoptr(GKeyFile) remote = g_key_file_new();
    if (reply->access & PC_TERMINAL) {
        if (reply->user[PC_NAME-1] || !pc_name_valid(reply->user) || reply->user[0] == '-' ||
            !pc_write_key(PC_REMOTE, id, reply->ssh)) return FALSE;
        g_key_file_set_string(remote, "device", "user", reply->user);
        g_autofree char *shell = hex_id(reply->terminal);
        g_key_file_set_string(remote, "device", "terminal", shell);
    }
    g_autofree char *token = g_base64_encode(reply->token, PC_KEY);
    g_key_file_set_string(remote, "device", "token", token);
    g_key_file_set_string(remote, "device", "name", reply->name);
    g_key_file_set_integer(remote, "device", "access", reply->access);
    g_key_file_set_integer(remote, "device", "hint", ticket->hint);
    return pc_save(PC_REMOTE, id, remote);
}

static int pair(void) {
    char line[PC_CODE_LENGTH + 2];
    PcTicket ticket;
    if (!fgets(line, sizeof line, stdin) || !pc_parse_code(g_strchomp(line), &ticket)) return 2;
    PcRequest request = {.action = 'P'};
    g_strlcpy(request.name, pc_name_valid(g_get_host_name()) ? g_get_host_name() : "Linux", PC_NAME);
    if ((ticket.access & PC_TERMINAL) && !pc_ssh_key(FALSE, request.ssh)) return 3;
    int fd;
    g_autoptr(AfarDial) peer = dial(&ticket, &request, &fd);
    if (!peer) return 4;
    char check[7] = {0};
    if (!read_exact(fd, check, 6) || strspn(check, "0123456789") != 6) return 5;
    g_print("check %s\n", check);
    fflush(stdout);
    struct timeval wait = {.tv_sec = PC_TTL};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    PcGrant grant;
    if (!read_exact(fd, &grant, sizeof grant)) return 5;
    if (!save_remote(&ticket, &grant)) return 6;
    if (!pc_send(fd, "Y")) return 5;
    // Keep the transport alive until the host receives the save acknowledgement.
    char end;
    if (recv(fd, &end, 1, 0) != 0) return 5;
    g_print("ok %s\n", grant.name);
    return 0;
}

static void copied(GObject *obj G_GNUC_UNUSED, GAsyncResult *result, gpointer data) {
    g_io_stream_splice_finish(result, NULL);
    g_main_loop_quit(data);
}

static int connect_pc(const char *id, char action) {
    g_autoptr(GKeyFile) remote = pc_load(PC_REMOTE, id);
    if (!remote) return 2;
    unsigned access = g_key_file_get_integer(remote, "device", "access", NULL);
    if (!(access & (action == 'T' ? PC_TERMINAL : PC_VIEW))) return 2;
    g_autofree char *shell = g_key_file_get_string(remote, "device", "terminal", NULL);
    const char *endpoint = action == 'T' ? shell : id;
    if (!pc_id_valid(endpoint)) return 2;
    PcTicket target = {.hint = g_key_file_get_integer(remote, "device", "hint", NULL)};
    for (int i = 0; i < PC_KEY; i++)
        target.endpoint[i] = g_ascii_xdigit_value(endpoint[i * 2]) * 16 + g_ascii_xdigit_value(endpoint[i * 2 + 1]);
    g_autofree char *secret = g_key_file_get_string(remote, "device", "token", NULL);
    if (!secret) return 2;
    gsize len;
    g_autofree guchar *raw = g_base64_decode(secret, &len);
    if (len != sizeof target.secret) return 2;
    memcpy(target.secret, raw, len);
    PcRequest request = {.action = action};
    int fd;
    g_autoptr(AfarDial) peer = dial(&target, &request, &fd);
    if (!peer) {
        fprintf(stderr, "AfarDesk: 无法建立 P2P 直连，请确认对方在线并已开启「%s」。\n",
                action == 'T' ? "远程终端" : "远程桌面");
        return 4;
    }
    char answer;
    if (!read_exact(fd, &answer, 1) || answer != 'Y') {
        fprintf(stderr, "AfarDesk: %s\n", action == 'T' ?
                "终端连接被拒绝。请检查终端授权、OpenSSH 或是否已有终端连接。" :
                "桌面连接被拒绝。请检查桌面授权、登录状态或是否已有桌面连接。");
        return 5;
    }
    struct timeval none = {0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &none, sizeof none);
    int copy = dup(fd);
    if (copy < 0) return 1;
    g_autoptr(GSocket) socket = g_socket_new_from_fd(copy, NULL);
    if (!socket) { close(copy); return 1; }
    g_autoptr(GSocketConnection) net = g_socket_connection_factory_create_connection(socket);
    g_autoptr(GInputStream) in = g_unix_input_stream_new(STDIN_FILENO, FALSE);
    g_autoptr(GOutputStream) out = g_unix_output_stream_new(STDOUT_FILENO, FALSE);
    g_autoptr(GIOStream) local = g_simple_io_stream_new(in, out);
    g_autoptr(GMainLoop) loop = g_main_loop_new(NULL, FALSE);
    g_io_stream_splice_async(G_IO_STREAM(net), local, G_IO_STREAM_SPLICE_NONE,
                             G_PRIORITY_DEFAULT, NULL, copied, loop);
    g_main_loop_run(loop);
    return 0;
}

int pc_command(int argc, char **argv) {
    if (!pc_prepare() || getuid() == 0) {
        fprintf(stderr, "AfarDesk: 请以普通用户运行，并检查 computers 目录的访问权限。\n");
        return 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--desktop-service")) return pc_serve(PC_VIEW);
    if (argc == 2 && !strcmp(argv[1], "--terminal-service")) return pc_serve(PC_TERMINAL);
    if (argc == 2 && !strcmp(argv[1], "--pc-pair")) return pair();
    if (argc != 3 || !pc_id_valid(argv[2])) return 2;
    if (!strcmp(argv[1], "--pc-view")) return connect_pc(argv[2], 'D');
    if (!strcmp(argv[1], "--pc-ssh")) return connect_pc(argv[2], 'T');
    if (!strcmp(argv[1], "--pc-terminal")) return pc_ssh(argv[2]);
    return 2;
}
