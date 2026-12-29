// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gtk/gtk.h>

static inline GtkWidget *style(GtkWidget *widget, const char *name) {
    gtk_style_context_add_class(gtk_widget_get_style_context(widget), name);
    return widget;
}

static inline GtkWidget *pack(GtkWidget *box, GtkWidget *widget, gboolean grow) {
    gtk_box_pack_start(GTK_BOX(box), widget, grow, grow, 0);
    return widget;
}

static inline GtkWidget *column(int gap) {
    return gtk_box_new(GTK_ORIENTATION_VERTICAL, gap);
}

static inline GtkWidget *row(int gap) {
    return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, gap);
}

static inline void inset(GtkWidget *widget, int horizontal, int vertical) {
    gtk_widget_set_margin_start(widget, horizontal);
    gtk_widget_set_margin_end(widget, horizontal);
    gtk_widget_set_margin_top(widget, vertical);
    gtk_widget_set_margin_bottom(widget, vertical);
}

static inline GtkWidget *label(const char *text, const char *name) {
    GtkWidget *widget = style(gtk_label_new(text), name);
    gtk_label_set_xalign(GTK_LABEL(widget), 0);
    return widget;
}

static inline GtkWidget *icon(const char *name, int size) {
    GtkWidget *image = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(image), size);
    gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
    return image;
}

static inline GtkWidget *button(const char *text, const char *name) {
    GtkWidget *b = style(gtk_button_new_with_label(text), name);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    return b;
}

static inline GtkWidget *symbol_button(const char *symbol, const char *title, const char *css) {
    GtkWidget *b = style(gtk_button_new(), css);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    GtkWidget *inner = row(7);
    gtk_container_add(GTK_CONTAINER(b), inner);
    pack(inner, icon(symbol, 16), FALSE);
    if (title) pack(inner, gtk_label_new(title), FALSE);
    else style(b, "icon");
    return b;
}

static inline GtkWidget *service_line(GtkWidget *box, const char *symbol, const char *title,
                                      const char *scope, GtkWidget **badge) {
    GtkWidget *line = pack(box, row(10), FALSE);
    gtk_widget_set_size_request(line, -1, 64);
    pack(line, style(icon(symbol, 17), "glyph"), FALSE);
    GtkWidget *labels = pack(line, column(2), TRUE);
    gtk_widget_set_valign(labels, GTK_ALIGN_CENTER);
    GtkWidget *heading = pack(labels, row(9), FALSE);
    pack(heading, label(title, "row-title"), FALSE);
    *badge = pack(heading, label("检测中", "badge"), FALSE);
    gtk_widget_set_valign(*badge, GTK_ALIGN_CENTER);
    pack(labels, label(scope, "desc"), FALSE);
    GtkWidget *action = style(button("开启服务", "aux"), "minor");
    gtk_box_pack_end(GTK_BOX(line), action, FALSE, FALSE, 0);
    return action;
}

static inline GtkWidget *setting(GtkWidget *box, const char *image, const char *title, const char *detail) {
    GtkWidget *line = pack(box, row(12), TRUE);
    gtk_widget_set_size_request(line, -1, detail ? 61 : 50);
    pack(line, style(icon(image, 18), "glyph"), FALSE);
    GtkWidget *labels = pack(line, column(2), TRUE);
    gtk_widget_set_valign(labels, GTK_ALIGN_CENTER);
    pack(labels, label(title, "row-title"), FALSE);
    if (detail) pack(labels, label(detail, "desc"), FALSE);
    return line;
}

static inline GtkWidget *setting_switch(GtkWidget *line, const char *name) {
    GtkWidget *toggle = pack(line, gtk_switch_new(), FALSE);
    gtk_widget_set_valign(toggle, GTK_ALIGN_CENTER);
    atk_object_set_name(gtk_widget_get_accessible(toggle), name);
    return toggle;
}

static inline void divider(GtkWidget *box) {
    pack(box, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE);
}
