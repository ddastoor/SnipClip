#define _POSIX_C_SOURCE 200809L

#include <gdk/gdkkeysyms.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "autostart.h"
#include "capture_backend.h"
#include "config_store.h"
#include "display_detect.h"
#include "editor_canvas.h"
#include "geometry.h"
#include "global_hotkey.h"
#include "ocr_redact.h"
#include "overlay.h"
#include "pin_window.h"
#include "recorder.h"
#include "snipclip_version.h"
#include "tray_sni.h"

typedef struct {
    GtkWidget *window;
    GtkWidget *new_btn;
    GtkWidget *snip_mode_btn;
    GtkWidget *record_mode_btn;
    GtkWidget *mode_combo;
    GtkWidget *delay_combo;
    GtkWidget *record_format_combo;
    GtkWidget *record_stop_btn;
    GtkWidget *record_timer_lbl;
    GtkWidget *editor_actions_box;
    GtkWidget *open_btn;
    GtkWidget *menu_btn;
    GtkWidget *menu_popover;
    GtkWidget *shortcut_btn;
    GtkWidget *clear_snip_btn;
    GtkWidget *autostart_check;
    GtkWidget *annot_scroll;
    GtkWidget *tool_btns[SC_TOOL_COUNT];
    GtkWidget *ruler_toggle;
    GtkWidget *color_btn;
    GtkWidget *width_scale;
    GtkWidget *text_actions_btn;
    GtkWidget *text_actions_popover;
    GtkWidget *scan_qr_btn;
    GtkWidget *beautify_btn;
    GtkWidget *beautify_style_combo;
    GtkWidget *pin_btn;
    GtkWidget *undo_btn;
    GtkWidget *redo_btn;
    GtkWidget *crop_banner;
    GtkWidget *status_bar;
    GtkWidget *status_session_lbl;
    GtkWidget *status_msg_lbl;
    GtkWidget *status_dims_lbl;
    GtkWidget *status_zoom_lbl;

    ScEditorCanvas *editor;
    ScDisplaySession session;
    ScSnipMode snip_mode;
    int delay_seconds;
    int countdown_remaining;
    guint countdown_timer_id;
    guint grab_timer_id;
    bool capture_in_progress;
    bool window_was_visible;
    bool background_mode;

    bool record_mode;
    bool recording_active;
    ScRecordFormat record_fmt;
    GPid record_pid;
    guint record_watch_id;
    guint record_timer_id;
    int record_elapsed_sec;
    char record_tmp_path[512];

    guint custom_keyval;
    GdkModifierType custom_mods;
    char custom_shortcut_label[64];

    /* Persisted preferences ($XDG_CONFIG_HOME/snipclip/config.ini). Holds the on-disk values;
     * CLI overrides only affect snip_mode / delay_seconds / custom_* above for this run. */
    ScConfig config;
    char config_path[4096];
    bool have_config_path;

    ScGlobalHotkey *hotkey;
    ScTraySni *tray_sni;
    GList *pinned_windows;
} ScApp;

static const char *APP_CSS =
    "window { background-color: #f8fafc; color: #0f172a; }"
    ".sc-cmd-bar { background-color: #ffffff; border-bottom: 1px solid #e2e8f0; padding: 3px 4px; }"
    ".sc-cmd-bar combobox, .sc-cmd-bar combobox box { min-width: 0; min-height: 0; padding: 0; margin: 0; }"
    ".sc-cmd-bar combobox button, .sc-cmd-bar combobox button.combo { min-width: 0; min-height: 0; padding: 2px 4px; margin: 0; font-size: 11px; }"
    ".sc-annot-bar { background-color: #f8fafc; border-bottom: 1px solid #e2e8f0; padding: 4px 8px; }"
    ".sc-annot-bar viewport { background-image: none; background-color: transparent; border: none; }"
    ".sc-crop-bar { background-color: #eff6ff; border-bottom: 1px solid #bfdbfe; padding: 5px 10px; }"
    ".sc-status-bar { background-color: #ffffff; border-top: 1px solid #e2e8f0; padding: 4px 10px; font-size: 11.5px; color: #475569; }"
    "button.sc-primary-btn { min-width: 0; min-height: 0; background-image: none; background-color: #0f172a; color: #ffffff; border: 1px solid #0f172a; border-radius: 6px; padding: 3px 6px; margin: 0; font-weight: 700; font-size: 11.5px; }"
    "button.sc-primary-btn:hover { background-color: #1e293b; }"
    "button.sc-tool-btn { min-width: 0; min-height: 0; background-image: none; background-color: #ffffff; color: #0f172a; border: 1px solid #cbd5e1; border-radius: 6px; padding: 3px 5px; margin: 0; font-weight: 600; font-size: 11.5px; }"
    "button.sc-tool-btn:hover { background-color: #f1f5f9; }"
    "button.sc-tool-active { background-image: none; background-color: #dbeafe; color: #1d4ed8; border-color: #2563eb; }"
    "button.sc-mode-pill { min-width: 0; min-height: 0; background-image: none; background-color: #ffffff; color: #0f172a; border: 1px solid #cbd5e1; border-radius: 5px; padding: 2px 4px; margin: 0; font-weight: 600; font-size: 10.5px; }"
    "button.sc-mode-pill.sc-tool-active { background-image: none; background-color: #dbeafe; color: #1d4ed8; border-color: #2563eb; }"
    "button.sc-stop-btn { min-width: 0; min-height: 0; background-image: none; background-color: #dc2626; color: #ffffff; border: 1px solid #b91c1c; border-radius: 6px; padding: 3px 6px; margin: 0; font-weight: 700; font-size: 11px; }"
    "button.sc-menu-item { min-width: 0; min-height: 0; background-image: none; background-color: transparent; color: #0f172a; border: none; border-radius: 5px; padding: 6px 10px; font-weight: 500; font-size: 12px; }"
    "button.sc-menu-item:hover { background-color: #f1f5f9; }"
    "button.sc-menu-item:disabled { color: #94a3b8; }"
    ".sc-overlay-bar { background-color: #1e293b; border: 1px solid #334155; border-radius: 8px; padding: 5px 6px; }"
    "button.sc-overlay-btn { min-width: 0; min-height: 0; background-image: none; background-color: transparent; color: #e2e8f0; border: none; border-radius: 6px; padding: 6px 12px; font-weight: 600; font-size: 12px; }"
    "button.sc-overlay-btn:hover { background-color: #334155; }"
    "button.sc-overlay-active { background-image: none; background-color: #2563eb; color: #ffffff; }";

static void app_set_status_message(ScApp *app, const char *msg) {
    if (!app || !app->status_msg_lbl) return;
    gtk_label_set_text(GTK_LABEL(app->status_msg_lbl), msg ? msg : "");
}

/* Modal error/warning dialog. The message is always passed through a "%s" format so file names
 * and GError text can never be interpreted as printf directives. */
