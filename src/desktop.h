// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gtk/gtk.h>
#include "service.h"

typedef enum { ACCESS_SAVED, ACCESS_PROPOSED, ACCESS_TEMPORARY } AccessPhase;

typedef struct {
    GtkWidget *window, *home, *status, *refresh, *ssh_menu;
    GtkWidget *devices, *device_scroll, *count, *add, *add_pc, *invite_pc, *add_phone, *phone_action;
    GtkWidget *sidebar, *options, *settings_btn, *phone_card;
    GtkWidget *phone, *phone_detail, *forget, *share, *qr_image, *invitation, *guide;
    GtkWidget *phone_view, *phone_control;
    GtkWidget *badge, *service_note, *service_btn, *login;
    GtkWidget *terminal_btn, *terminal_badge, *linger_btn;
    GtkWidget *allow, *renew, *remember, *transport, *relay;
    GtkWidget *paste_row, *paste, *direct_row, *direct, *path;
    GtkWidget *address, *password, *connect_btn;
} Desktop;

Desktop desktop_new(void);
void desktop_access_row(GtkWidget *box, unsigned mask, AccessPhase phase);
void desktop_phone_access(Desktop *ui, unsigned mask, AccessPhase phase);
void desktop_badge(Desktop *ui, const char *text, gboolean active);
void desktop_path(Desktop *ui, SessionPath path, gboolean waiting);
