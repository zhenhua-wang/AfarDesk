// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gio/gio.h>

#define TERMINAL_UNIT "afardesk-terminal.service"
#define PC_TTL 120
#define PC_INVITE "afarpc1-"
#define PC_CODE_LENGTH 96
#define PC_NAME 64
#define PC_ID 64
#define PC_KEY 32

enum { PC_VIEW = 1, PC_CONTROL = 2, PC_TERMINAL = 4 };
typedef enum { PC_REMOTE, PC_GUEST } PcList;

gboolean pc_access_valid(unsigned mask);
gboolean pc_id_valid(const char *id);
gboolean pc_name_valid(const char *name);
gboolean pc_prepare(void);
char *pc_directory(PcList list);
char *pc_config_path(const char *filename);
char *pc_device_path(PcList list, const char *id, const char *suffix);
GKeyFile *pc_load(PcList list, const char *id);
gboolean pc_save(PcList list, const char *id, GKeyFile *device);
gboolean pc_remove(PcList list, const char *id);
char *pc_sibling(const char *binary);
int pc_local_socket(unsigned role, gboolean listen_mode);
gboolean pc_own_peer(int fd);
gboolean pc_send(int fd, const char *message);
int pc_command(int argc, char **argv);
