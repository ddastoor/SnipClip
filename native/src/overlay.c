#include "overlay.h"

#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ScColorCopiedFn s_color_copied_cb = NULL;
static void *s_color_copied_ud = NULL;

void sc_overlay_set_color_copied_callback(ScColorCopiedFn cb, void *user_data) {
    s_color_copied_cb = cb;
    s_color_copied_ud = user_data;
}

typedef struct {
    GtkWidget *window;
    GtkWidget *drawing_area;
    GtkWidget *mode_btns[4];
    GdkPixbuf *desktop_pixbuf;
    int origin_x;
    int origin_y;
    ScSnipMode mode;
    ScWindowInfo windows[SC_MAX_WINDOWS];
    size_t window_count;
    int hovered_window_idx;

    bool has_pointer;
    bool dragging;
    double start_x;
    double start_y;
    double curr_x;
    double curr_y;
    char copied_hex[16];

    /* Freeform lasso points in logical (widget) coordinates */
    ScPoint *lasso_pts;
    size_t lasso_count;
    size_t lasso_cap;

    bool region_select_only;
    bool finished;
    ScSnipCompletedFn on_completed;
    ScRegionSelectedFn on_region_selected;
    ScSnipCancelledFn on_cancelled;
    ScSnipWindowRecaptureFn on_window_recapture;
    void *user_data;
} ScOverlayCtx;

static void overlay_free(ScOverlayCtx *ctx) {
    if (!ctx) return;
    if (ctx->desktop_pixbuf) {
        g_object_unref(ctx->desktop_pixbuf);
    }
    free(ctx->lasso_pts);
    free(ctx);
}

static void overlay_append_lasso(ScOverlayCtx *ctx, double x, double y) {
    if (ctx->lasso_count >= ctx->lasso_cap) {
        size_t next_cap = ctx->lasso_cap == 0 ? 256 : ctx->lasso_cap * 2;
        ScPoint *grown = (ScPoint *)realloc(ctx->lasso_pts, next_cap * sizeof(ScPoint));
        if (!grown) return;
        ctx->lasso_pts = grown;
        ctx->lasso_cap = next_cap;
    }
    ctx->lasso_pts[ctx->lasso_count].x = x;
    ctx->lasso_pts[ctx->lasso_count].y = y;
    ctx->lasso_count++;
}

/* Logical overlay allocation size (falls back to pixbuf size before allocation) */
static void overlay_logical_size(const ScOverlayCtx *ctx, int *out_w, int *out_h) {
    int pw = gdk_pixbuf_get_width(ctx->desktop_pixbuf);
    int ph = gdk_pixbuf_get_height(ctx->desktop_pixbuf);
    int aw = ctx->drawing_area ? gtk_widget_get_allocated_width(ctx->drawing_area) : 0;
    int ah = ctx->drawing_area ? gtk_widget_get_allocated_height(ctx->drawing_area) : 0;
    *out_w = aw > 1 ? aw : pw;
    *out_h = ah > 1 ? ah : ph;
}

/* HiDPI compensation: physical pixbuf pixels per logical overlay pixel */
static void overlay_scale(const ScOverlayCtx *ctx, double *out_sx, double *out_sy) {
    int lw = 0, lh = 0;
    overlay_logical_size(ctx, &lw, &lh);
    *out_sx = lw > 0 ? (double)gdk_pixbuf_get_width(ctx->desktop_pixbuf) / (double)lw : 1.0;
    *out_sy = lh > 0 ? (double)gdk_pixbuf_get_height(ctx->desktop_pixbuf) / (double)lh : 1.0;
}

/* Copy a physical-pixel region of the desktop pixbuf (NULL when the region is invalid) */
static GdkPixbuf *overlay_copy_region(ScOverlayCtx *ctx, ScRect phys) {
    int pw = gdk_pixbuf_get_width(ctx->desktop_pixbuf);
    int ph = gdk_pixbuf_get_height(ctx->desktop_pixbuf);
    ScRect r = sc_normalize_rect(phys.x, phys.y, (double)phys.x + phys.width, (double)phys.y + phys.height, pw, ph);
    if (r.width <= 0 || r.height <= 0) return NULL;
    GdkPixbuf *sub = gdk_pixbuf_new_subpixbuf(ctx->desktop_pixbuf, r.x, r.y, r.width, r.height);
    if (!sub) return NULL;
    GdkPixbuf *copy = gdk_pixbuf_copy(sub);
    g_object_unref(sub);
    return copy;
}

/* Window bounds -> physical rect local to desktop_pixbuf */
static ScRect overlay_window_phys_rect(const ScOverlayCtx *ctx, int idx) {
    ScRect wr = ctx->windows[idx].bounds;
    return sc_normalize_rect(
        wr.x - ctx->origin_x,
        wr.y - ctx->origin_y,
        (double)wr.x - ctx->origin_x + wr.width,
        (double)wr.y - ctx->origin_y + wr.height,
        gdk_pixbuf_get_width(ctx->desktop_pixbuf),
        gdk_pixbuf_get_height(ctx->desktop_pixbuf)
    );
}