static void app_show_message_dialog(ScApp *app, GtkMessageType type, const char *primary, const char *detail) {
    GtkWidget *dlg = gtk_message_dialog_new(
        app && app->window ? GTK_WINDOW(app->window) : NULL,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        type,
        GTK_BUTTONS_OK,
        "%s",
        primary ? primary : ""
    );
    if (detail && *detail) {
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", detail);
    }
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void app_save_config(ScApp *app) {
    if (!app || !app->have_config_path) return;
    /* Silent best-effort persistence: unwritable config dirs never interrupt snipping */
    (void)sc_config_save(app->config_path, &app->config);
}

static void query_monitor_workarea(GtkWidget *win, int *out_w, int *out_h) {
    int ww = 0;
    int wh = 0;
    GdkDisplay *disp = gdk_display_get_default();
    if (disp) {
        GdkMonitor *mon = NULL;
        GdkWindow *gdk_win = win ? gtk_widget_get_window(win) : NULL;
        if (gdk_win) {
            mon = gdk_display_get_monitor_at_window(disp, gdk_win);
        }
        if (!mon) {
            mon = gdk_display_get_primary_monitor(disp);
        }
        if (!mon && gdk_display_get_n_monitors(disp) > 0) {
            mon = gdk_display_get_monitor(disp, 0);
        }
        if (mon) {
            GdkRectangle wa;
            gdk_monitor_get_workarea(mon, &wa);
            ww = wa.width;
            wh = wa.height;
        }
    }
    if (out_w) *out_w = ww;
    if (out_h) *out_h = wh;
}

static void app_sync_tool_buttons(ScApp *app) {
    if (!app || !app->editor) return;
    ScToolKind active = sc_editor_get_tool(app->editor);
    for (int i = 0; i < SC_TOOL_COUNT; ++i) {
        if (!app->tool_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(app->tool_btns[i]);
        if ((int)active == i) {
            gtk_style_context_add_class(sc, "sc-tool-active");
        } else {
            gtk_style_context_remove_class(sc, "sc-tool-active");
        }
    }
}

static void app_sync_record_controls(ScApp *app) {
    if (!app) return;
    bool rec = app->record_mode;
    bool active = app->recording_active;

    if (app->snip_mode_btn) {
        GtkStyleContext *sc = gtk_widget_get_style_context(app->snip_mode_btn);
        if (!rec) gtk_style_context_add_class(sc, "sc-tool-active");
        else gtk_style_context_remove_class(sc, "sc-tool-active");
    }
    if (app->record_mode_btn) {
        GtkStyleContext *sc = gtk_widget_get_style_context(app->record_mode_btn);
        if (rec) gtk_style_context_add_class(sc, "sc-tool-active");
        else gtk_style_context_remove_class(sc, "sc-tool-active");
    }
    if (app->delay_combo) {
        gtk_widget_set_visible(app->delay_combo, !rec);
    }
    if (app->record_format_combo) {
        gtk_widget_set_visible(app->record_format_combo, rec);
    }
    if (app->new_btn && app->countdown_timer_id == 0) {
        gtk_button_set_label(GTK_BUTTON(app->new_btn), rec ? "● Rec" : "+ New");
        gtk_widget_set_sensitive(app->new_btn, !active);
    }
    if (app->record_stop_btn) {
        gtk_widget_set_visible(app->record_stop_btn, active);
    }
    if (app->record_timer_lbl) {
        gtk_widget_set_visible(app->record_timer_lbl, active);
    }
}

static void app_sync_window_mode(ScApp *app, bool resize_to_fit) {
    if (!app || !app->editor || !app->window) return;
    bool has_img = sc_editor_has_image(app->editor);

    if (app->editor_actions_box) {
        gtk_widget_set_visible(app->editor_actions_box, has_img);
    }
    if (app->open_btn) {
        gtk_widget_set_visible(app->open_btn, !has_img);
    }
    if (app->annot_scroll) {
        gtk_widget_set_visible(app->annot_scroll, has_img);
    }
    if (app->status_bar) {
        gtk_widget_set_visible(app->status_bar, has_img);
    }
    if (app->crop_banner) {
        gtk_widget_set_visible(app->crop_banner, has_img && sc_editor_is_crop_active(app->editor));
    }
    if (app->clear_snip_btn) {
        gtk_widget_set_sensitive(app->clear_snip_btn, has_img);
    }

    if (resize_to_fit) {
        int iw = 0, ih = 0;
        if (has_img) {
            sc_editor_get_dimensions(app->editor, &iw, &ih);
        }
        int ww = 0, wh = 0;
        query_monitor_workarea(app->window, &ww, &wh);
        int target_w = SC_LAUNCHER_WIDTH;
        int target_h = SC_LAUNCHER_HEIGHT;
        sc_compute_window_size(iw, ih, ww, wh, &target_w, &target_h);
        gtk_window_resize(GTK_WINDOW(app->window), target_w, target_h);
    }
}

static void on_editor_state_changed(void *user_data) {
    ScApp *app = (ScApp *)user_data;
    if (!app || !app->editor) return;

    if (app->undo_btn) {
        gtk_widget_set_sensitive(app->undo_btn, sc_editor_can_undo(app->editor));
    }
    if (app->redo_btn) {
        gtk_widget_set_sensitive(app->redo_btn, sc_editor_can_redo(app->editor));
    }
    app_sync_window_mode(app, false);
    app_sync_tool_buttons(app);

    if (app->status_dims_lbl) {
        int w = 0, h = 0;
        sc_editor_get_dimensions(app->editor, &w, &h);
        if (w > 0 && h > 0) {
            char dims[64];
            snprintf(dims, sizeof(dims), "%d x %d px", w, h);
            gtk_label_set_text(GTK_LABEL(app->status_dims_lbl), dims);
        } else {
            gtk_label_set_text(GTK_LABEL(app->status_dims_lbl), "No snip loaded");
        }
    }

    if (app->status_zoom_lbl) {
        char zbuf[32];
        snprintf(zbuf, sizeof(zbuf), "%d%%", (int)llround(sc_editor_get_zoom(app->editor) * 100.0));
        gtk_label_set_text(GTK_LABEL(app->status_zoom_lbl), zbuf);
    }
}

static const char *map_shortcut_key_token(const char *tok) {
    if (strcmp(tok, "+") == 0 || g_ascii_strcasecmp(tok, "Plus") == 0) return "plus";
    if (strcmp(tok, "-") == 0 || g_ascii_strcasecmp(tok, "Minus") == 0) return "minus";
    if (strcmp(tok, "=") == 0 || g_ascii_strcasecmp(tok, "Equal") == 0) return "equal";
    if (g_ascii_strcasecmp(tok, "PrintScreen") == 0 || g_ascii_strcasecmp(tok, "PrtSc") == 0 ||
        g_ascii_strcasecmp(tok, "Print") == 0) {
        return "Print";
    }
    if (g_ascii_strcasecmp(tok, "Esc") == 0) return "Escape";
    if (g_ascii_strcasecmp(tok, "Space") == 0) return "space";
    return tok;
}

static bool append_str_bounded(char *dst, size_t dst_sz, const char *src) {
    if (!dst || !src || dst_sz == 0) return false;
    size_t dlen = strlen(dst);
    size_t slen = strlen(src);
    if (dlen + slen >= dst_sz) return false;
    memcpy(dst + dlen, src, slen + 1);
    return true;
}

static bool append_modifier_token(char *gtk_spec, size_t sz, const char *tok) {
    const char *mod = NULL;
    if (g_ascii_strcasecmp(tok, "Ctrl") == 0 || g_ascii_strcasecmp(tok, "Control") == 0 ||
        g_ascii_strcasecmp(tok, "Primary") == 0) {
        mod = "<Control>";
    } else if (g_ascii_strcasecmp(tok, "Shift") == 0) {
        mod = "<Shift>";
    } else if (g_ascii_strcasecmp(tok, "Alt") == 0) {
        mod = "<Alt>";
    } else if (g_ascii_strcasecmp(tok, "Super") == 0 || g_ascii_strcasecmp(tok, "Meta") == 0 ||
               g_ascii_strcasecmp(tok, "Win") == 0) {
        mod = "<Super>";
    }
    if (!mod) return false;
    return append_str_bounded(gtk_spec, sz, mod);
}

/* Editor chords that must never be captured by the custom global capture shortcut */
static bool is_reserved_editor_chord(guint keyval, GdkModifierType mods) {
    guint kv = gdk_keyval_to_lower(keyval);
    GdkModifierType m = mods & gtk_accelerator_get_default_mod_mask();
    if (m == GDK_CONTROL_MASK) {
        return kv == GDK_KEY_z || kv == GDK_KEY_y || kv == GDK_KEY_c || kv == GDK_KEY_s ||
               kv == GDK_KEY_n || kv == GDK_KEY_o || kv == GDK_KEY_p;
    }
    if (m == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        return kv == GDK_KEY_z;
    }
    return false;
}

static bool parse_shortcut_accelerator(
    const char *spec,
    guint *out_keyval,
    GdkModifierType *out_mods,
    char *out_display,
    size_t out_display_sz
) {
    if (!spec || !*spec) return false;

    /* Support both "Ctrl+Shift+S" human format and "<Control><Shift>s" GTK accelerator format.
     * A literal plus key is written "Ctrl++" (trailing "++") or "Ctrl+Plus". */
    char gtk_spec[128] = "";
    if (strchr(spec, '<') != NULL) {
        snprintf(gtk_spec, sizeof(gtk_spec), "%s", spec);
    } else {
        char copy[128];
        snprintf(copy, sizeof(copy), "%s", spec);
        size_t len = strlen(copy);
        const char *key_tok = NULL;

        if (strcmp(copy, "+") == 0) {
            key_tok = "+";
            copy[0] = '\0';
        } else if (len >= 2 && copy[len - 1] == '+' && copy[len - 2] == '+') {
            key_tok = "+";
            copy[len - 2] = '\0';
        } else {
            char *last_plus = strrchr(copy, '+');
            if (last_plus) {
                *last_plus = '\0';
                key_tok = last_plus + 1;
            } else {
                key_tok = copy;
            }
        }
        if (!key_tok || !*key_tok) return false;

        char key_buf[128];
        snprintf(key_buf, sizeof(key_buf), "%s", key_tok);
        if (key_tok != copy) {
            char *saveptr = NULL;
            for (char *tok = strtok_r(copy, "+", &saveptr); tok != NULL; tok = strtok_r(NULL, "+", &saveptr)) {
                if (!append_modifier_token(gtk_spec, sizeof(gtk_spec), tok)) {
                    return false;
                }
            }
        }
        if (!append_str_bounded(gtk_spec, sizeof(gtk_spec), map_shortcut_key_token(key_buf))) {
            return false;
        }
    }

    guint kv = 0;
    GdkModifierType mods = 0;
    gtk_accelerator_parse(gtk_spec, &kv, &mods);
    if (kv == 0) return false;

    *out_keyval = gdk_keyval_to_lower(kv);
    *out_mods = mods & gtk_accelerator_get_default_mod_mask();
    gchar *label = gtk_accelerator_get_label(kv, *out_mods);
    snprintf(out_display, out_display_sz, "%s", label ? label : spec);
    g_free(label);
    return true;
}

/* Custom shortcut match; for non-letter symbols (e.g. "+") Shift is implied by the layout */
static bool shortcut_matches(guint want_kv, GdkModifierType want_mods, guint kv, GdkModifierType mods) {
    if (want_kv == 0 || kv != want_kv) return false;
    if (mods == want_mods) return true;
    bool is_symbol = gdk_keyval_to_upper(kv) == gdk_keyval_to_lower(kv);
    return is_symbol && (mods & ~GDK_SHIFT_MASK) == (want_mods & ~GDK_SHIFT_MASK);
}

static void app_present_window(ScApp *app) {
    gtk_widget_show(app->window);
    gtk_window_present(GTK_WINDOW(app->window));
}

static void on_snip_completed(GdkPixbuf *captured, ScSnipMode mode, void *user_data) {
    (void)mode;
    ScApp *app = (ScApp *)user_data;
    app->capture_in_progress = false;

    if (captured) {
        sc_editor_set_pixbuf(app->editor, captured);
        sc_copy_pixbuf_to_clipboard(captured, &app->session);
        app_set_status_message(app, "Snip captured and copied to clipboard.");
    }

    app_sync_window_mode(app, true);
    app_present_window(app);
}

static void on_snip_cancelled(void *user_data) {
    ScApp *app = (ScApp *)user_data;
    app->capture_in_progress = false;
    app_set_status_message(app, "Snip cancelled.");
    app_sync_window_mode(app, !sc_editor_has_image(app->editor));
    /* Resident --background sessions stay hidden when a hotkey snip is cancelled */
    if (!app->background_mode || app->window_was_visible) {
        app_present_window(app);
    }
}

static gboolean perform_wayland_window_recapture(gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    app->grab_timer_id = 0;

    GdkPixbuf *win_pix = sc_capture_wayland_window_interactive();
    if (win_pix) {
        on_snip_completed(win_pix, SC_MODE_WINDOW, app);
        g_object_unref(win_pix);
        return G_SOURCE_REMOVE;
    }

    app->capture_in_progress = false;
    app_sync_window_mode(app, !sc_editor_has_image(app->editor));
    app_present_window(app);
    app_set_status_message(app, "Window snip unavailable.");
    app_show_message_dialog(
        app,
        GTK_MESSAGE_WARNING,
        "Interactive window capture is unavailable.",
        "The XDG Desktop Portal window picker was cancelled or is not provided by this Wayland "
        "compositor. Use Rectangle or Freeform mode to select the window area instead."
    );
    return G_SOURCE_REMOVE;
}

/* Overlay "Window" button on Wayland (no enumerable windows): re-capture through the portal
 * picker after the overlay has closed, instead of silently grabbing the whole desktop. */
static void on_overlay_window_recapture(void *user_data) {
    ScApp *app = (ScApp *)user_data;
    if (app->grab_timer_id != 0) {
        g_source_remove(app->grab_timer_id);
    }
    app->grab_timer_id = g_timeout_add(150, perform_wayland_window_recapture, app);
}

static gboolean perform_delayed_desktop_grab(gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    app->grab_timer_id = 0;
    int ox = 0, oy = 0;

    if (app->session.protocol == SC_PROTO_WAYLAND && app->snip_mode == SC_MODE_WINDOW) {
        /* Portal picker only; on failure fall back to the overlay (Rectangle) rather than
         * returning an unrequested full-desktop image as a "window" snip. */
        GdkPixbuf *win_pix = sc_capture_wayland_window_interactive();
        if (win_pix) {
            on_snip_completed(win_pix, SC_MODE_WINDOW, app);
            g_object_unref(win_pix);
            return G_SOURCE_REMOVE;
        }
    }

    GdkPixbuf *desktop = sc_capture_desktop_pixbuf(&app->session, false, &ox, &oy);
    if (!desktop) {
        app->capture_in_progress = false;
        app_sync_window_mode(app, !sc_editor_has_image(app->editor));
        app_present_window(app);
        app_show_message_dialog(
            app,
            GTK_MESSAGE_WARNING,
            "Unable to capture desktop pixels.",
            "On Wayland compositors, ensure xdg-desktop-portal (or grim / spectacle) is active."
        );
        return G_SOURCE_REMOVE;
    }

    /* Always enumerate on X11 so switching to Window mode inside the overlay can highlight and
     * crop individual windows even when the snip started in Rectangle / Freeform mode. */
    ScWindowInfo wins[SC_MAX_WINDOWS];
    size_t win_count = 0;
    if (app->session.protocol == SC_PROTO_X11) {
        win_count = sc_enumerate_x11_windows(wins, SC_MAX_WINDOWS);
    }

    sc_launch_capture_overlay(
        desktop,
        ox,
        oy,
        app->snip_mode,
        wins,
        win_count,
        on_snip_completed,
        on_snip_cancelled,
        app->session.protocol == SC_PROTO_WAYLAND ? on_overlay_window_recapture : NULL,
        app
    );
    g_object_unref(desktop);
    return G_SOURCE_REMOVE;
}

static void begin_capture_sequence(ScApp *app) {
    app->capture_in_progress = true;
    bool was_visible = gtk_widget_get_visible(app->window);
    app->window_was_visible = was_visible;
    gtk_widget_hide(app->window);
    while (gtk_events_pending()) {
        gtk_main_iteration_do(FALSE);
    }
    if (app->grab_timer_id != 0) {
        g_source_remove(app->grab_timer_id);
    }
    app->grab_timer_id = g_timeout_add(was_visible ? 200 : 40, perform_delayed_desktop_grab, app);
}

static void on_overlay_color_copied(const char *hex_color, void *user_data) {
    ScApp *app = (ScApp *)user_data;
    if (!app || !hex_color) return;
    char msg[64];
    snprintf(msg, sizeof(msg), "Copied pixel color %s to clipboard.", hex_color);
    app_set_status_message(app, msg);
}

static void on_pin_closed(ScPinWindow *pin, void *user_data) {
    ScApp *app = (ScApp *)user_data;
    if (!app) return;
    app->pinned_windows = g_list_remove(app->pinned_windows, pin);
}

static void action_pin_snip(ScApp *app) {
    if (!app || !sc_editor_has_image(app->editor)) return;
    GdkPixbuf *flat = sc_editor_render_pixbuf(app->editor);
    if (!flat) return;
    ScPinWindow *pin = sc_pin_window_new(flat, &app->session, on_pin_closed, app);
    g_object_unref(flat);
    if (pin) {
        app->pinned_windows = g_list_prepend(app->pinned_windows, pin);
        app_set_status_message(app, "Pinned snip always-on-top (Esc to close, Scroll to zoom).");
    }
}

static char *write_unframed_temp_png(ScApp *app) {
    GdkPixbuf *unframed = sc_editor_render_unframed_pixbuf(app->editor);
    if (!unframed) return NULL;
    gchar *tmp_path = NULL;
    gint fd = g_file_open_tmp("snipclip_scan_XXXXXX.png", &tmp_path, NULL);
    if (fd < 0 || !tmp_path) {
        g_free(tmp_path);
        g_object_unref(unframed);
        return NULL;
    }
    close(fd);
    gboolean ok = gdk_pixbuf_save(unframed, tmp_path, "png", NULL, NULL);
    g_object_unref(unframed);
    if (!ok) {
        g_unlink(tmp_path);
        g_free(tmp_path);
        return NULL;
    }
    return tmp_path;
}

static size_t run_tesseract_tsv(ScApp *app, ScOcrWord *out_words, size_t max_words, bool *out_missing) {
    if (out_missing) *out_missing = false;
    if (!sc_has_binary_in_path("tesseract", NULL)) {
        if (out_missing) *out_missing = true;
        return 0;
    }
    char *tmp_path = write_unframed_temp_png(app);
    if (!tmp_path) return 0;

    gchar *argv[] = { "tesseract", tmp_path, "stdout", "--psm", "6", "tsv", NULL };
    gchar *stdout_str = NULL;
    gint exit_status = -1;
    gboolean spawned = g_spawn_sync(
        NULL,
        argv,
        NULL,
        G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
        NULL,
        NULL,
        &stdout_str,
        NULL,
        &exit_status,
        NULL
    );
    g_unlink(tmp_path);
    g_free(tmp_path);

    size_t n = 0;
    if (spawned && exit_status == 0 && stdout_str) {
        n = sc_ocr_parse_tsv(stdout_str, out_words, max_words);
    }
    g_free(stdout_str);
    return n;
}

static void on_ocr_copy_all_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->text_actions_popover) {
        gtk_popover_popdown(GTK_POPOVER(app->text_actions_popover));
    }
    if (!sc_editor_has_image(app->editor)) return;

    ScOcrWord *words = (ScOcrWord *)calloc(512, sizeof(ScOcrWord));
    if (!words) return;
    bool missing = false;
    size_t n = run_tesseract_tsv(app, words, 512, &missing);
    if (missing) {
        free(words);
        app_set_status_message(app, "Install tesseract-ocr to enable OCR text extraction.");
        app_show_message_dialog(
            app,
            GTK_MESSAGE_INFO,
            "Offline OCR helper not installed.",
            "Install the optional 'tesseract-ocr' package to extract or auto-redact text."
        );
        return;
    }
    if (n == 0) {
        free(words);
        app_set_status_message(app, "No recognizable text found in snip.");
        return;
    }

    char *joined = (char *)malloc(32768);
    if (joined) {
        size_t len = sc_ocr_join_text(words, n, joined, 32768);
        if (len > 0) {
            sc_copy_text_to_clipboard(joined, &app->session);
            char msg[96];
            snprintf(msg, sizeof(msg), "Copied %zu recognized OCR word(s) to clipboard.", n);
            app_set_status_message(app, msg);
        }
        free(joined);
    }
    free(words);
}

