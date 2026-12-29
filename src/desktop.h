// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gtk/gtk.h>
#include "service.h"
#include "i18n.h"

typedef enum { ACCESS_SAVED, ACCESS_PROPOSED, ACCESS_TEMPORARY } AccessPhase;

typedef struct {
    MessageId notice;
    GtkWidget *window, *home, *status, *refresh, *ssh_menu;
    GtkWidget *language_menu, *languages[LANG_COUNT];
    GtkWidget *devices, *device_scroll, *count, *add, *add_pc, *invite_pc, *add_phone, *phone_action;
    GtkWidget *outgoing, *incoming, *remotes, *guests, *phone_divider;
    GtkWidget *options, *settings_btn, *phone_card, *phone_line, *phone_menu;
    GtkWidget *phone, *phone_detail, *phone_summary, *forget, *share, *qr_image, *invitation;
    GtkWidget *phone_view, *phone_control;
    GtkWidget *badge, *service_note, *service_btn, *login;
    GtkWidget *terminal_btn, *terminal_badge, *linger_btn, *startup;
    GtkWidget *allow, *renew, *remember, *transport, *relay;
    GtkWidget *paste_row, *paste, *direct_row, *direct, *path;
    GtkWidget *address, *password, *connect_btn;
} Desktop;

Desktop desktop_new(const Desktop *previous);
gboolean desktop_confirm(const Desktop *ui, const char *title, const char *detail, const char *accept);
void desktop_message(Desktop *ui, MessageId notice);
const char *desktop_access_summary(unsigned mask);
GtkWidget *desktop_details(GtkWidget *line, const char *name, const char *direction);
GtkWidget *desktop_menu_action(GtkWidget *box, const char *text, const char *css);
void desktop_permissions(GtkWidget *box, unsigned mask, AccessPhase phase);
void desktop_phone_access(Desktop *ui, unsigned mask, AccessPhase phase);
void desktop_service_status(GtkWidget *badge, const char *text, gboolean active);
void desktop_path(Desktop *ui, SessionPath path, gboolean waiting);