static void overlay_sample_pixel(
    const ScOverlayCtx *ctx,
    double lx,
    double ly,
    int *out_px_x,
    int *out_px_y,
    unsigned char *out_r,
    unsigned char *out_g,
    unsigned char *out_b
) {
    int pw = gdk_pixbuf_get_width(ctx->desktop_pixbuf);
    int ph = gdk_pixbuf_get_height(ctx->desktop_pixbuf);
    double sx = 1.0, sy = 1.0;
    overlay_scale(ctx, &sx, &sy);
    int px = (int)floor(lx * sx);
    int py = (int)floor(ly * sy);
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px >= pw) px = pw - 1;
    if (py >= ph) py = ph - 1;

    if (out_px_x) *out_px_x = px;
    if (out_px_y) *out_px_y = py;

    const guchar *pixels = gdk_pixbuf_get_pixels(ctx->desktop_pixbuf);
    int rs = gdk_pixbuf_get_rowstride(ctx->desktop_pixbuf);
    int nc = gdk_pixbuf_get_n_channels(ctx->desktop_pixbuf);
    const guchar *p = pixels + py * rs + px * nc;
    if (out_r) *out_r = p[0];
    if (out_g) *out_g = p[1];
    if (out_b) *out_b = p[2];
}

static void overlay_finish_with_region(ScOverlayCtx *ctx, ScRect local_phys) {
    if (ctx->finished) return;
    ctx->finished = true;
    ScRect root_phys = {
        local_phys.x + ctx->origin_x,
        local_phys.y + ctx->origin_y,
        local_phys.width,
        local_phys.height
    };
    ScRegionSelectedFn cb = ctx->on_region_selected;
    void *ud = ctx->user_data;
    gtk_widget_destroy(ctx->window);
    if (cb) {
        cb(root_phys, ud);
    }
}

static void overlay_finish_with_pixbuf(ScOverlayCtx *ctx, GdkPixbuf *result, ScSnipMode mode) {
    if (ctx->finished) {
        if (result) g_object_unref(result);
        return;
    }
    ctx->finished = true;
    ScSnipCompletedFn cb = ctx->on_completed;
    void *ud = ctx->user_data;
    gtk_widget_destroy(ctx->window);
    if (cb) {
        cb(result, mode, ud);
    }
    if (result) {
        g_object_unref(result);
    }
}

static void overlay_cancel(ScOverlayCtx *ctx) {
    if (ctx->finished) return;
    ctx->finished = true;
    ScSnipCancelledFn cb = ctx->on_cancelled;
    void *ud = ctx->user_data;
    gtk_widget_destroy(ctx->window);
    if (cb) {
        cb(ud);
    }
}

static void overlay_request_window_recapture(ScOverlayCtx *ctx) {
    if (ctx->finished) return;
    ctx->finished = true;
    ScSnipWindowRecaptureFn cb = ctx->on_window_recapture;
    ScSnipCancelledFn cancel_cb = ctx->on_cancelled;
    void *ud = ctx->user_data;
    gtk_widget_destroy(ctx->window);
    if (cb) {
        cb(ud);
    } else if (cancel_cb) {
        cancel_cb(ud);
    }
}

static void overlay_sync_mode_buttons(ScOverlayCtx *ctx) {
    for (int i = 0; i < 4; ++i) {
        GtkStyleContext *sc = gtk_widget_get_style_context(ctx->mode_btns[i]);
        if ((int)ctx->mode == i) {
            gtk_style_context_add_class(sc, "sc-overlay-active");
        } else {
            gtk_style_context_remove_class(sc, "sc-overlay-active");
        }
    }
}

static void on_mode_btn_clicked(GtkButton *btn, gpointer user_data) {
    ScOverlayCtx *ctx = (ScOverlayCtx *)user_data;
    int m = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "sc-mode"));

    if ((ScSnipMode)m == SC_MODE_WINDOW && ctx->window_count == 0) {
        /* No enumerable windows (Wayland): never fake a window snip with the whole desktop */
        if (ctx->on_window_recapture) {
            overlay_request_window_recapture(ctx);
        }
        return;
    }

    ctx->mode = (ScSnipMode)m;
    ctx->dragging = false;
    ctx->lasso_count = 0;
    ctx->hovered_window_idx = -1;
    overlay_sync_mode_buttons(ctx);

    if (ctx->mode == SC_MODE_FULLSCREEN) {
        if (ctx->region_select_only) {
            ScRect full = {
                0,
                0,
                gdk_pixbuf_get_width(ctx->desktop_pixbuf),
                gdk_pixbuf_get_height(ctx->desktop_pixbuf)
            };
            overlay_finish_with_region(ctx, full);
            return;
        }
        GdkPixbuf *copy = gdk_pixbuf_copy(ctx->desktop_pixbuf);
        overlay_finish_with_pixbuf(ctx, copy, SC_MODE_FULLSCREEN);
        return;
    }
    gtk_widget_queue_draw(ctx->drawing_area);
}