static void on_ocr_auto_redact_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->text_actions_popover) {
        gtk_popover_popdown(GTK_POPOVER(app->text_actions_popover));
    }
    if (!sc_editor_has_image(app->editor)) return;

    ScOcrWord *words = (ScOcrWord *)calloc(512, sizeof(ScOcrWord));
    if (!words) return;
    bool missing = false;
    size_t n = run_tesseract_tsv(app, words, 512, &missing);
    if (missing) {
        free(words);
        app_set_status_message(app, "Install tesseract-ocr to enable sensitive text auto-redact.");
        app_show_message_dialog(
            app,
            GTK_MESSAGE_INFO,
            "Offline OCR helper not installed.",
            "Install the optional 'tesseract-ocr' package to auto-redact sensitive text."
        );
        return;
    }

    int iw = 0, ih = 0;
    sc_editor_get_dimensions(app->editor, &iw, &ih);
    ScOcrSensitiveMatch *matches = (ScOcrSensitiveMatch *)calloc(128, sizeof(ScOcrSensitiveMatch));
    if (matches) {
        size_t mcount = sc_ocr_find_sensitive_matches(words, n, iw, ih, matches, 128);
        if (mcount > 0) {
            ScRect rects[128];
            for (size_t i = 0; i < mcount; ++i) {
                rects[i] = matches[i].bounds;
            }
            sc_editor_add_redact_rects(app->editor, rects, mcount);
            char msg[96];
            snprintf(msg, sizeof(msg), "Auto-redacted %zu sensitive item(s).", mcount);
            app_set_status_message(app, msg);
        } else {
            app_set_status_message(app, "No sensitive text patterns detected.");
        }
        free(matches);
    }
    free(words);
}

static void on_scan_qr_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (!sc_editor_has_image(app->editor)) return;

    if (!sc_has_binary_in_path("zbarimg", NULL)) {
        app_set_status_message(app, "Install zbar-tools to enable QR code scanning.");
        app_show_message_dialog(
            app,
            GTK_MESSAGE_INFO,
            "QR scanner helper not installed.",
            "Install the optional 'zbar-tools' package to scan QR codes in snips."
        );
        return;
    }

    char *tmp_path = write_unframed_temp_png(app);
    if (!tmp_path) return;

    gchar *argv[] = { "zbarimg", "--quiet", "--raw", tmp_path, NULL };
    gchar *stdout_str = NULL;
    gint exit_status = -1;
    gboolean spawned = g_spawn_sync(
        NULL,
        argv,
        NULL,
        G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
        NULL,
        NULL,
        &stdout_str,
        NULL,
        &exit_status,
        NULL
    );
    g_unlink(tmp_path);
    g_free(tmp_path);

    char payload[2048] = "";
    bool is_url = false;
    bool ok = spawned && exit_status == 0 && stdout_str &&
              sc_qr_parse_raw_output(stdout_str, payload, sizeof(payload), &is_url);
    g_free(stdout_str);

    if (!ok) {
        app_set_status_message(app, "No QR code detected in snip.");
        app_show_message_dialog(app, GTK_MESSAGE_INFO, "No QR code detected.", "Try cropping closer to the QR code and scan again.");
        return;
    }

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        is_url ? "QR Code Detected (URL)" : "QR Code Detected",
        GTK_WINDOW(app->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Close",
        GTK_RESPONSE_CLOSE,
        "Copy to Clipboard",
        GTK_RESPONSE_ACCEPT,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dlg), 400, 140);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(content), 14);
    GtkWidget *lbl = gtk_label_new(payload);
    gtk_label_set_selectable(GTK_LABEL(lbl), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_box_pack_start(GTK_BOX(content), lbl, TRUE, TRUE, 4);
    gtk_widget_show_all(content);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        sc_copy_text_to_clipboard(payload, &app->session);
        app_set_status_message(app, "Copied decoded QR payload to clipboard.");
    }
    gtk_widget_destroy(dlg);
}

static void on_beautify_toggled(GtkToggleButton *btn, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    ScBeautifyConfig cfg;
    sc_editor_get_beautify(app->editor, &cfg);
    cfg.enabled = gtk_toggle_button_get_active(btn);
    sc_editor_set_beautify(app->editor, &cfg);
    if (app->beautify_style_combo) {
        gtk_widget_set_sensitive(app->beautify_style_combo, cfg.enabled);
    }
    app_set_status_message(app, cfg.enabled ? "Beautify frame enabled." : "Beautify frame disabled.");
}

static void on_beautify_style_changed(GtkComboBox *combo, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    const gchar *id = gtk_combo_box_get_active_id(combo);
    if (!id) return;
    ScBeautifyConfig cfg;
    sc_editor_get_beautify(app->editor, &cfg);
    if (strcmp(id, "sunset") == 0) cfg.style = SC_BEAUTIFY_SUNSET;
    else if (strcmp(id, "slate") == 0) cfg.style = SC_BEAUTIFY_SLATE;
    else if (strcmp(id, "mint") == 0) cfg.style = SC_BEAUTIFY_MINT;
    else cfg.style = SC_BEAUTIFY_OCEAN;
    sc_editor_set_beautify(app->editor, &cfg);
}

static void on_pin_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    action_pin_snip((ScApp *)user_data);
}

static void on_autostart_toggled(GtkToggleButton *btn, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    bool want = gtk_toggle_button_get_active(btn);
    char path[4096];
    if (sc_autostart_default_path(path, sizeof(path)) && sc_autostart_set_enabled(path, want)) {
        app_set_status_message(app, want ? "Autostart enabled (snipclip --background)." : "Autostart disabled.");
    } else {
        app_set_status_message(app, "Unable to update autostart entry.");
    }
}

static void update_record_timer_label(ScApp *app) {
    if (!app || !app->record_timer_lbl) return;
    int mins = app->record_elapsed_sec / 60;
    int secs = app->record_elapsed_sec % 60;
    char buf[32];
    snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
    gtk_label_set_text(GTK_LABEL(app->record_timer_lbl), buf);
}

static gboolean on_record_timer_tick(gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    if (!app || !app->recording_active) {
        if (app) app->record_timer_id = 0;
        return G_SOURCE_REMOVE;
    }
    app->record_elapsed_sec++;
    update_record_timer_label(app);
    return G_SOURCE_CONTINUE;
}

static void save_recorded_file_dialog(ScApp *app, const char *tmp_file) {
    if (!tmp_file || !g_file_test(tmp_file, G_FILE_TEST_EXISTS)) {
        app_set_status_message(app, "Recording finished with empty output.");
        return;
    }

    char default_name[64];
    snprintf(default_name, sizeof(default_name), "SnipClip-Recording%s", sc_record_format_ext(app->record_fmt));
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Save Screen Recording As",
        GTK_WINDOW(app->window),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Discard",
        GTK_RESPONSE_CANCEL,
        "_Save",
        GTK_RESPONSE_ACCEPT,
        NULL
    );
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), default_name);
    const char *vids = g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS);
    if (vids) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), vids);
    }

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *dest = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        gtk_widget_destroy(dlg);
        dlg = NULL;
        if (dest) {
            GFile *src_f = g_file_new_for_path(tmp_file);
            GFile *dst_f = g_file_new_for_path(dest);
            GError *err = NULL;
            if (g_file_move(src_f, dst_f, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, &err)) {
                char msg[512];
                snprintf(msg, sizeof(msg), "Saved recording to %s", dest);
                app_set_status_message(app, msg);
            } else {
                app_show_message_dialog(
                    app,
                    GTK_MESSAGE_ERROR,
                    "Unable to save screen recording.",
                    err && err->message ? err->message : "File move error."
                );
            }
            if (err) g_error_free(err);
            g_object_unref(src_f);
            g_object_unref(dst_f);
            g_free(dest);
        }
    }
    if (dlg) gtk_widget_destroy(dlg);
    g_unlink(tmp_file);
}

