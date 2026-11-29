#include "pin_window.h"

#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "capture_backend.h"

struct ScPinWindow {
    GtkWidget *window;
    GtkWidget *drawing_area;
    GtkWidget *hud_label;
    GdkPixbuf *pixbuf;
    ScDisplaySession session;
    double zoom;
    double opacity;
    bool destroying;
    ScPinClosedFn on_closed;
    void *user_data;
};

static void pin_update_hud_and_size(ScPinWindow *pin) {
    if (!pin || !pin->window || !pin->pixbuf) return;
    int iw = gdk_pixbuf_get_width(pin->pixbuf);
    int ih = gdk_pixbuf_get_height(pin->pixbuf);
    int w = (int)fmax(64.0, round((double)iw * pin->zoom));
    int h = (int)fmax(48.0, round((double)ih * pin->zoom));

    gtk_widget_set_size_request(pin->drawing_area, w, h);
    gtk_window_resize(GTK_WINDOW(pin->window), w, h);
    gtk_widget_set_opacity(pin->window, pin->opacity);

    if (pin->hud_label) {
        char buf[64];
        snprintf(
            buf,
            sizeof(buf),
            "%d%% · %d%% opacity",
            (int)llround(pin->zoom * 100.0),
            (int)llround(pin->opacity * 100.0)
        );
        gtk_label_set_text(GTK_LABEL(pin->hud_label), buf);
    }
    gtk_widget_queue_draw(pin->drawing_area);
}

static gboolean on_pin_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    ScPinWindow *pin = (ScPinWindow *)user_data;
    if (!pin || !pin->pixbuf) return FALSE;

    int aw = gtk_widget_get_allocated_width(widget);
    int ah = gtk_widget_get_allocated_height(widget);
    int iw = gdk_pixbuf_get_width(pin->pixbuf);
    int ih = gdk_pixbuf_get_height(pin->pixbuf);

    cairo_set_source_rgb(cr, 0.06, 0.09, 0.16);
    cairo_rectangle(cr, 0.0, 0.0, (double)aw, (double)ah);
    cairo_fill(cr);

    if (iw > 0 && ih > 0) {
        cairo_save(cr);
        cairo_scale(cr, (double)aw / (double)iw, (double)ah / (double)ih);
        gdk_cairo_set_source_pixbuf(cr, pin->pixbuf, 0.0, 0.0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
        cairo_paint(cr);
        cairo_restore(cr);
    }

    cairo_set_source_rgba(cr, 0.22, 0.74, 0.97, 0.85);
    cairo_set_line_width(cr, 2.0);
    cairo_rectangle(cr, 1.0, 1.0, (double)aw - 2.0, (double)ah - 2.0);
    cairo_stroke(cr);
    return TRUE;
}

static gboolean on_pin_button_press(GtkWidget *widget, GdkEventButton *event, gpointer user_data) {
    (void)widget;
    ScPinWindow *pin = (ScPinWindow *)user_data;
    if (!pin || !pin->window) return FALSE;
    if (event->button == 1 && event->type == GDK_BUTTON_PRESS) {
        gtk_window_begin_move_drag(
            GTK_WINDOW(pin->window),
            (gint)event->button,
            (gint)event->x_root,
            (gint)event->y_root,
            event->time
        );
        return TRUE;
    }
    return FALSE;
}

static gboolean on_pin_scroll(GtkWidget *widget, GdkEventScroll *event, gpointer user_data) {
    (void)widget;
    ScPinWindow *pin = (ScPinWindow *)user_data;
    if (!pin) return FALSE;

    double dy = 0.0;
    if (event->direction == GDK_SCROLL_UP) dy = -1.0;
    else if (event->direction == GDK_SCROLL_DOWN) dy = 1.0;
    else if (event->direction == GDK_SCROLL_SMOOTH) {
        gdk_event_get_scroll_deltas((const GdkEvent *)event, NULL, &dy);
    }
    if (fabs(dy) < 0.01) return FALSE;

    if (event->state & GDK_MOD1_MASK) {
        double next_op = pin->opacity + (dy < 0.0 ? 0.08 : -0.08);
        if (next_op < 0.20) next_op = 0.20;
        if (next_op > 1.00) next_op = 1.00;
        pin->opacity = round(next_op * 100.0) / 100.0;
    } else {
        double next_z = pin->zoom + (dy < 0.0 ? 0.10 : -0.10);
        if (next_z < 0.25) next_z = 0.25;
        if (next_z > 4.00) next_z = 4.00;
        pin->zoom = round(next_z * 100.0) / 100.0;
    }
    pin_update_hud_and_size(pin);
    return TRUE;
}