static void on_cancel_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    overlay_cancel((ScOverlayCtx *)user_data);
}

static gboolean on_overlay_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    (void)widget;
    ScOverlayCtx *ctx = (ScOverlayCtx *)user_data;
    if (event->keyval == GDK_KEY_Escape) {
        overlay_cancel(ctx);
        return TRUE;
    }
    guint mods = event->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK);
    if (mods == 0 && (event->keyval == GDK_KEY_c || event->keyval == GDK_KEY_C) && ctx->has_pointer) {
        unsigned char r = 0, g = 0, b = 0;
        overlay_sample_pixel(ctx, ctx->curr_x, ctx->curr_y, NULL, NULL, &r, &g, &b);
        sc_format_hex_rgb(r, g, b, ctx->copied_hex, sizeof(ctx->copied_hex));
        sc_copy_text_to_clipboard(ctx->copied_hex, NULL);
        if (s_color_copied_cb) {
            s_color_copied_cb(ctx->copied_hex, s_color_copied_ud);
        }
        gtk_widget_queue_draw(ctx->drawing_area);
        return TRUE;
    }
    return FALSE;
}

static int overlay_find_window_at(const ScOverlayCtx *ctx, double lx, double ly) {
    double sx = 1.0, sy = 1.0;
    overlay_scale(ctx, &sx, &sy);
    /* Window bounds live in physical root coordinates */
    int gx = (int)floor(lx * sx) + ctx->origin_x;
    int gy = (int)floor(ly * sy) + ctx->origin_y;
    for (size_t i = 0; i < ctx->window_count; ++i) {
        ScRect r = ctx->windows[i].bounds;
        if (gx >= r.x && gx <= r.x + r.width && gy >= r.y && gy <= r.y + r.height) {
            return (int)i;
        }
    }
    return -1;
}

static gboolean on_overlay_button_press(GtkWidget *widget, GdkEventButton *event, gpointer user_data) {
    (void)widget;
    ScOverlayCtx *ctx = (ScOverlayCtx *)user_data;
    if (event->button == 3) {
        overlay_cancel(ctx);
        return TRUE;
    }
    if (event->button != 1) {
        return FALSE;
    }

    if (ctx->mode == SC_MODE_WINDOW) {
        int idx = overlay_find_window_at(ctx, event->x, event->y);
        if (idx >= 0) {
            ScRect local = overlay_window_phys_rect(ctx, idx);
            if (local.width >= 8 && local.height >= 8) {
                GdkPixbuf *cloned = overlay_copy_region(ctx, local);
                if (cloned) {
                    overlay_finish_with_pixbuf(ctx, cloned, SC_MODE_WINDOW);
                    return TRUE;
                }
            }
            return TRUE;
        }
        if (ctx->window_count > 0) {
            /* Clicking the bare X11 desktop / root background captures the desktop itself */
            GdkPixbuf *full = gdk_pixbuf_copy(ctx->desktop_pixbuf);
            overlay_finish_with_pixbuf(ctx, full, SC_MODE_WINDOW);
        }
        return TRUE;
    }

    ctx->dragging = true;
    ctx->start_x = event->x;
    ctx->start_y = event->y;
    ctx->curr_x = event->x;
    ctx->curr_y = event->y;
    if (ctx->mode == SC_MODE_FREEFORM) {
        ctx->lasso_count = 0;
        overlay_append_lasso(ctx, event->x, event->y);
    }
    gtk_widget_queue_draw(ctx->drawing_area);
    return TRUE;
}

static gboolean on_overlay_motion(GtkWidget *widget, GdkEventMotion *event, gpointer user_data) {
    (void)widget;
    ScOverlayCtx *ctx = (ScOverlayCtx *)user_data;
    ctx->has_pointer = true;
    ctx->curr_x = event->x;
    ctx->curr_y = event->y;
    ctx->copied_hex[0] = '\0';

    if (ctx->mode == SC_MODE_WINDOW) {
        int found = overlay_find_window_at(ctx, event->x, event->y);
        if (found != ctx->hovered_window_idx) {
            ctx->hovered_window_idx = found;
        }
        gtk_widget_queue_draw(ctx->drawing_area);
        return TRUE;
    }

    if (ctx->dragging && ctx->mode == SC_MODE_FREEFORM) {
        overlay_append_lasso(ctx, event->x, event->y);
    }
    gtk_widget_queue_draw(ctx->drawing_area);
    return TRUE;
}