static void on_record_child_exited(GPid pid, gint status, gpointer user_data) {
    (void)status;
    ScApp *app = (ScApp *)user_data;
    g_spawn_close_pid(pid);
    if (!app) return;

    app->record_pid = 0;
    app->record_watch_id = 0;
    if (app->record_timer_id != 0) {
        g_source_remove(app->record_timer_id);
        app->record_timer_id = 0;
    }
    app->recording_active = false;
    if (app->record_stop_btn) {
        gtk_button_set_label(GTK_BUTTON(app->record_stop_btn), "Stop & Save");
        gtk_widget_set_sensitive(app->record_stop_btn, TRUE);
    }
    app_sync_record_controls(app);
    app_present_window(app);

    char tmp_copy[512];
    snprintf(tmp_copy, sizeof(tmp_copy), "%s", app->record_tmp_path);
    app->record_tmp_path[0] = '\0';
    save_recorded_file_dialog(app, tmp_copy);
}

static void on_record_region_selected(ScRect physical_region, void *user_data) {
    ScApp *app = (ScApp *)user_data;
    app->capture_in_progress = false;

    ScRecorderBackend backend = sc_recorder_select_backend(app->session.protocol, sc_has_binary_in_path, NULL);
    if (backend == SC_REC_NONE) {
        app_present_window(app);
        app_show_message_dialog(
            app,
            GTK_MESSAGE_INFO,
            "Screen recorder helper not installed.",
            "Install 'wf-recorder' (Wayland) or 'ffmpeg' (X11) to enable screen recording."
        );
        return;
    }

    int ox = 0, oy = 0;
    (void)ox;
    (void)oy;
    ScRect even = sc_recorder_even_rect(
        physical_region,
        physical_region.x + physical_region.width + 1,
        physical_region.y + physical_region.height + 1
    );
    if (even.width < 16 || even.height < 16) {
        app_present_window(app);
        app_set_status_message(app, "Recording region too small.");
        return;
    }

    snprintf(
        app->record_tmp_path,
        sizeof(app->record_tmp_path),
        "%s/snipclip_rec_%ld%s",
        g_get_tmp_dir(),
        (long)getpid(),
        sc_record_format_ext(app->record_fmt)
    );

    const char *argv[24];
    char scratch[512];
    size_t argc = sc_recorder_build_argv(
        backend,
        app->record_fmt,
        &even,
        app->session.x11_display,
        app->record_tmp_path,
        argv,
        24,
        scratch,
        sizeof(scratch)
    );
    if (argc == 0) {
        app_present_window(app);
        return;
    }

    GError *err = NULL;
    gboolean spawned = g_spawn_async_with_pipes(
        NULL,
        (gchar **)argv,
        NULL,
        G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
        NULL,
        NULL,
        &app->record_pid,
        NULL,
        NULL,
        NULL,
        &err
    );
    if (!spawned || app->record_pid == 0) {
        if (err) g_error_free(err);
        app_present_window(app);
        app_show_message_dialog(
            app,
            GTK_MESSAGE_ERROR,
            "Unable to start screen recording.",
            "Failed to launch recorder process."
        );
        return;
    }

    app->recording_active = true;
    app->record_elapsed_sec = 0;
    update_record_timer_label(app);
    app->record_watch_id = g_child_watch_add(app->record_pid, on_record_child_exited, app);
    app->record_timer_id = g_timeout_add(1000, on_record_timer_tick, app);
    app_sync_record_controls(app);
    app_set_status_message(app, "Recording active. Click 'Stop & Save' when finished.");
    app_present_window(app);
}

static gboolean perform_record_region_grab(gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    app->grab_timer_id = 0;
    int ox = 0, oy = 0;
    GdkPixbuf *desktop = sc_capture_desktop_pixbuf(&app->session, false, &ox, &oy);
    if (!desktop) {
        app->capture_in_progress = false;
        app_present_window(app);
        app_show_message_dialog(
            app,
            GTK_MESSAGE_WARNING,
            "Unable to capture desktop for region selection.",
            "Ensure a display capture backend is active."
        );
        return G_SOURCE_REMOVE;
    }

    sc_launch_region_overlay(
        desktop,
        ox,
        oy,
        app->snip_mode == SC_MODE_FULLSCREEN,
        on_record_region_selected,
        on_snip_cancelled,
        app
    );
    g_object_unref(desktop);
    return G_SOURCE_REMOVE;
}

static void trigger_screen_record(ScApp *app) {
    if (!app || app->capture_in_progress || app->recording_active) return;

    ScRecorderBackend backend = sc_recorder_select_backend(app->session.protocol, sc_has_binary_in_path, NULL);
    if (backend == SC_REC_NONE) {
        app_show_message_dialog(
            app,
            GTK_MESSAGE_INFO,
            "Screen recorder helper not installed.",
            "Install optional 'wf-recorder' (Wayland) or 'ffmpeg' (X11) to record screen regions."
        );
        return;
    }

    app->capture_in_progress = true;
    bool was_visible = gtk_widget_get_visible(app->window);
    app->window_was_visible = was_visible;
    gtk_widget_hide(app->window);
    while (gtk_events_pending()) {
        gtk_main_iteration_do(FALSE);
    }
    if (app->grab_timer_id != 0) {
        g_source_remove(app->grab_timer_id);
    }
    app->grab_timer_id = g_timeout_add(was_visible ? 200 : 40, perform_record_region_grab, app);
}

static void on_record_stop_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (!app || !app->recording_active || app->record_pid == 0) return;
    gtk_button_set_label(GTK_BUTTON(app->record_stop_btn), "Stopping...");
    gtk_widget_set_sensitive(app->record_stop_btn, FALSE);
    kill((pid_t)app->record_pid, SIGINT);
}

static void on_snip_mode_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    app->record_mode = false;
    app_sync_record_controls(app);
}

static void on_record_mode_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    app->record_mode = true;
    app_sync_record_controls(app);
}

static void on_record_format_changed(GtkComboBox *combo, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    const gchar *id = gtk_combo_box_get_active_id(combo);
    if (id) {
        sc_record_format_from_string(id, &app->record_fmt);
    }
}

static void trigger_new_snip(ScApp *app);

static void on_tray_new_snip(void *user_data) {
    trigger_new_snip((ScApp *)user_data);
}

static void on_tray_open_window(void *user_data) {
    app_present_window((ScApp *)user_data);
}

static void on_tray_quit(void *user_data) {
    ScApp *app = (ScApp *)user_data;
    if (app && app->window) {
        gtk_widget_destroy(app->window);
    }
}

static void reset_new_button(ScApp *app) {
    if (!app->new_btn) return;
    gtk_button_set_label(GTK_BUTTON(app->new_btn), app->record_mode ? "● Rec" : "+ New");
    gtk_widget_set_sensitive(app->new_btn, !app->recording_active);
}

static void cancel_countdown(ScApp *app) {
    if (app->countdown_timer_id != 0) {
        g_source_remove(app->countdown_timer_id);
        app->countdown_timer_id = 0;
    }
    app->countdown_remaining = 0;
    reset_new_button(app);
}

static gboolean on_countdown_tick(gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    if (app->countdown_remaining <= 0) {
        app->countdown_timer_id = 0;
        reset_new_button(app);
        begin_capture_sequence(app);
        return G_SOURCE_REMOVE;
    }

    char buf[48];
    snprintf(buf, sizeof(buf), "Snip in %ds...", app->countdown_remaining);
    gtk_button_set_label(GTK_BUTTON(app->new_btn), buf);
    app->countdown_remaining--;
    return G_SOURCE_CONTINUE;
}

static void trigger_new_snip(ScApp *app) {
    if (!app || app->capture_in_progress || app->countdown_timer_id != 0) return;

    if (app->delay_seconds > 0) {
        app->countdown_remaining = app->delay_seconds - 1;
        gtk_widget_set_sensitive(app->new_btn, FALSE);
        char buf[48];
        snprintf(buf, sizeof(buf), "Snip in %ds...", app->delay_seconds);
        gtk_button_set_label(GTK_BUTTON(app->new_btn), buf);
        app->countdown_timer_id = g_timeout_add(1000, on_countdown_tick, app);
    } else {
        begin_capture_sequence(app);
    }
}

static void on_new_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->record_mode) {
        trigger_screen_record(app);
    } else {
        trigger_new_snip(app);
    }
}

static void on_mode_changed(GtkComboBox *combo, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    const gchar *id = gtk_combo_box_get_active_id(combo);
    ScSnipMode m = SC_MODE_RECTANGLE;
    if (id && sc_snip_mode_from_string(id, &m)) {
        app->snip_mode = m;
        app->config.snip_mode = m;
        app_save_config(app);
    }
}

static void on_delay_changed(GtkComboBox *combo, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    const gchar *id = gtk_combo_box_get_active_id(combo);
    if (id) {
        int d = atoi(id);
        if (sc_config_is_valid_delay(d)) {
            app->delay_seconds = d;
            app->config.delay_seconds = d;
            app_save_config(app);
        }
    }
}

static void on_tool_clicked(GtkButton *btn, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    int t = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "sc-tool"));
    sc_editor_set_tool(app->editor, (ScToolKind)t);
}

static void on_ruler_toggled(GtkToggleButton *btn, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    sc_editor_set_ruler_visible(app->editor, gtk_toggle_button_get_active(btn));
}

static void on_color_set(GtkColorButton *btn, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    GdkRGBA rgba;
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(btn), &rgba);
    sc_editor_set_color_rgba(app->editor, &rgba);
}

static void on_width_changed(GtkRange *range, gpointer user_data) {
    ScApp *app = (ScApp *)user_data;
    sc_editor_set_stroke_width(app->editor, gtk_range_get_value(range));
}

static void on_undo_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    sc_editor_undo(app->editor);
}

static void on_redo_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    sc_editor_redo(app->editor);
}

static void on_clear_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    sc_editor_clear_ink(app->editor);
}

static void on_clear_snip_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->menu_popover) {
        gtk_popover_popdown(GTK_POPOVER(app->menu_popover));
    }
    sc_editor_reset_to_empty(app->editor);
    app_set_status_message(app, "");
    app_sync_window_mode(app, true);
}

static void on_apply_crop_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    sc_editor_apply_crop(app->editor);
}

static void on_cancel_crop_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    sc_editor_cancel_crop(app->editor);
}

static void action_copy_clipboard(ScApp *app) {
    if (!sc_editor_has_image(app->editor)) return;
    GdkPixbuf *flat = sc_editor_render_pixbuf(app->editor);
    if (flat) {
        sc_copy_pixbuf_to_clipboard(flat, &app->session);
        g_object_unref(flat);
        app_set_status_message(app, "Copied annotated snip to clipboard.");
    }
}

static void on_copy_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    action_copy_clipboard((ScApp *)user_data);
}

