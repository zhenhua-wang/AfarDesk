// SPDX-License-Identifier: GPL-2.0-or-later
#include "keyboard.h"
#include "mobile.h"
#include <gtk/gtk.h>

// Offer only the supplied text. Do not request clipboard contents or ask a
// clipboard manager to persist them after the sharing session.
static GtkClipboard *clipboard;
static GObject *owner;

gboolean x11_paste_init(void) {
    if (!gtk_init_check(NULL, NULL)) return FALSE;
    clipboard = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    return clipboard != NULL;
}

static void provide(GtkClipboard *cb G_GNUC_UNUSED, GtkSelectionData *data,
                    guint info G_GNUC_UNUSED, gpointer object) {
    if (gtk_selection_data_set_text(data, g_object_get_data(object, "text"), -1))
        mobile_paste_consumed();
}

void x11_paste(Keyboard *keyboard, const char *text) {
    if (!owner) owner = g_object_new(G_TYPE_OBJECT, NULL);
    GtkTargetList *list = gtk_target_list_new(NULL, 0);
    gtk_target_list_add_text_targets(list, 0);
    int count;
    GtkTargetEntry *targets = gtk_target_table_new_from_list(list, &count);
    g_object_set_data_full(owner, "text", g_strdup(text), g_free);
    if (gtk_clipboard_set_with_owner(clipboard, targets, count, provide, NULL, owner)) {
        gdk_display_sync(gtk_clipboard_get_display(clipboard));
        keyboard_paste(keyboard);
    }
    gtk_target_table_free(targets, count);
    gtk_target_list_unref(list);
}

void x11_paste_clear(void) {
    if (owner && gtk_clipboard_get_owner(clipboard) == owner) gtk_clipboard_clear(clipboard);
    g_clear_object(&owner);
}