static GdkPixbuf *overlay_mask_freeform(ScOverlayCtx *ctx) {
    double sx = 1.0, sy = 1.0;
    overlay_scale(ctx, &sx, &sy);
    int pw = gdk_pixbuf_get_width(ctx->desktop_pixbuf);
    int ph = gdk_pixbuf_get_height(ctx->desktop_pixbuf);

    ScPoint *phys = (ScPoint *)malloc(ctx->lasso_count * sizeof(ScPoint));
    if (!phys) return NULL;
    for (size_t i = 0; i < ctx->lasso_count; ++i) {
        phys[i].x = ctx->lasso_pts[i].x * sx;
        phys[i].y = ctx->lasso_pts[i].y * sy;
    }

    GdkPixbuf *masked = NULL;
    ScRect bbox;
    if (sc_polygon_bbox(phys, ctx->lasso_count, pw, ph, &bbox)) {
        cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, bbox.width, bbox.height);
        if (cairo_surface_status(surf) == CAIRO_STATUS_SUCCESS) {
            cairo_t *cr = cairo_create(surf);
            cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);
            cairo_new_path(cr);
            cairo_move_to(cr, phys[0].x - bbox.x, phys[0].y - bbox.y);
            for (size_t i = 1; i < ctx->lasso_count; ++i) {
                cairo_line_to(cr, phys[i].x - bbox.x, phys[i].y - bbox.y);
            }
            cairo_close_path(cr);
            cairo_clip(cr);
            gdk_cairo_set_source_pixbuf(cr, ctx->desktop_pixbuf, -bbox.x, -bbox.y);
            cairo_paint(cr);
            cairo_destroy(cr);
            masked = gdk_pixbuf_get_from_surface(surf, 0, 0, bbox.width, bbox.height);
        }
        cairo_surface_destroy(surf);
    }
    free(phys);
    return masked;
}

static gboolean on_overlay_button_release(GtkWidget *widget, GdkEventButton *event, gpointer user_data) {
    (void)widget;
    ScOverlayCtx *ctx = (ScOverlayCtx *)user_data;
    if (event->button != 1 || !ctx->dragging) {
        return FALSE;
    }
    ctx->dragging = false;
    ctx->curr_x = event->x;
    ctx->curr_y = event->y;

    int lw = 0, lh = 0;
    overlay_logical_size(ctx, &lw, &lh);
    int pw = gdk_pixbuf_get_width(ctx->desktop_pixbuf);
    int ph = gdk_pixbuf_get_height(ctx->desktop_pixbuf);

    if (ctx->mode == SC_MODE_RECTANGLE) {
        ScRect sel = sc_normalize_rect(ctx->start_x, ctx->start_y, ctx->curr_x, ctx->curr_y, lw, lh);
        if (sel.width >= 6 && sel.height >= 6) {
            ScRect phys = sc_scale_rect_to_pixbuf(sel, lw, lh, pw, ph);
            if (ctx->region_select_only) {
                overlay_finish_with_region(ctx, phys);
                return TRUE;
            }
            GdkPixbuf *cropped = overlay_copy_region(ctx, phys);
            if (cropped) {
                overlay_finish_with_pixbuf(ctx, cropped, SC_MODE_RECTANGLE);
                return TRUE;
            }
        }
        gtk_widget_queue_draw(ctx->drawing_area);
        return TRUE;
    }

    if (ctx->mode == SC_MODE_FREEFORM && ctx->lasso_count >= 3) {
        GdkPixbuf *masked = overlay_mask_freeform(ctx);
        if (masked) {
            overlay_finish_with_pixbuf(ctx, masked, SC_MODE_FREEFORM);
            return TRUE;
        }
        ctx->lasso_count = 0;
        gtk_widget_queue_draw(ctx->drawing_area);
    }

    return TRUE;
}