static void action_save_file(ScApp *app) {
    if (!sc_editor_has_image(app->editor)) return;

    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Save Snip As",
        GTK_WINDOW(app->window),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Cancel",
        GTK_RESPONSE_CANCEL,
        "_Save",
        GTK_RESPONSE_ACCEPT,
        NULL
    );
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), "SnipClip-Capture.png");

    const char *pics = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
    if (pics) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), pics);
    }

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *chosen = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        gtk_widget_destroy(dlg);
        dlg = NULL;
        if (chosen) {
            /* Append .png when the user typed an extensionless name (e.g. "MySnip") */
            char *filename = NULL;
            const char *base = strrchr(chosen, '/');
            base = base ? base + 1 : chosen;
            const char *dot = strrchr(base, '.');
            bool appended_ext = false;
            if (!dot || dot == base || dot[1] == '\0') {
                filename = g_strconcat(chosen, dot && dot[1] == '\0' ? "png" : ".png", NULL);
                appended_ext = true;
            } else {
                filename = g_strdup(chosen);
            }
            g_free(chosen);

            bool proceed = true;
            if (appended_ext && g_file_test(filename, G_FILE_TEST_EXISTS)) {
                /* The chooser only confirmed the extensionless name; confirm the real target */
                GtkWidget *confirm = gtk_message_dialog_new(
                    GTK_WINDOW(app->window),
                    GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                    GTK_MESSAGE_QUESTION,
                    GTK_BUTTONS_YES_NO,
                    "A file named \"%s\" already exists. Replace it?",
                    filename
                );
                proceed = gtk_dialog_run(GTK_DIALOG(confirm)) == GTK_RESPONSE_YES;
                gtk_widget_destroy(confirm);
            }

            GdkPixbuf *flat = proceed ? sc_editor_render_pixbuf(app->editor) : NULL;
            if (flat) {
                const char *fmt = "png";
                const char *ext = strrchr(filename, '.');
                if (ext && (g_ascii_strcasecmp(ext, ".jpg") == 0 || g_ascii_strcasecmp(ext, ".jpeg") == 0)) {
                    fmt = "jpeg";
                }
                GError *err = NULL;
                gboolean saved = FALSE;
                if (strcmp(fmt, "jpeg") == 0 && gdk_pixbuf_get_has_alpha(flat)) {
                    /* JPEG has no alpha channel: flatten onto opaque RGB before encoding */
                    GdkPixbuf *opaque = gdk_pixbuf_composite_color_simple(
                        flat,
                        gdk_pixbuf_get_width(flat),
                        gdk_pixbuf_get_height(flat),
                        GDK_INTERP_NEAREST,
                        255,
                        8,
                        0xffffffu,
                        0xffffffu
                    );
                    if (opaque) {
                        GdkPixbuf *rgb = gdk_pixbuf_new(
                            GDK_COLORSPACE_RGB, FALSE, 8, gdk_pixbuf_get_width(opaque), gdk_pixbuf_get_height(opaque)
                        );
                        if (rgb) {
                            gdk_pixbuf_copy_area(
                                opaque, 0, 0, gdk_pixbuf_get_width(opaque), gdk_pixbuf_get_height(opaque), rgb, 0, 0
                            );
                        }
                        g_object_unref(opaque);
                        if (rgb) {
                            saved = gdk_pixbuf_save(rgb, filename, fmt, &err, "quality", "92", NULL);
                            g_object_unref(rgb);
                        }
                    }
                } else {
                    saved = gdk_pixbuf_save(flat, filename, fmt, &err, NULL);
                }
                if (saved) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Saved snip to %s", filename);
                    app_set_status_message(app, msg);
                } else {
                    app_set_status_message(app, "Unable to save snip.");
                    char primary[1200];
                    snprintf(primary, sizeof(primary), "Unable to save snip to \"%s\".", filename);
                    app_show_message_dialog(
                        app,
                        GTK_MESSAGE_ERROR,
                        primary,
                        err && err->message ? err->message : "Unknown image encoder error."
                    );
                }
                if (err) g_error_free(err);
                g_object_unref(flat);
            }
            g_free(filename);
        }
    }
    if (dlg) gtk_widget_destroy(dlg);
}

static void on_save_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    action_save_file((ScApp *)user_data);
}

static void action_open_file(ScApp *app) {
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Open Image in SnipClip",
        GTK_WINDOW(app->window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel",
        GTK_RESPONSE_CANCEL,
        "_Open",
        GTK_RESPONSE_ACCEPT,
        NULL
    );
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "Images (PNG, JPEG, WebP, BMP)");
    gtk_file_filter_add_pixbuf_formats(flt);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        gtk_widget_destroy(dlg);
        dlg = NULL;
        if (filename) {
            GError *err = NULL;
            GdkPixbuf *loaded = gdk_pixbuf_new_from_file(filename, &err);
            if (loaded) {
                sc_editor_set_pixbuf(app->editor, loaded);
                g_object_unref(loaded);
                app_sync_window_mode(app, true);
                app_set_status_message(app, "Opened image file.");
            } else {
                char primary[1200];
                snprintf(primary, sizeof(primary), "Unable to open \"%s\".", filename);
                app_show_message_dialog(
                    app,
                    GTK_MESSAGE_ERROR,
                    primary,
                    err && err->message ? err->message : "The file is not a supported image."
                );
            }
            if (err) g_error_free(err);
            g_free(filename);
        }
    }
    if (dlg) gtk_widget_destroy(dlg);
}

static void on_open_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    action_open_file((ScApp *)user_data);
}

static void on_open_menu_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->menu_popover) {
        gtk_popover_popdown(GTK_POPOVER(app->menu_popover));
    }
    action_open_file(app);
}

static void on_quit_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->menu_popover) {
        gtk_popover_popdown(GTK_POPOVER(app->menu_popover));
    }
    gtk_widget_destroy(app->window);
}

typedef struct {
    GtkWidget *dialog;
    GtkWidget *prompt_lbl;
    guint recorded_kv;
    GdkModifierType recorded_mods;
    bool valid;
} ShortcutRecordState;

static gboolean on_record_shortcut_key(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    (void)widget;
    ShortcutRecordState *st = (ShortcutRecordState *)user_data;
    if (event->is_modifier) return TRUE;
    if (event->keyval == GDK_KEY_Escape) {
        gtk_dialog_response(GTK_DIALOG(st->dialog), GTK_RESPONSE_CANCEL);
        return TRUE;
    }

    GdkModifierType mods = event->state & gtk_accelerator_get_default_mod_mask();
    guint lower_kv = gdk_keyval_to_lower(event->keyval);

    bool is_fn_or_print =
        (lower_kv == GDK_KEY_Print || lower_kv == GDK_KEY_Sys_Req ||
         (lower_kv >= GDK_KEY_F1 && lower_kv <= GDK_KEY_F12));

    if (!is_fn_or_print && mods == 0) {
        gtk_label_set_text(
            GTK_LABEL(st->prompt_lbl),
            "Combine regular keys with Ctrl, Alt, or Shift (or press F1-F12 / PrintScreen)."
        );
        return TRUE;
    }

    if (is_reserved_editor_chord(lower_kv, mods)) {
        gchar *acc = gtk_accelerator_get_label(lower_kv, mods);
        char msg[192];
        snprintf(
            msg,
            sizeof(msg),
            "%s is reserved for editor actions (Undo/Redo/Copy/Save/New/Open). Choose another combination.",
            acc ? acc : "That shortcut"
        );
        g_free(acc);
        gtk_label_set_text(GTK_LABEL(st->prompt_lbl), msg);
        return TRUE;
    }

    st->recorded_kv = lower_kv;
    st->recorded_mods = mods;
    st->valid = true;
    gtk_dialog_response(GTK_DIALOG(st->dialog), GTK_RESPONSE_ACCEPT);
    return TRUE;
}

static void on_shortcut_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->menu_popover) {
        gtk_popover_popdown(GTK_POPOVER(app->menu_popover));
    }

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Customize Capture Shortcut",
        GTK_WINDOW(app->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel",
        GTK_RESPONSE_CANCEL,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dlg), 420, 150);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(content), 16);

    char info[192];
    snprintf(
        info,
        sizeof(info),
        "Press any key combination to trigger New Snip.\n(PrintScreen is always active alongside %s.)",
        app->custom_shortcut_label
    );
    GtkWidget *lbl = gtk_label_new(info);
    gtk_box_pack_start(GTK_BOX(content), lbl, TRUE, TRUE, 8);
    gtk_widget_show_all(content);

    ShortcutRecordState st = { dlg, lbl, 0, 0, false };
    g_signal_connect(dlg, "key-press-event", G_CALLBACK(on_record_shortcut_key), &st);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT && st.valid) {
        app->custom_keyval = st.recorded_kv;
        app->custom_mods = st.recorded_mods;
        gchar *acc_lbl = gtk_accelerator_get_label(st.recorded_kv, st.recorded_mods);
        snprintf(
            app->custom_shortcut_label,
            sizeof(app->custom_shortcut_label),
            "%s",
            acc_lbl ? acc_lbl : "Custom"
        );
        g_free(acc_lbl);

        gchar *acc_name = gtk_accelerator_name(st.recorded_kv, st.recorded_mods);
        if (acc_name && strlen(acc_name) < sizeof(app->config.custom_shortcut)) {
            snprintf(app->config.custom_shortcut, sizeof(app->config.custom_shortcut), "%s", acc_name);
            app_save_config(app);
        }
        g_free(acc_name);

        if (app->hotkey) {
            sc_global_hotkey_bind(app->hotkey, app->custom_keyval, app->custom_mods);
        }

        char btn_txt[96];
        snprintf(btn_txt, sizeof(btn_txt), "Shortcut: %s...", app->custom_shortcut_label);
        gtk_button_set_label(GTK_BUTTON(app->shortcut_btn), btn_txt);
        GtkWidget *child = gtk_bin_get_child(GTK_BIN(app->shortcut_btn));
        if (child) gtk_widget_set_halign(child, GTK_ALIGN_START);
        app_set_status_message(app, "Updated custom capture shortcut.");
    }
    gtk_widget_destroy(dlg);
}

static void on_about_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ScApp *app = (ScApp *)user_data;
    if (app->menu_popover) {
        gtk_popover_popdown(GTK_POPOVER(app->menu_popover));
    }

    GtkWidget *dlg = gtk_message_dialog_new_with_markup(
        GTK_WINDOW(app->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_INFO,
        GTK_BUTTONS_OK,
        "<b>SnipClip v%s (Native GTK 3 / C Binary)</b>\n"
        "Windows Snipping Tool clone for Debian-based Linux distributions.\n\n"
        "<b>GitHub Release Tag:</b> %s\n"
        "<b>Debian Package:</b> %s\n\n"
        "<b>Auto-Detected Display Server:</b> %s\n"
        "<b>Detection Source:</b> %s\n"
        "<b>Desktop Environment:</b> %s\n"
        "<b>Capture Backend:</b> %s\n"
        "<b>Clipboard Backend:</b> %s",
        SNIPCLIP_VERSION,
        SNIPCLIP_RELEASE_TAG,
        SNIPCLIP_DEB_FILENAME,
        app->session.protocol == SC_PROTO_WAYLAND
            ? "WAYLAND"
            : (app->session.protocol == SC_PROTO_X11 ? "X11" : "HEADLESS"),
        app->session.detection_source,
        app->session.desktop_environment,
        app->session.capture_driver,
        app->session.clipboard_driver
    );
    gtk_window_set_title(GTK_WINDOW(dlg), "About SnipClip & Display Diagnostics");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static gboolean on_main_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    (void)widget;
    ScApp *app = (ScApp *)user_data;

    guint kv = gdk_keyval_to_lower(event->keyval);
    GdkModifierType mods = event->state & gtk_accelerator_get_default_mod_mask();

    /* Escape cancels an active delayed-snip countdown, then exits Crop mode */
    if (event->keyval == GDK_KEY_Escape && mods == 0) {
        if (app->countdown_timer_id != 0) {
            cancel_countdown(app);
            app_set_status_message(app, "Delayed snip cancelled.");
            return TRUE;
        }
        if (sc_editor_is_crop_active(app->editor)) {
            sc_editor_cancel_crop(app->editor);
            return TRUE;
        }
        return FALSE;
    }

    /* PrintScreen / SysRq always triggers capture immediately */
    if (kv == GDK_KEY_Print || kv == GDK_KEY_Sys_Req || event->keyval == GDK_KEY_Print) {
        trigger_new_snip(app);
        return TRUE;
    }

    /* User-configurable custom capture shortcut (default Ctrl+Shift+S) */
    if (shortcut_matches(app->custom_keyval, app->custom_mods, kv, mods)) {
        trigger_new_snip(app);
        return TRUE;
    }

    if (mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        if (kv == GDK_KEY_z) {
            sc_editor_redo(app->editor);
            return TRUE;
        }
        if (kv == GDK_KEY_plus) {
            sc_editor_set_zoom(app->editor, sc_editor_get_zoom(app->editor) + 0.25);
            return TRUE;
        }
    }

    if (mods == GDK_CONTROL_MASK) {
        if (kv == GDK_KEY_n) {
            trigger_new_snip(app);
            return TRUE;
        }
        if (kv == GDK_KEY_c) {
            action_copy_clipboard(app);
            return TRUE;
        }
        if (kv == GDK_KEY_s) {
            action_save_file(app);
            return TRUE;
        }
        if (kv == GDK_KEY_o) {
            action_open_file(app);
            return TRUE;
        }
        if (kv == GDK_KEY_p) {
            action_pin_snip(app);
            return TRUE;
        }
        if (kv == GDK_KEY_z) {
            sc_editor_undo(app->editor);
            return TRUE;
        }
        if (kv == GDK_KEY_y) {
            sc_editor_redo(app->editor);
            return TRUE;
        }
        if (kv == GDK_KEY_plus || kv == GDK_KEY_equal) {
            sc_editor_set_zoom(app->editor, sc_editor_get_zoom(app->editor) + 0.25);
            return TRUE;
        }
        if (kv == GDK_KEY_minus) {
            sc_editor_set_zoom(app->editor, sc_editor_get_zoom(app->editor) - 0.25);
            return TRUE;
        }
        if (kv == GDK_KEY_0) {
            sc_editor_set_zoom(app->editor, 1.0);
            return TRUE;
        }
    }

    return FALSE;
}

