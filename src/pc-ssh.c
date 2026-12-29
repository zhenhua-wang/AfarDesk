// SPDX-License-Identifier: GPL-2.0-or-later
#include "pc-protocol.h"
#include <fcntl.h>
#include <stdio.h>
#include <sys/file.h>
#include <unistd.h>

#define CLIENT_KEY "terminal"
#define SERVER_KEY "terminal_host"

static char *server_program(void) {
    char *path = g_find_program_in_path("sshd");
    if (!path && g_file_test("/usr/sbin/sshd", G_FILE_TEST_IS_EXECUTABLE))
        path = g_strdup("/usr/sbin/sshd");
    return path;
}

gboolean pc_ssh_key(gboolean server, char public_key[PC_SSH]) {
    g_autofree char *program = server ? server_program() : g_find_program_in_path("ssh");
    if (!program || getuid() == 0) return FALSE;
    g_autofree char *key = pc_config_path(server ? SERVER_KEY : CLIENT_KEY);
    g_autofree char *pub = g_strconcat(key, ".pub", NULL);
    g_autofree char *lock = pc_config_path("keys.lock");
    int fd = open(lock, O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_RDWR, 0600);
    if (fd < 0) return FALSE;
    gboolean ok = flock(fd, LOCK_EX | LOCK_NB) == 0;
    if (ok && !g_file_test(key, G_FILE_TEST_EXISTS)) {
        g_autoptr(GSubprocess) cmd = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL,
            "ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "AfarDesk", "-f", key, NULL);
        ok = cmd && g_subprocess_wait_check(cmd, NULL, NULL);
    }
    close(fd);
    g_autofree char *raw = NULL;
    if (!ok || !g_file_get_contents(pub, &raw, NULL, NULL)) return FALSE;
    g_auto(GStrv) parts = g_strsplit_set(raw, " \t\n", 3);
    if (g_strcmp0(parts[0], "ssh-ed25519") || !parts[1] || !pc_ssh_key_valid(parts[1])) return FALSE;
    g_strlcpy(public_key, parts[1], PC_SSH);
    return TRUE;
}

// sshd -i takes an already connected stream. It has no listening socket, no
// system configuration, no password login, and accepts only this guest's key.
GSubprocess *pc_start_shell(int fd, const char *id) {
    g_autofree char *sshd = server_program();
    g_autofree char *key = pc_config_path(SERVER_KEY);
    g_autofree char *auth = pc_device_path(PC_GUEST, id, ".pub");
    if (!sshd || !auth || strpbrk(auth, "\"\\%\r\n") || !pc_name_valid(g_get_user_name()) ||
        getuid() == 0 || !g_file_test(auth, G_FILE_TEST_IS_REGULAR)) return NULL;
    g_autofree char *allow = g_strconcat("AllowUsers=", g_get_user_name(), NULL);
    g_autofree char *authorized = g_strdup_printf("AuthorizedKeysFile=\"%s\"", auth);
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_NONE);
    int in = fcntl(fd, F_DUPFD_CLOEXEC, 3);
    if (in < 0) return NULL;
    g_subprocess_launcher_take_stdin_fd(launcher, in);
    int out = fcntl(fd, F_DUPFD_CLOEXEC, 3);
    if (out < 0) return NULL;
    g_subprocess_launcher_take_stdout_fd(launcher, out);
    if (!pc_send(fd, "Y")) return NULL;
    return g_subprocess_launcher_spawn(launcher, NULL, sshd, "-i", "-e", "-f", "/dev/null",
        "-h", key, "-o", allow, "-o", authorized, "-o", "AuthenticationMethods=publickey",
        "-o", "PubkeyAuthentication=yes", "-o", "PasswordAuthentication=no",
        "-o", "KbdInteractiveAuthentication=no", "-o", "PermitRootLogin=no",
        "-o", "PermitUserRC=no", "-o", "DisableForwarding=yes", "-o", "MaxSessions=1",
        "-o", "LoginGraceTime=20", "-o", "PrintMotd=no", NULL);
}

static int run_ssh(const char *id) {
    g_autoptr(GKeyFile) remote = pc_load(PC_REMOTE, id);
    if (!remote || !(g_key_file_get_integer(remote, "device", "access", NULL) & PC_TERMINAL)) return -1;
    g_autofree char *user = g_key_file_get_string(remote, "device", "user", NULL);
    g_autofree char *key = pc_config_path(CLIENT_KEY);
    g_autofree char *known = pc_device_path(PC_REMOTE, id, ".known");
    g_autofree char *self = g_file_read_link("/proc/self/exe", NULL);
    if (!self || !pc_name_valid(user) || user[0] == '-' || strpbrk(known, "\"\\%$\r\n") ||
        !g_file_test(key, G_FILE_TEST_IS_REGULAR) || !g_file_test(known, G_FILE_TEST_IS_REGULAR)) return -1;
    if (isatty(STDIN_FILENO)) {
        g_autofree char *name = g_key_file_get_string(remote, "device", "name", NULL);
        fprintf(stderr, "AfarDesk  ·  %s  ·  正在建立 P2P 直连…\n", name);
    }
    g_autofree char *hosts = g_strdup_printf("UserKnownHostsFile=\"%s\"", known);
    // Only the validated hex ID is substituted by OpenSSH. No terminal command
    // or pathname supplied by a remote host is evaluated by a shell.
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDIN_INHERIT);
    g_subprocess_launcher_setenv(launcher, "AFARDESK_PROXY", self, TRUE);
    g_autoptr(GSubprocess) ssh = g_subprocess_launcher_spawn(launcher, NULL,
        "ssh", "-F", "/dev/null", "-tt", "-o", "BatchMode=yes", "-o", "LogLevel=ERROR",
        "-o", "IdentitiesOnly=yes", "-o", "IdentityAgent=none", "-i", key,
        "-o", "StrictHostKeyChecking=yes", "-o", "GlobalKnownHostsFile=/dev/null",
        "-o", hosts, "-o", "UpdateHostKeys=no", "-o", "ClearAllForwardings=yes",
        "-o", "ConnectTimeout=40", "-o", "ProxyCommand=\"$AFARDESK_PROXY\" --pc-ssh %h",
        "-l", user, "--", id, NULL);
    if (!ssh || !g_subprocess_wait(ssh, NULL, NULL)) return -1;
    return g_subprocess_get_if_exited(ssh) ? g_subprocess_get_exit_status(ssh) : 1;
}

int pc_ssh(const char *id) {
    int status = run_ssh(id);
    if (status < 0) fprintf(stderr, "AfarDesk: 请检查已保存的终端授权、密钥和 OpenSSH 客户端。\n");
    if ((status < 0 || status == 255) && isatty(STDIN_FILENO)) {
        fprintf(stderr, "\n终端连接失败或已断开。按回车键关闭。");
        (void)getchar();
    }
    return status < 0 ? 1 : status;
}