static gboolean on_overlay_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    ScOverlayCtx *ctx = (ScOverlayCtx *)user_data;
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    int pw = gdk_pixbuf_get_width(ctx->desktop_pixbuf);
    int ph = gdk_pixbuf_get_height(ctx->desktop_pixbuf);

    /* Fit the (possibly physical HiDPI) pixbuf into the logical allocation; UI stays 1:1 crisp */
    double sx = w > 0 ? (double)pw / (double)w : 1.0;
    double sy = h > 0 ? (double)ph / (double)h : 1.0;
    cairo_save(cr);
    if (sx > 0.0 && sy > 0.0 && (fabs(sx - 1.0) > 1e-6 || fabs(sy - 1.0) > 1e-6)) {
        cairo_scale(cr, 1.0 / sx, 1.0 / sy);
    }
    gdk_cairo_set_source_pixbuf(cr, ctx->desktop_pixbuf, 0.0, 0.0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_restore(cr);

    bool has_rect = false;
    ScRect sel = { 0, 0, 0, 0 };
    char label[192] = "";

    if (ctx->mode == SC_MODE_RECTANGLE && ctx->dragging) {
        sel = sc_normalize_rect(ctx->start_x, ctx->start_y, ctx->curr_x, ctx->curr_y, w, h);
        has_rect = true;
        ScRect phys = sc_scale_rect_to_pixbuf(sel, w, h, pw, ph);
        snprintf(label, sizeof(label), "%d x %d px", phys.width, phys.height);
    } else if (ctx->mode == SC_MODE_WINDOW &&
               ctx->hovered_window_idx >= 0 &&
               (size_t)ctx->hovered_window_idx < ctx->window_count) {
        ScRect phys = overlay_window_phys_rect(ctx, ctx->hovered_window_idx);
        sel = sc_scale_rect_to_pixbuf(phys, pw, ph, w, h);
        has_rect = true;
        snprintf(
            label,
            sizeof(label),
            "%.44s (%d x %d px)",
            ctx->windows[ctx->hovered_window_idx].title,
            phys.width,
            phys.height
        );
    }

    /* Draw dim overlay with even-odd cutout */
    cairo_save(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_rectangle(cr, 0.0, 0.0, (double)w, (double)h);
    if (has_rect) {
        cairo_rectangle(cr, (double)sel.x, (double)sel.y, (double)sel.width, (double)sel.height);
    } else if (ctx->mode == SC_MODE_FREEFORM && ctx->lasso_count >= 2) {
        cairo_move_to(cr, ctx->lasso_pts[0].x, ctx->lasso_pts[0].y);
        for (size_t i = 1; i < ctx->lasso_count; ++i) {
            cairo_line_to(cr, ctx->lasso_pts[i].x, ctx->lasso_pts[i].y);
        }
        cairo_close_path(cr);
    }
    cairo_set_source_rgba(cr, 0.06, 0.09, 0.16, 0.48);
    cairo_fill(cr);
    cairo_restore(cr);

    /* Selection border & live pixel badge */
    if (has_rect) {
        cairo_set_source_rgb(cr, 0.22, 0.74, 0.97);
        cairo_set_line_width(cr, 2.0);
        cairo_rectangle(cr, sel.x + 0.5, sel.y + 0.5, sel.width, sel.height);
        cairo_stroke(cr);

        if (label[0] != '\0') {
            cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
            cairo_set_font_size(cr, 12.0);
            cairo_text_extents_t ext;
            cairo_text_extents(cr, label, &ext);
            double bw = ext.width + 18.0;
            double bh = 24.0;
            double bx = (double)sel.x;
            double by = sel.y > 32 ? (double)sel.y - 30.0 : (double)sel.y + 8.0;

            cairo_set_source_rgba(cr, 0.06, 0.09, 0.16, 0.90);
            cairo_rectangle(cr, bx, by, bw, bh);
            cairo_fill(cr);

            cairo_set_source_rgb(cr, 0.97, 0.98, 0.99);
            cairo_move_to(cr, bx + 9.0, by + 16.0);
            cairo_show_text(cr, label);
        }
    } else if (ctx->mode == SC_MODE_FREEFORM && ctx->lasso_count >= 2) {
        cairo_set_source_rgb(cr, 0.22, 0.74, 0.97);
        cairo_set_line_width(cr, 2.0);
        cairo_move_to(cr, ctx->lasso_pts[0].x, ctx->lasso_pts[0].y);
        for (size_t i = 1; i < ctx->lasso_count; ++i) {
            cairo_line_to(cr, ctx->lasso_pts[i].x, ctx->lasso_pts[i].y);
        }
        cairo_stroke(cr);
    }

    /* Cursor-following 8x Pixel Loupe Magnifier HUD */
    if (ctx->has_pointer && ctx->desktop_pixbuf) {
        int px_x = 0, px_y = 0;
        unsigned char sr = 0, sg = 0, sb = 0;
        overlay_sample_pixel(ctx, ctx->curr_x, ctx->curr_y, &px_x, &px_y, &sr, &sg, &sb);

        char hex[16];
        sc_format_hex_rgb(sr, sg, sb, hex, sizeof(hex));

        const int loupe_w = 184;
        const int loupe_h = 178;
        ScLoupeLayout lay = sc_compute_loupe_layout(ctx->curr_x, ctx->curr_y, w, h, loupe_w, loupe_h, 22);

        cairo_save(cr);
        /* Card background */
        cairo_set_source_rgba(cr, 0.059, 0.090, 0.165, 0.94);
        cairo_rectangle(cr, (double)lay.box_x, (double)lay.box_y, (double)lay.box_w, (double)lay.box_h);
        cairo_fill(cr);

        cairo_set_source_rgba(cr, 0.278, 0.333, 0.412, 0.95);
        cairo_set_line_width(cr, 1.5);
        cairo_rectangle(cr, lay.box_x + 0.5, lay.box_y + 0.5, lay.box_w - 1.0, lay.box_h - 1.0);
        cairo_stroke(cr);

        /* 8x nearest-neighbor zoom grid (19x12 physical pixels -> 152x96) */
        const int grid_cols = 19;
        const int grid_rows = 12;
        const int cell = 8;
        const int patch_x = lay.box_x + 16;
        const int patch_y = lay.box_y + 10;
        const int patch_w = grid_cols * cell;
        const int patch_h = grid_rows * cell;

        cairo_save(cr);
        cairo_rectangle(cr, (double)patch_x, (double)patch_y, (double)patch_w, (double)patch_h);
        cairo_clip(cr);

        cairo_set_source_rgb(cr, 0.02, 0.03, 0.06);
        cairo_paint(cr);

        int src_x0 = px_x - grid_cols / 2;
        int src_y0 = px_y - grid_rows / 2;
        cairo_save(cr);
        cairo_translate(cr, (double)patch_x, (double)patch_y);
        cairo_scale(cr, (double)cell, (double)cell);
        gdk_cairo_set_source_pixbuf(cr, ctx->desktop_pixbuf, (double)(-src_x0), (double)(-src_y0));
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
        cairo_paint(cr);
        cairo_restore(cr);

        /* Subtle pixel grid */
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.12);
        cairo_set_line_width(cr, 1.0);
        for (int gx = 1; gx < grid_cols; ++gx) {
            double lx = patch_x + gx * cell + 0.5;
            cairo_move_to(cr, lx, (double)patch_y);
            cairo_line_to(cr, lx, (double)(patch_y + patch_h));
        }
        for (int gy = 1; gy < grid_rows; ++gy) {
            double ly = patch_y + gy * cell + 0.5;
            cairo_move_to(cr, (double)patch_x, ly);
            cairo_line_to(cr, (double)(patch_x + patch_w), ly);
        }
        cairo_stroke(cr);

        /* Center reticle around sampled pixel */
        int cx_cell = patch_x + (grid_cols / 2) * cell;
        int cy_cell = patch_y + (grid_rows / 2) * cell;
        cairo_set_source_rgb(cr, 0.22, 0.74, 0.97);
        cairo_set_line_width(cr, 1.5);
        cairo_rectangle(cr, cx_cell + 0.5, cy_cell + 0.5, (double)cell - 1.0, (double)cell - 1.0);
        cairo_stroke(cr);
        cairo_restore(cr);

        cairo_set_source_rgba(cr, 0.39, 0.45, 0.55, 0.9);
        cairo_set_line_width(cr, 1.0);
        cairo_rectangle(cr, patch_x - 0.5, patch_y - 0.5, patch_w + 1.0, patch_h + 1.0);
        cairo_stroke(cr);

        /* Coordinate & dimension readout */
        cairo_select_font_face(cr, "Monospace", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 11.0);
        char coord_buf[64];
        if (ctx->mode == SC_MODE_RECTANGLE && ctx->dragging && has_rect) {
            ScRect phys = sc_scale_rect_to_pixbuf(sel, w, h, pw, ph);
            snprintf(coord_buf, sizeof(coord_buf), "(%d,%d)  %dx%d", px_x, px_y, phys.width, phys.height);
        } else {
            snprintf(coord_buf, sizeof(coord_buf), "XY: %d, %d", px_x, px_y);
        }
        cairo_set_source_rgb(cr, 0.89, 0.91, 0.94);
        cairo_move_to(cr, (double)patch_x, (double)(patch_y + patch_h + 18));
        cairo_show_text(cr, coord_buf);

        /* Color swatch + #RRGGBB + C copy hint */
        int sw_y = patch_y + patch_h + 28;
        cairo_set_source_rgb(cr, sr / 255.0, sg / 255.0, sb / 255.0);
        cairo_rectangle(cr, (double)patch_x, (double)sw_y, 14.0, 14.0);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, 0.94, 0.96, 0.98);
        cairo_set_line_width(cr, 1.0);
        cairo_rectangle(cr, (double)patch_x + 0.5, (double)sw_y + 0.5, 13.0, 13.0);
        cairo_stroke(cr);

        char hex_buf[48];
        if (ctx->copied_hex[0] != '\0') {
            snprintf(hex_buf, sizeof(hex_buf), "Copied %s", ctx->copied_hex);
            cairo_set_source_rgb(cr, 0.29, 0.87, 0.50);
        } else {
            snprintf(hex_buf, sizeof(hex_buf), "%s  [C]", hex);
            cairo_set_source_rgb(cr, 0.58, 0.77, 0.99);
        }
        cairo_move_to(cr, (double)(patch_x + 20), (double)(sw_y + 11));
        cairo_show_text(cr, hex_buf);
        cairo_restore(cr);
    }

    return TRUE;
}