static void on_window_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    ScApp *app = (ScApp *)user_data;
    if (app) {
        /* Never let a pending countdown / desktop-grab timer fire against a destroyed window */
        if (app->countdown_timer_id != 0) {
            g_source_remove(app->countdown_timer_id);
            app->countdown_timer_id = 0;
        }
        if (app->grab_timer_id != 0) {
            g_source_remove(app->grab_timer_id);
            app->grab_timer_id = 0;
        }
        if (app->record_timer_id != 0) {
            g_source_remove(app->record_timer_id);
            app->record_timer_id = 0;
        }
        if (app->record_watch_id != 0) {
            g_source_remove(app->record_watch_id);
            app->record_watch_id = 0;
        }
        if (app->record_pid != 0) {
            kill((pid_t)app->record_pid, SIGTERM);
            g_spawn_close_pid(app->record_pid);
            app->record_pid = 0;
        }
        while (app->pinned_windows) {
            ScPinWindow *pin = (ScPinWindow *)app->pinned_windows->data;
            app->pinned_windows = g_list_delete_link(app->pinned_windows, app->pinned_windows);
            sc_pin_window_destroy(pin);
        }
        if (app->tray_sni) {
            sc_tray_sni_free(app->tray_sni);
            app->tray_sni = NULL;
        }
        if (app->hotkey) {
            sc_global_hotkey_free(app->hotkey);
            app->hotkey = NULL;
        }
        app->new_btn = NULL;
        app->status_msg_lbl = NULL;
    }
    if (gtk_main_level() > 0) {
        gtk_main_quit();
    }
}

/* --background: closing the window keeps SnipClip resident for global hotkeys */
static gboolean on_window_delete(GtkWidget *widget, GdkEvent *event, gpointer user_data) {
    (void)event;
    ScApp *app = (ScApp *)user_data;
    if (app && app->background_mode) {
        if (app->countdown_timer_id != 0) {
            cancel_countdown(app);
        }
        gtk_widget_hide(widget);
        return TRUE;
    }
    return FALSE;
}

static void on_global_hotkey_activated(void *user_data) {
    trigger_new_snip((ScApp *)user_data);
}

static gboolean on_autostart_snip(gpointer user_data) {
    trigger_new_snip((ScApp *)user_data);
    return G_SOURCE_REMOVE;
}

static GtkWidget *make_popover_menu_btn(const char *label) {
    GtkWidget *btn = gtk_button_new_with_label(label);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "sc-menu-item");
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(btn));
    if (child) {
        gtk_widget_set_halign(child, GTK_ALIGN_START);
    }
    return btn;
}

static void hide_with_no_show_all(GtkWidget *w) {
    gtk_widget_show_all(w);
    gtk_widget_hide(w);
    gtk_widget_set_no_show_all(w, TRUE);
}

