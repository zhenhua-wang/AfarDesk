// SPDX-License-Identifier: GPL-2.0-or-later
#include "computers.h"
#include "pc-ui.h"
#include <string.h>

static gboolean launch(const char *program, const char *binary, const char *id) {
    if (!program || !*program) return FALSE;
    g_autofree char *exe = g_find_program_in_path(program);
    if (!exe) return FALSE;
    g_autofree char *name = g_path_get_basename(exe);
    const char *args[7] = {exe};
    int n = 1;
    if (!strcmp(name, "wezterm")) args[n++] = "start";
    if (!strcmp(name, "gnome-terminal") || !strcmp(name, "kgx") || !strcmp(name, "wezterm"))
        args[n++] = "--";
    else if (!strcmp(name, "xfce4-terminal") || !strcmp(name, "mate-terminal"))
        args[n++] = "-x";
    else if (strcmp(name, "kitty") && strcmp(name, "foot") && strcmp(name, "xdg-terminal-exec"))
        args[n++] = "-e";
    args[n++] = binary;
    args[n++] = "--pc-terminal";
    args[n++] = id;
    g_autoptr(GSubprocess) child = g_subprocess_newv(args, G_SUBPROCESS_FLAGS_NONE, NULL);
    return child != NULL;
}

gboolean pc_launch_terminal(const char *id) {
    static const char *terminals[] = {
        "xdg-terminal-exec", "x-terminal-emulator", "kitty", "gnome-terminal",
        "konsole", "kgx", "xfce4-terminal", "alacritty", "foot", "wezterm", "mate-terminal", "xterm", NULL
    };
    g_autoptr(GKeyFile) device = pc_load(PC_REMOTE, id);
    if (!device || !(g_key_file_get_integer(device, "device", "access", NULL) & PC_TERMINAL)) return FALSE;
    g_autofree char *path = pc_sibling("afardesk-host");
    g_autofree char *ssh = g_find_program_in_path("ssh");
    if (!path || !ssh || !g_file_test(path, G_FILE_TEST_IS_EXECUTABLE)) return FALSE;
    // No shell parsing. Only a local program path and the validated ID are
    // passed through the terminal emulator, never a key or invitation.
    if (launch(g_getenv("TERMINAL"), path, id)) return TRUE;
    for (int i = 0; terminals[i]; i++)
        if (launch(terminals[i], path, id)) return TRUE;
    return FALSE;
}