static void on_overlay_realize(GtkWidget *widget, gpointer user_data) {
    (void)user_data;
    GdkWindow *gdk_win = gtk_widget_get_window(widget);
    if (gdk_win) {
        /* Span every monitor on multi-head X11 (_NET_WM_FULLSCREEN_MONITORS); no-op on Wayland */
        gdk_window_set_fullscreen_mode(gdk_win, GDK_FULLSCREEN_ON_ALL_MONITORS);
    }
}

static void on_overlay_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    overlay_free((ScOverlayCtx *)user_data);
}

/* Logical (GDK) geometry covering every monitor; falls back to the pixbuf size */
static void overlay_logical_desktop_size(int pix_w, int pix_h, int *out_w, int *out_h) {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    bool any = false;
    GdkDisplay *disp = gdk_display_get_default();
    int n = disp ? gdk_display_get_n_monitors(disp) : 0;
    for (int i = 0; i < n; ++i) {
        GdkMonitor *mon = gdk_display_get_monitor(disp, i);
        if (!mon) continue;
        GdkRectangle g;
        gdk_monitor_get_geometry(mon, &g);
        if (g.width <= 0 || g.height <= 0) continue;
        if (!any) {
            x1 = g.x;
            y1 = g.y;
            x2 = g.x + g.width;
            y2 = g.y + g.height;
            any = true;
        } else {
            if (g.x < x1) x1 = g.x;
            if (g.y < y1) y1 = g.y;
            if (g.x + g.width > x2) x2 = g.x + g.width;
            if (g.y + g.height > y2) y2 = g.y + g.height;
        }
    }
    *out_w = any ? x2 - x1 : pix_w;
    *out_h = any ? y2 - y1 : pix_h;
}