static gboolean on_pin_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    (void)widget;
    ScPinWindow *pin = (ScPinWindow *)user_data;
    if (!pin) return FALSE;

    if (event->keyval == GDK_KEY_Escape) {
        sc_pin_window_destroy(pin);
        return TRUE;
    }

    guint kv = gdk_keyval_to_lower(event->keyval);
    GdkModifierType mods = event->state & gtk_accelerator_get_default_mod_mask();
    if (mods == GDK_CONTROL_MASK && kv == GDK_KEY_c) {
        sc_copy_pixbuf_to_clipboard(pin->pixbuf, &pin->session);
        if (pin->hud_label) {
            gtk_label_set_text(GTK_LABEL(pin->hud_label), "Copied!");
        }
        return TRUE;
    }
    return FALSE;
}

static void on_pin_close_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    sc_pin_window_destroy((ScPinWindow *)user_data);
}

static void on_pin_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    ScPinWindow *pin = (ScPinWindow *)user_data;
    if (!pin) return;
    ScPinClosedFn cb = pin->on_closed;
    void *ud = pin->user_data;
    pin->window = NULL;
    if (!pin->destroying && cb) {
        cb(pin, ud);
    }
    if (pin->pixbuf) {
        g_object_unref(pin->pixbuf);
        pin->pixbuf = NULL;
    }
    free(pin);
}

ScPinWindow *sc_pin_window_new(
    GdkPixbuf *pixbuf,
    const ScDisplaySession *session,
    ScPinClosedFn on_closed,
    void *user_data
) {
    if (!pixbuf) return NULL;

    ScPinWindow *pin = (ScPinWindow *)calloc(1, sizeof(ScPinWindow));
    if (!pin) return NULL;

    pin->pixbuf = g_object_ref(pixbuf);
    if (session) {
        pin->session = *session;
    }
    pin->zoom = 1.0;
    pin->opacity = 1.0;
    pin->on_closed = on_closed;
    pin->user_data = user_data;

    int iw = gdk_pixbuf_get_width(pixbuf);
    int ih = gdk_pixbuf_get_height(pixbuf);
    if (iw > 720 || ih > 520) {
        double zx = 720.0 / (double)iw;
        double zy = 520.0 / (double)ih;
        pin->zoom = fmax(0.25, fmin(1.0, round(fmin(zx, zy) * 20.0) / 20.0));
    }

    pin->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(pin->window), "SnipClip — Pinned Reference");
    gtk_window_set_decorated(GTK_WINDOW(pin->window), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(pin->window), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(pin->window), FALSE);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(pin->window), overlay);

    pin->drawing_area = gtk_drawing_area_new();
    gtk_widget_add_events(
        pin->drawing_area,
        GDK_BUTTON_PRESS_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK
    );
    gtk_container_add(GTK_CONTAINER(overlay), pin->drawing_area);

    GtkWidget *hud_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_halign(hud_bar, GTK_ALIGN_END);
    gtk_widget_set_valign(hud_bar, GTK_ALIGN_START);
    gtk_widget_set_margin_top(hud_bar, 6);
    gtk_widget_set_margin_end(hud_bar, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(hud_bar), "sc-overlay-bar");

    pin->hud_label = gtk_label_new("100% · 100% opacity");
    gtk_box_pack_start(GTK_BOX(hud_bar), pin->hud_label, FALSE, FALSE, 4);

    GtkWidget *close_btn = gtk_button_new_with_label("✕");
    gtk_style_context_add_class(gtk_widget_get_style_context(close_btn), "sc-overlay-btn");
    gtk_widget_set_tooltip_text(close_btn, "Close pinned reference (Esc)");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_pin_close_clicked), pin);
    gtk_box_pack_start(GTK_BOX(hud_bar), close_btn, FALSE, FALSE, 0);

    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), hud_bar);

    g_signal_connect(pin->drawing_area, "draw", G_CALLBACK(on_pin_draw), pin);
    g_signal_connect(pin->drawing_area, "button-press-event", G_CALLBACK(on_pin_button_press), pin);
    g_signal_connect(pin->drawing_area, "scroll-event", G_CALLBACK(on_pin_scroll), pin);
    g_signal_connect(pin->window, "key-press-event", G_CALLBACK(on_pin_key_press), pin);
    g_signal_connect(pin->window, "destroy", G_CALLBACK(on_pin_destroy), pin);

    pin_update_hud_and_size(pin);
    gtk_widget_show_all(pin->window);
    gtk_window_present(GTK_WINDOW(pin->window));
    return pin;
}

void sc_pin_window_destroy(ScPinWindow *pin) {
    if (!pin || pin->destroying) return;
    pin->destroying = true;
    ScPinClosedFn cb = pin->on_closed;
    void *ud = pin->user_data;
    if (cb) {
        cb(pin, ud);
    }
    if (pin->window) {
        gtk_widget_destroy(pin->window);
    } else {
        if (pin->pixbuf) g_object_unref(pin->pixbuf);
        free(pin);
    }
}