static void build_main_window(
    ScApp *app,
    const char *initial_image_path,
    bool autostart,
    bool present_window
) {
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, APP_CSS, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(css);

    app->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    app->editor = sc_editor_canvas_new(on_editor_state_changed, app);
    sc_overlay_set_color_copied_callback(on_overlay_color_copied, app);

    const char *proto_upper = app->session.protocol == SC_PROTO_WAYLAND
                                  ? "WAYLAND"
                                  : (app->session.protocol == SC_PROTO_X11 ? "X11" : "HEADLESS");
    char title[128];
    snprintf(title, sizeof(title), "SnipClip v%s \xe2\x80\x94 %s", SNIPCLIP_VERSION, proto_upper);
    gtk_window_set_title(GTK_WINDOW(app->window), title);
    gtk_window_set_icon_name(GTK_WINDOW(app->window), "snipclip");
    if (g_file_test("/usr/share/snipclip/snipclip.png", G_FILE_TEST_EXISTS)) {
        gtk_window_set_icon_from_file(GTK_WINDOW(app->window), "/usr/share/snipclip/snipclip.png", NULL);
    } else if (g_file_test("/usr/share/pixmaps/snipclip.png", G_FILE_TEST_EXISTS)) {
        gtk_window_set_icon_from_file(GTK_WINDOW(app->window), "/usr/share/pixmaps/snipclip.png", NULL);
    }

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(app->window), vbox);

    /* Row 1: Compact Microsoft Snipping Tool Top Bar */
    GtkWidget *cmd_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_style_context_add_class(gtk_widget_get_style_context(cmd_bar), "sc-cmd-bar");
    gtk_box_pack_start(GTK_BOX(vbox), cmd_bar, FALSE, FALSE, 0);

    app->new_btn = gtk_button_new_with_label("+ New");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->new_btn), "sc-primary-btn");
    gtk_widget_set_tooltip_text(app->new_btn, "Start a new snip or recording (PrintScreen, Custom Shortcut, or Ctrl+N)");
    g_signal_connect(app->new_btn, "clicked", G_CALLBACK(on_new_clicked), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->new_btn, FALSE, FALSE, 0);

    app->snip_mode_btn = gtk_button_new_with_label("Snip");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->snip_mode_btn), "sc-mode-pill");
    gtk_widget_set_tooltip_text(app->snip_mode_btn, "Screenshot snip mode");
    g_signal_connect(app->snip_mode_btn, "clicked", G_CALLBACK(on_snip_mode_btn_clicked), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->snip_mode_btn, FALSE, FALSE, 0);

    app->record_mode_btn = gtk_button_new_with_label("Rec");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->record_mode_btn), "sc-mode-pill");
    gtk_widget_set_tooltip_text(app->record_mode_btn, "Screen recording mode (.mp4 / .webm / .gif)");
    g_signal_connect(app->record_mode_btn, "clicked", G_CALLBACK(on_record_mode_btn_clicked), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->record_mode_btn, FALSE, FALSE, 0);

    app->mode_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->mode_combo), "rectangle", "Rectangle");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->mode_combo), "window", "Window");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->mode_combo), "fullscreen", "Fullscreen");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->mode_combo), "freeform", "Freeform");
    gtk_widget_set_tooltip_text(app->mode_combo, "Snipping mode");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(app->mode_combo), sc_snip_mode_to_string(app->snip_mode));
    g_signal_connect(app->mode_combo, "changed", G_CALLBACK(on_mode_changed), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->mode_combo, FALSE, FALSE, 0);

    app->delay_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->delay_combo), "0", "No delay");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->delay_combo), "3", "3s");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->delay_combo), "5", "5s");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->delay_combo), "10", "10s");
    gtk_widget_set_tooltip_text(app->delay_combo, "Delay before capture");
    char delay_id[16];
    snprintf(delay_id, sizeof(delay_id), "%d", app->delay_seconds);
    if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(app->delay_combo), delay_id)) {
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(app->delay_combo), "0");
    }
    g_signal_connect(app->delay_combo, "changed", G_CALLBACK(on_delay_changed), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->delay_combo, FALSE, FALSE, 0);

    app->record_format_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->record_format_combo), "mp4", "MP4");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->record_format_combo), "webm", "WebM");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->record_format_combo), "gif", "GIF");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(app->record_format_combo), "mp4");
    gtk_widget_set_tooltip_text(app->record_format_combo, "Recording format");
    g_signal_connect(app->record_format_combo, "changed", G_CALLBACK(on_record_format_changed), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->record_format_combo, FALSE, FALSE, 0);
    hide_with_no_show_all(app->record_format_combo);

    app->record_timer_lbl = gtk_label_new("00:00");
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->record_timer_lbl, FALSE, FALSE, 3);
    hide_with_no_show_all(app->record_timer_lbl);

    app->record_stop_btn = gtk_button_new_with_label("Stop & Save");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->record_stop_btn), "sc-stop-btn");
    g_signal_connect(app->record_stop_btn, "clicked", G_CALLBACK(on_record_stop_clicked), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->record_stop_btn, FALSE, FALSE, 0);
    hide_with_no_show_all(app->record_stop_btn);

    /* Expanding spacer */
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(cmd_bar), spacer, TRUE, TRUE, 0);

    /* Editor-only quick actions: Undo, Redo | Copy, Save */
    app->editor_actions_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->editor_actions_box, FALSE, FALSE, 0);

    app->undo_btn = gtk_button_new_with_label("Undo");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->undo_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->undo_btn, "Undo annotation (Ctrl+Z)");
    gtk_widget_set_sensitive(app->undo_btn, FALSE);
    g_signal_connect(app->undo_btn, "clicked", G_CALLBACK(on_undo_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->editor_actions_box), app->undo_btn, FALSE, FALSE, 0);

    app->redo_btn = gtk_button_new_with_label("Redo");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->redo_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->redo_btn, "Redo annotation (Ctrl+Y)");
    gtk_widget_set_sensitive(app->redo_btn, FALSE);
    g_signal_connect(app->redo_btn, "clicked", G_CALLBACK(on_redo_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->editor_actions_box), app->redo_btn, FALSE, FALSE, 0);

    gtk_box_pack_start(
        GTK_BOX(app->editor_actions_box),
        gtk_separator_new(GTK_ORIENTATION_VERTICAL),
        FALSE,
        FALSE,
        1
    );

    GtkWidget *copy_btn = gtk_button_new_with_label("Copy");
    gtk_style_context_add_class(gtk_widget_get_style_context(copy_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(copy_btn, "Copy snip to clipboard (Ctrl+C)");
    g_signal_connect(copy_btn, "clicked", G_CALLBACK(on_copy_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->editor_actions_box), copy_btn, FALSE, FALSE, 0);

    GtkWidget *save_btn = gtk_button_new_with_label("Save");
    gtk_style_context_add_class(gtk_widget_get_style_context(save_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(save_btn, "Save snip as PNG/JPEG (Ctrl+S)");
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->editor_actions_box), save_btn, FALSE, FALSE, 0);

    hide_with_no_show_all(app->editor_actions_box);

    /* Launcher-mode right-side compact actions: Open (hidden in editor mode) & Overflow Menu */
    app->open_btn = gtk_button_new_with_label("Open");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->open_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->open_btn, "Open image file (Ctrl+O)");
    g_signal_connect(app->open_btn, "clicked", G_CALLBACK(on_open_clicked), app);
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->open_btn, FALSE, FALSE, 0);

    app->menu_btn = gtk_menu_button_new();
    gtk_button_set_label(GTK_BUTTON(app->menu_btn), "\xe2\x8b\xaf");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->menu_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->menu_btn, "Settings, shortcut & display diagnostics");
    gtk_box_pack_start(GTK_BOX(cmd_bar), app->menu_btn, FALSE, FALSE, 0);

    app->menu_popover = gtk_popover_new(app->menu_btn);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(app->menu_btn), app->menu_popover);

    GtkWidget *menu_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_container_set_border_width(GTK_CONTAINER(menu_box), 6);
    gtk_container_add(GTK_CONTAINER(app->menu_popover), menu_box);

    GtkWidget *open_menu_btn = make_popover_menu_btn("Open Image... (Ctrl+O)");
    g_signal_connect(open_menu_btn, "clicked", G_CALLBACK(on_open_menu_clicked), app);
    gtk_box_pack_start(GTK_BOX(menu_box), open_menu_btn, FALSE, FALSE, 0);

    char sc_txt[96];
    snprintf(sc_txt, sizeof(sc_txt), "Shortcut: %s...", app->custom_shortcut_label);
    app->shortcut_btn = make_popover_menu_btn(sc_txt);
    g_signal_connect(app->shortcut_btn, "clicked", G_CALLBACK(on_shortcut_btn_clicked), app);
    gtk_box_pack_start(GTK_BOX(menu_box), app->shortcut_btn, FALSE, FALSE, 0);

    app->clear_snip_btn = make_popover_menu_btn("Close Current Snip");
    gtk_widget_set_sensitive(app->clear_snip_btn, FALSE);
    g_signal_connect(app->clear_snip_btn, "clicked", G_CALLBACK(on_clear_snip_clicked), app);
    gtk_box_pack_start(GTK_BOX(menu_box), app->clear_snip_btn, FALSE, FALSE, 0);

    app->autostart_check = gtk_check_button_new_with_label("Start in background at login");
    char autostart_path[4096];
    if (sc_autostart_default_path(autostart_path, sizeof(autostart_path))) {
        gtk_toggle_button_set_active(
            GTK_TOGGLE_BUTTON(app->autostart_check),
            sc_autostart_is_enabled(autostart_path)
        );
    }
    g_signal_connect(app->autostart_check, "toggled", G_CALLBACK(on_autostart_toggled), app);
    gtk_box_pack_start(GTK_BOX(menu_box), app->autostart_check, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(menu_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);

    char badge_txt[96];
    snprintf(badge_txt, sizeof(badge_txt), "Display & Version (%s \xc2\xb7 v%s)", proto_upper, SNIPCLIP_VERSION);
    GtkWidget *about_btn = make_popover_menu_btn(badge_txt);
    g_signal_connect(about_btn, "clicked", G_CALLBACK(on_about_clicked), app);
    gtk_box_pack_start(GTK_BOX(menu_box), about_btn, FALSE, FALSE, 0);

    GtkWidget *quit_btn = make_popover_menu_btn("Quit SnipClip");
    g_signal_connect(quit_btn, "clicked", G_CALLBACK(on_quit_clicked), app);
    gtk_box_pack_start(GTK_BOX(menu_box), quit_btn, FALSE, FALSE, 0);
    gtk_widget_show_all(menu_box);

    /* Row 2: Horizontally Scrollable Annotation Strip (editor mode only) */
    app->annot_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(app->annot_scroll),
        GTK_POLICY_AUTOMATIC,
        GTK_POLICY_NEVER
    );
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(app->annot_scroll), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->annot_scroll), "sc-annot-bar");

    GtkWidget *annot_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    const struct { ScToolKind kind; const char *label; } tools[] = {
        { SC_TOOL_PEN, "Pen" },
        { SC_TOOL_HIGHLIGHTER, "Highlight" },
        { SC_TOOL_ERASER, "Eraser" },
        { SC_TOOL_RECT, "Rect" },
        { SC_TOOL_ELLIPSE, "Ellipse" },
        { SC_TOOL_LINE, "Line" },
        { SC_TOOL_ARROW, "Arrow" },
        { SC_TOOL_TEXT, "Text" },
        { SC_TOOL_STEP, "Step" },
        { SC_TOOL_REDACT, "Redact" },
        { SC_TOOL_PIXELATE, "Blur" },
        { SC_TOOL_CROP, "Crop" }
    };
    for (size_t i = 0; i < sizeof(tools) / sizeof(tools[0]); ++i) {
        GtkWidget *b = gtk_button_new_with_label(tools[i].label);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "sc-tool-btn");
        g_object_set_data(G_OBJECT(b), "sc-tool", GINT_TO_POINTER((int)tools[i].kind));
        g_signal_connect(b, "clicked", G_CALLBACK(on_tool_clicked), app);
        gtk_box_pack_start(GTK_BOX(annot_bar), b, FALSE, FALSE, 0);
        app->tool_btns[tools[i].kind] = b;
    }

    gtk_box_pack_start(GTK_BOX(annot_bar), gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE, FALSE, 3);

    app->ruler_toggle = gtk_toggle_button_new_with_label("Ruler");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->ruler_toggle), "sc-tool-btn");
    g_signal_connect(app->ruler_toggle, "toggled", G_CALLBACK(on_ruler_toggled), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->ruler_toggle, FALSE, FALSE, 0);

    GdkRGBA init_col;
    gdk_rgba_parse(&init_col, "#ef4444");
    app->color_btn = gtk_color_button_new_with_rgba(&init_col);
    gtk_widget_set_tooltip_text(app->color_btn, "Select ink / shape color");
    g_signal_connect(app->color_btn, "color-set", G_CALLBACK(on_color_set), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->color_btn, FALSE, FALSE, 0);

    app->width_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 1.0, 16.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(app->width_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(app->width_scale), 3.0);
    gtk_widget_set_size_request(app->width_scale, 60, -1);
    gtk_widget_set_tooltip_text(app->width_scale, "Stroke thickness");
    g_signal_connect(app->width_scale, "value-changed", G_CALLBACK(on_width_changed), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->width_scale, FALSE, FALSE, 0);

    GtkWidget *clear_btn = gtk_button_new_with_label("Clear Ink");
    gtk_style_context_add_class(gtk_widget_get_style_context(clear_btn), "sc-tool-btn");
    g_signal_connect(clear_btn, "clicked", G_CALLBACK(on_clear_clicked), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), clear_btn, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(annot_bar), gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE, FALSE, 3);

    app->text_actions_btn = gtk_menu_button_new();
    gtk_button_set_label(GTK_BUTTON(app->text_actions_btn), "Text Actions");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->text_actions_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->text_actions_btn, "Offline OCR text extraction & auto-redaction");
    app->text_actions_popover = gtk_popover_new(app->text_actions_btn);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(app->text_actions_btn), app->text_actions_popover);
    GtkWidget *ta_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_container_set_border_width(GTK_CONTAINER(ta_box), 6);
    GtkWidget *copy_all_ocr_btn = make_popover_menu_btn("Copy All Text");
    g_signal_connect(copy_all_ocr_btn, "clicked", G_CALLBACK(on_ocr_copy_all_clicked), app);
    gtk_box_pack_start(GTK_BOX(ta_box), copy_all_ocr_btn, FALSE, FALSE, 0);
    GtkWidget *redact_ocr_btn = make_popover_menu_btn("Auto-Redact Sensitive Text");
    g_signal_connect(redact_ocr_btn, "clicked", G_CALLBACK(on_ocr_auto_redact_clicked), app);
    gtk_box_pack_start(GTK_BOX(ta_box), redact_ocr_btn, FALSE, FALSE, 0);
    gtk_widget_show_all(ta_box);
    gtk_container_add(GTK_CONTAINER(app->text_actions_popover), ta_box);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->text_actions_btn, FALSE, FALSE, 0);

    app->scan_qr_btn = gtk_button_new_with_label("Scan QR");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->scan_qr_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->scan_qr_btn, "Scan QR code in snip");
    g_signal_connect(app->scan_qr_btn, "clicked", G_CALLBACK(on_scan_qr_clicked), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->scan_qr_btn, FALSE, FALSE, 0);

    app->beautify_btn = gtk_toggle_button_new_with_label("Beautify");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->beautify_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->beautify_btn, "Toggle padded rounded frame with drop shadow");
    g_signal_connect(app->beautify_btn, "toggled", G_CALLBACK(on_beautify_toggled), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->beautify_btn, FALSE, FALSE, 0);

    app->beautify_style_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->beautify_style_combo), "ocean", "Ocean");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->beautify_style_combo), "sunset", "Sunset");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->beautify_style_combo), "slate", "Slate");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app->beautify_style_combo), "mint", "Mint");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(app->beautify_style_combo), "ocean");
    gtk_widget_set_sensitive(app->beautify_style_combo, FALSE);
    g_signal_connect(app->beautify_style_combo, "changed", G_CALLBACK(on_beautify_style_changed), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->beautify_style_combo, FALSE, FALSE, 0);

    app->pin_btn = gtk_button_new_with_label("Pin");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->pin_btn), "sc-tool-btn");
    gtk_widget_set_tooltip_text(app->pin_btn, "Pin snip always-on-top (Ctrl+P)");
    g_signal_connect(app->pin_btn, "clicked", G_CALLBACK(on_pin_clicked), app);
    gtk_box_pack_start(GTK_BOX(annot_bar), app->pin_btn, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(app->annot_scroll), annot_bar);
    GtkWidget *annot_vp = gtk_bin_get_child(GTK_BIN(app->annot_scroll));
    if (GTK_IS_VIEWPORT(annot_vp)) {
        gtk_viewport_set_shadow_type(GTK_VIEWPORT(annot_vp), GTK_SHADOW_NONE);
    }
    gtk_box_pack_start(GTK_BOX(vbox), app->annot_scroll, FALSE, FALSE, 0);
    hide_with_no_show_all(app->annot_scroll);

    /* Row 3: Interactive Crop Banner */
    app->crop_banner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->crop_banner), "sc-crop-bar");
    GtkWidget *crop_lbl = gtk_label_new("Drag on the canvas to adjust the crop region.");
    gtk_label_set_ellipsize(GTK_LABEL(crop_lbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(crop_lbl), 0.0f);
    gtk_box_pack_start(GTK_BOX(app->crop_banner), crop_lbl, TRUE, TRUE, 0);

    GtkWidget *apply_crop_btn = gtk_button_new_with_label("Apply Crop");
    gtk_style_context_add_class(gtk_widget_get_style_context(apply_crop_btn), "sc-primary-btn");
    g_signal_connect(apply_crop_btn, "clicked", G_CALLBACK(on_apply_crop_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->crop_banner), apply_crop_btn, FALSE, FALSE, 0);

    GtkWidget *cancel_crop_btn = gtk_button_new_with_label("Cancel");
    gtk_style_context_add_class(gtk_widget_get_style_context(cancel_crop_btn), "sc-tool-btn");
    g_signal_connect(cancel_crop_btn, "clicked", G_CALLBACK(on_cancel_crop_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->crop_banner), cancel_crop_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), app->crop_banner, FALSE, FALSE, 0);
    hide_with_no_show_all(app->crop_banner);

    /* Row 4: Scrollable Editor Canvas */
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), sc_editor_canvas_widget(app->editor));
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);

    /* Row 5: Bottom Status Bar (editor mode only) */
    app->status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->status_bar), "sc-status-bar");
    char sess_summary[512];
    snprintf(
        sess_summary,
        sizeof(sess_summary),
        "%s (%s) \xc2\xb7 %s",
        proto_upper,
        app->session.detection_source,
        app->session.desktop_environment
    );
    app->status_session_lbl = gtk_label_new(sess_summary);
    gtk_label_set_ellipsize(GTK_LABEL(app->status_session_lbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(app->status_session_lbl), 0.0f);
    gtk_box_pack_start(GTK_BOX(app->status_bar), app->status_session_lbl, TRUE, TRUE, 0);

    app->status_msg_lbl = gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(app->status_msg_lbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(app->status_msg_lbl), 0.0f);
    gtk_box_pack_start(GTK_BOX(app->status_bar), app->status_msg_lbl, TRUE, TRUE, 0);

    app->status_dims_lbl = gtk_label_new("No snip loaded");
    gtk_box_pack_end(GTK_BOX(app->status_bar), app->status_dims_lbl, FALSE, FALSE, 0);

    app->status_zoom_lbl = gtk_label_new("100%");
    gtk_box_pack_end(GTK_BOX(app->status_bar), app->status_zoom_lbl, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(vbox), app->status_bar, FALSE, FALSE, 0);
    hide_with_no_show_all(app->status_bar);

    g_signal_connect(app->window, "destroy", G_CALLBACK(on_window_destroy), app);
    g_signal_connect(app->window, "delete-event", G_CALLBACK(on_window_delete), app);
    g_signal_connect(app->window, "key-press-event", G_CALLBACK(on_main_key_press), app);

    /* Make permanent layout children visible without overriding no_show_all subtrees */
    gtk_widget_show_all(vbox);

    if (initial_image_path && initial_image_path[0] != '\0') {
        GError *err = NULL;
        GdkPixbuf *loaded = gdk_pixbuf_new_from_file(initial_image_path, &err);
        if (loaded) {
            sc_editor_set_pixbuf(app->editor, loaded);
            g_object_unref(loaded);
        } else {
            /* Unreadable / corrupt CLI image: report on stderr and continue with the launcher */
            fprintf(
                stderr,
                "SnipClip Warning: unable to open image '%s': %s\n",
                initial_image_path,
                err && err->message ? err->message : "unsupported or unreadable file"
            );
        }
        if (err) g_error_free(err);
    }

    int iw = 0, ih = 0;
    if (sc_editor_has_image(app->editor)) {
        sc_editor_get_dimensions(app->editor, &iw, &ih);
    }
    int ww = 0, wh = 0;
    query_monitor_workarea(app->window, &ww, &wh);
    int init_w = SC_LAUNCHER_WIDTH;
    int init_h = SC_LAUNCHER_HEIGHT;
    sc_compute_window_size(iw, ih, ww, wh, &init_w, &init_h);
    gtk_window_set_default_size(GTK_WINDOW(app->window), init_w, init_h);
    gtk_window_set_position(GTK_WINDOW(app->window), GTK_WIN_POS_CENTER);

    app_sync_tool_buttons(app);
    app_sync_record_controls(app);
    app_sync_window_mode(app, false);

    if (!present_window) {
        if (autostart) {
            g_idle_add(on_autostart_snip, app);
        }
        return;
    }

    if (autostart) {
        if (app->delay_seconds > 0) {
            app_present_window(app);
        }
        g_idle_add(on_autostart_snip, app);
    } else {
        app_present_window(app);
    }
}