static void launch_overlay_internal(
    GdkPixbuf *desktop_pixbuf,
    int origin_x,
    int origin_y,
    ScSnipMode initial_mode,
    const ScWindowInfo *windows,
    size_t window_count,
    bool region_select_only,
    ScSnipCompletedFn on_completed,
    ScRegionSelectedFn on_region_selected,
    ScSnipCancelledFn on_cancelled,
    ScSnipWindowRecaptureFn on_window_recapture,
    void *user_data
) {
    if (!desktop_pixbuf) {
        if (on_cancelled) on_cancelled(user_data);
        return;
    }

    if (initial_mode == SC_MODE_FULLSCREEN) {
        if (region_select_only) {
            ScRect full = {
                origin_x,
                origin_y,
                gdk_pixbuf_get_width(desktop_pixbuf),
                gdk_pixbuf_get_height(desktop_pixbuf)
            };
            if (on_region_selected) on_region_selected(full, user_data);
        } else {
            GdkPixbuf *copy = gdk_pixbuf_copy(desktop_pixbuf);
            if (on_completed) on_completed(copy, SC_MODE_FULLSCREEN, user_data);
            if (copy) g_object_unref(copy);
        }
        return;
    }

    ScOverlayCtx *ctx = (ScOverlayCtx *)calloc(1, sizeof(ScOverlayCtx));
    if (!ctx) {
        if (on_cancelled) on_cancelled(user_data);
        return;
    }
    ctx->desktop_pixbuf = g_object_ref(desktop_pixbuf);
    ctx->origin_x = origin_x;
    ctx->origin_y = origin_y;
    ctx->mode = region_select_only ? SC_MODE_RECTANGLE : initial_mode;
    ctx->hovered_window_idx = -1;
    ctx->region_select_only = region_select_only;
    ctx->on_completed = on_completed;
    ctx->on_region_selected = on_region_selected;
    ctx->on_cancelled = on_cancelled;
    ctx->on_window_recapture = on_window_recapture;
    ctx->user_data = user_data;

    if (!region_select_only && windows && window_count > 0) {
        ctx->window_count = window_count > SC_MAX_WINDOWS ? SC_MAX_WINDOWS : window_count;
        memcpy(ctx->windows, windows, ctx->window_count * sizeof(ScWindowInfo));
    }
    if (ctx->mode == SC_MODE_WINDOW && ctx->window_count == 0) {
        /* Nothing to hover: start in Rectangle mode instead of a dead Window mode */
        ctx->mode = SC_MODE_RECTANGLE;
    }

    int pix_w = gdk_pixbuf_get_width(desktop_pixbuf);
    int pix_h = gdk_pixbuf_get_height(desktop_pixbuf);
    int logical_w = pix_w, logical_h = pix_h;
    overlay_logical_desktop_size(pix_w, pix_h, &logical_w, &logical_h);

    ctx->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(ctx->window), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(ctx->window), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(ctx->window), logical_w, logical_h);
    gtk_window_move(GTK_WINDOW(ctx->window), origin_x, origin_y);
    g_signal_connect(ctx->window, "realize", G_CALLBACK(on_overlay_realize), ctx);
    gtk_window_fullscreen(GTK_WINDOW(ctx->window));

    GtkWidget *overlay_container = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(ctx->window), overlay_container);

    ctx->drawing_area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(ctx->drawing_area, TRUE);
    gtk_widget_set_vexpand(ctx->drawing_area, TRUE);
    gtk_widget_add_events(
        ctx->drawing_area,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK
    );
    gtk_container_add(GTK_CONTAINER(overlay_container), ctx->drawing_area);

    /* Floating Windows 11-style Capture Mode Bar */
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "sc-overlay-bar");
    gtk_widget_set_halign(bar, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(bar, GTK_ALIGN_START);
    gtk_widget_set_margin_top(bar, 18);

    const char *labels[4] = { "Rectangle", "Window", "Fullscreen", "Freeform" };
    for (int i = 0; i < 4; ++i) {
        GtkWidget *b = gtk_button_new_with_label(labels[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "sc-overlay-btn");
        g_object_set_data(G_OBJECT(b), "sc-mode", GINT_TO_POINTER(i));
        g_signal_connect(b, "clicked", G_CALLBACK(on_mode_btn_clicked), ctx);
        gtk_box_pack_start(GTK_BOX(bar), b, FALSE, FALSE, 0);
        ctx->mode_btns[i] = b;
    }

    if (region_select_only) {
        gtk_widget_set_no_show_all(ctx->mode_btns[SC_MODE_WINDOW], TRUE);
        gtk_widget_set_no_show_all(ctx->mode_btns[SC_MODE_FREEFORM], TRUE);
        gtk_widget_hide(ctx->mode_btns[SC_MODE_WINDOW]);
        gtk_widget_hide(ctx->mode_btns[SC_MODE_FREEFORM]);
    } else if (ctx->window_count == 0) {
        GtkWidget *win_btn = ctx->mode_btns[SC_MODE_WINDOW];
        if (on_window_recapture) {
            gtk_widget_set_tooltip_text(win_btn, "Pick a window with the desktop portal");
        } else {
            gtk_widget_set_sensitive(win_btn, FALSE);
            gtk_widget_set_tooltip_text(win_btn, "Window snips are unavailable on this display session");
        }
    }

    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel (Esc)");
    gtk_style_context_add_class(gtk_widget_get_style_context(cancel_btn), "sc-overlay-btn");
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_btn_clicked), ctx);
    gtk_box_pack_start(GTK_BOX(bar), cancel_btn, FALSE, FALSE, 0);

    overlay_sync_mode_buttons(ctx);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay_container), bar);

    g_signal_connect(ctx->drawing_area, "draw", G_CALLBACK(on_overlay_draw), ctx);
    g_signal_connect(ctx->drawing_area, "button-press-event", G_CALLBACK(on_overlay_button_press), ctx);
    g_signal_connect(ctx->drawing_area, "motion-notify-event", G_CALLBACK(on_overlay_motion), ctx);
    g_signal_connect(ctx->drawing_area, "button-release-event", G_CALLBACK(on_overlay_button_release), ctx);
    g_signal_connect(ctx->window, "key-press-event", G_CALLBACK(on_overlay_key_press), ctx);
    g_signal_connect(ctx->window, "destroy", G_CALLBACK(on_overlay_destroy), ctx);

    gtk_widget_show_all(ctx->window);
    gtk_window_present(GTK_WINDOW(ctx->window));

    GdkWindow *gdk_win = gtk_widget_get_window(ctx->drawing_area);
    ctx->curr_x = (double)logical_w / 2.0;
    ctx->curr_y = (double)logical_h / 2.0;
    ctx->has_pointer = true;
    if (gdk_win) {
        GdkDisplay *disp = gdk_window_get_display(gdk_win);
        GdkCursor *cross = gdk_cursor_new_for_display(disp, GDK_CROSSHAIR);
        gdk_window_set_cursor(gdk_win, cross);
        if (cross) g_object_unref(cross);

        GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
        GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
        if (ptr) {
            gdouble px = 0.0, py = 0.0;
            gdk_window_get_device_position_double(gdk_win, ptr, &px, &py, NULL);
            if (px >= 0.0 && px < (double)logical_w && py >= 0.0 && py < (double)logical_h) {
                ctx->curr_x = px;
                ctx->curr_y = py;
            }
        }
    }
}

void sc_launch_capture_overlay(
    GdkPixbuf *desktop_pixbuf,
    int origin_x,
    int origin_y,
    ScSnipMode initial_mode,
    const ScWindowInfo *windows,
    size_t window_count,
    ScSnipCompletedFn on_completed,
    ScSnipCancelledFn on_cancelled,
    ScSnipWindowRecaptureFn on_window_recapture,
    void *user_data
) {
    launch_overlay_internal(
        desktop_pixbuf,
        origin_x,
        origin_y,
        initial_mode,
        windows,
        window_count,
        false,
        on_completed,
        NULL,
        on_cancelled,
        on_window_recapture,
        user_data
    );
}

void sc_launch_region_overlay(
    GdkPixbuf *desktop_pixbuf,
    int origin_x,
    int origin_y,
    bool fullscreen_default,
    ScRegionSelectedFn on_selected,
    ScSnipCancelledFn on_cancelled,
    void *user_data
) {
    launch_overlay_internal(
        desktop_pixbuf,
        origin_x,
        origin_y,
        fullscreen_default ? SC_MODE_FULLSCREEN : SC_MODE_RECTANGLE,
        NULL,
        0,
        true,
        NULL,
        on_selected,
        on_cancelled,
        NULL,
        user_data
    );
}