static void print_help(void) {
    printf(
        "usage: snipclip [options] [image_file]\n\n"
        "Native GTK 3 Windows Snipping Tool clone for Debian-based Linux (X11 & Wayland).\n\n"
        "options:\n"
        "  -h, --help             Show this help message and exit\n"
        "  -v, --version          Print SnipClip version matching the GitHub .deb release\n"
        "  --detect-display       Print auto-detected X11 or Wayland display details as JSON\n"
        "  --print-ui-metrics     Print launcher and editor GTK window size metrics as JSON\n"
        "  -m, --mode MODE        Initial snip mode: rectangle, window, fullscreen, freeform\n"
        "  -d, --delay SECONDS    Delay before capture: 0, 3, 5, or 10\n"
        "  --capture-now          Immediately begin capture on launch\n"
        "  --shortcut KEYS        Custom capture shortcut alongside PrintScreen (default: Ctrl+Shift+S)\n"
        "  --background           Start resident without showing the window; PrintScreen and the\n"
        "                         custom shortcut trigger snips via global desktop hotkeys\n"
        "                         (X11 XGrabKey / Wayland org.freedesktop.portal.GlobalShortcuts)\n\n"
        "Preferences (mode, delay, shortcut) persist in $XDG_CONFIG_HOME/snipclip/config.ini\n"
        "(default ~/.config/snipclip/config.ini); command-line flags override them for one run.\n"
    );
}

/* Zero-monitor compositors (nested / sandboxed Wayland sessions) make GTK spam
 * "gdk_monitor_get_scale_factor: assertion 'GDK_IS_MONITOR (monitor)' failed" while measuring
 * widgets. Drop only that known-benign message and forward everything else unchanged. */
static void quiet_monitorless_gdk_log(const gchar *domain, GLogLevelFlags level, const gchar *message, gpointer ud) {
    if (message && strstr(message, "gdk_monitor_get_scale_factor") != NULL) {
        return;
    }
    g_log_default_handler(domain, level, message, ud);
}

int main(int argc, char **argv) {
    g_set_prgname("snipclip");
    g_set_application_name("SnipClip");

    /* Persisted preferences load BEFORE CLI parsing so explicit flags override them for this run */
    ScConfig disk_config;
    sc_config_init_defaults(&disk_config);
    char config_path[4096] = "";
    bool have_config_path = sc_config_default_path(config_path, sizeof(config_path));
    if (have_config_path) {
        (void)sc_config_load(config_path, &disk_config);
    }

    ScSnipMode init_mode = disk_config.snip_mode;
    int init_delay = disk_config.delay_seconds;
    bool autostart_snip = false;
    bool want_version = false;
    bool want_help = false;
    bool want_detect_json = false;
    bool want_ui_metrics = false;
    bool want_background = false;
    char shortcut_spec[64];
    snprintf(shortcut_spec, sizeof(shortcut_spec), "%s", disk_config.custom_shortcut);
    char initial_image[1024] = "";

    /* Resilient parser: supports optional CLI flags while ignoring unknown desktop-launcher flags */
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!arg || !*arg) continue;

        if (strcmp(arg, "-v") == 0 || strcmp(arg, "--version") == 0) {
            want_version = true;
        } else if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            want_help = true;
        } else if (strcmp(arg, "--detect-display") == 0) {
            want_detect_json = true;
        } else if (strcmp(arg, "--print-ui-metrics") == 0) {
            want_ui_metrics = true;
        } else if (strcmp(arg, "--capture-now") == 0) {
            autostart_snip = true;
        } else if (strcmp(arg, "--background") == 0) {
            want_background = true;
        } else if ((strcmp(arg, "-m") == 0 || strcmp(arg, "--mode") == 0) && i + 1 < argc) {
            sc_snip_mode_from_string(argv[++i], &init_mode);
        } else if (strncmp(arg, "--mode=", 7) == 0) {
            sc_snip_mode_from_string(arg + 7, &init_mode);
        } else if ((strcmp(arg, "-d") == 0 || strcmp(arg, "--delay") == 0) && i + 1 < argc) {
            int d = atoi(argv[++i]);
            if (sc_config_is_valid_delay(d)) init_delay = d;
        } else if (strncmp(arg, "--delay=", 8) == 0) {
            int d = atoi(arg + 8);
            if (sc_config_is_valid_delay(d)) init_delay = d;
        } else if (strcmp(arg, "--shortcut") == 0 && i + 1 < argc) {
            snprintf(shortcut_spec, sizeof(shortcut_spec), "%s", argv[++i]);
        } else if (strncmp(arg, "--shortcut=", 11) == 0) {
            snprintf(shortcut_spec, sizeof(shortcut_spec), "%s", arg + 11);
        } else if (arg[0] != '-') {
            if (initial_image[0] == '\0') {
                sc_normalize_launcher_path(arg, initial_image, sizeof(initial_image));
            }
        }
    }

    if (want_help) {
        print_help();
        return 0;
    }
    if (want_version) {
        printf(
            "SnipClip %s (%s, release %s)\n",
            SNIPCLIP_VERSION,
            SNIPCLIP_DEB_FILENAME,
            SNIPCLIP_RELEASE_TAG
        );
        return 0;
    }

    /* Auto-detect Wayland vs. X11 automatically on startup (zero CLI required) */
    ScDisplaySession session = sc_detect_display_session();
    if (want_detect_json) {
        char json_buf[4096];
        sc_format_display_session_json(&session, json_buf, sizeof(json_buf));
        fputs(json_buf, stdout);
        return 0;
    }

    sc_bootstrap_display_env(&session);

    if (!gtk_init_check(&argc, &argv)) {
        fprintf(
            stderr,
            "SnipClip Error: Unable to connect to an active Wayland or X11 display server.\n"
        );
        return 1;
    }

    GdkDisplay *disp = gdk_display_get_default();
    if (disp) {
        sc_reconcile_with_gdk_backend_name(&session, G_OBJECT_TYPE_NAME(disp));
        if (gdk_display_get_n_monitors(disp) == 0) {
            g_log_set_handler("Gdk", G_LOG_LEVEL_CRITICAL, quiet_monitorless_gdk_log, NULL);
        }
    }

    ScApp app;
    memset(&app, 0, sizeof(app));
    app.session = session;
    app.snip_mode = init_mode;
    app.delay_seconds = init_delay;
    app.background_mode = want_background && !want_ui_metrics;
    app.config = disk_config;
    app.have_config_path = have_config_path;
    if (have_config_path) {
        snprintf(app.config_path, sizeof(app.config_path), "%s", config_path);
    }

    bool shortcut_ok = parse_shortcut_accelerator(
        shortcut_spec,
        &app.custom_keyval,
        &app.custom_mods,
        app.custom_shortcut_label,
        sizeof(app.custom_shortcut_label)
    );
    if (shortcut_ok && is_reserved_editor_chord(app.custom_keyval, app.custom_mods)) {
        fprintf(
            stderr,
            "SnipClip Warning: shortcut '%s' is reserved for editor actions; using Ctrl+Shift+S.\n",
            shortcut_spec
        );
        shortcut_ok = false;
    }
    if (!shortcut_ok) {
        parse_shortcut_accelerator(
            SC_CONFIG_DEFAULT_SHORTCUT,
            &app.custom_keyval,
            &app.custom_mods,
            app.custom_shortcut_label,
            sizeof(app.custom_shortcut_label)
        );
    }

    if (want_ui_metrics) {
        /* Never registers global hotkeys or portal sessions: metrics stay instant and quiet */
        build_main_window(&app, "", false, false);
        int def_w = 0, def_h = 0;
        gtk_window_get_default_size(GTK_WINDOW(app.window), &def_w, &def_h);

        int launcher_min_w = 0, launcher_nat_w = 0;
        int launcher_min_h = 0, launcher_nat_h = 0;
        gtk_widget_get_preferred_width(app.window, &launcher_min_w, &launcher_nat_w);
        gtk_widget_get_preferred_height(app.window, &launcher_min_h, &launcher_nat_h);
        (void)launcher_min_h;
        (void)launcher_nat_h;

        GdkPixbuf *dummy = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 640, 400);
        sc_editor_set_pixbuf(app.editor, dummy);
        g_object_unref(dummy);
        app_sync_window_mode(&app, true);

        int editor_min_w = 0, editor_nat_w = 0;
        gtk_widget_get_preferred_width(app.window, &editor_min_w, &editor_nat_w);

        printf(
            "{\"launcher_default_w\":%d,\"launcher_default_h\":%d,\"launcher_min_w\":%d,\"launcher_nat_w\":%d,\"editor_min_w\":%d}\n",
            def_w,
            def_h,
            launcher_min_w,
            launcher_nat_w,
            editor_min_w
        );
        fflush(stdout);

        gtk_widget_destroy(app.window);
        sc_editor_canvas_free(app.editor);
        return 0;
    }

    build_main_window(&app, initial_image, autostart_snip, !app.background_mode);

    /* System-wide PrintScreen + custom shortcut (non-blocking; silent when unsupported) */
    app.hotkey = sc_global_hotkey_new(&app.session, on_global_hotkey_activated, &app);
    if (app.hotkey) {
        sc_global_hotkey_bind(app.hotkey, app.custom_keyval, app.custom_mods);
    }

    if (app.background_mode) {
        ScTrayCallbacks tray_cbs = {
            on_tray_new_snip,
            on_tray_open_window,
            on_tray_quit
        };
        app.tray_sni = sc_tray_sni_new(&tray_cbs, &app);
    }

    gtk_main();

    if (app.tray_sni) {
        sc_tray_sni_free(app.tray_sni);
        app.tray_sni = NULL;
    }
    if (app.hotkey) {
        sc_global_hotkey_free(app.hotkey);
        app.hotkey = NULL;
    }
    sc_editor_canvas_free(app.editor);
    return 0;
}
