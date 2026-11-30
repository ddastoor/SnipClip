#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "autostart.h"
#include "config_store.h"
#include "display_detect.h"
#include "geometry.h"
#include "ocr_redact.h"
#include "recorder.h"
#include "snipclip_version.h"

typedef struct {
    const char *xdg_session_type;
    const char *wayland_display;
    const char *display;
    const char *desktop;
    bool has_gdbus;
    bool has_grim;
    bool has_spectacle;
    bool has_gnome_screenshot;
    bool has_wl_copy;
    bool has_xclip;
    bool has_xsel;
} MockEnv;

static const char *mock_getenv(const char *name, void *ud) {
    const MockEnv *m = (const MockEnv *)ud;
    if (strcmp(name, "XDG_SESSION_TYPE") == 0) return m->xdg_session_type;
    if (strcmp(name, "WAYLAND_DISPLAY") == 0) return m->wayland_display;
    if (strcmp(name, "DISPLAY") == 0) return m->display;
    if (strcmp(name, "XDG_CURRENT_DESKTOP") == 0) return m->desktop;
    return NULL;
}

static bool mock_has_bin(const char *bin, void *ud) {
    const MockEnv *m = (const MockEnv *)ud;
    if (strcmp(bin, "gdbus") == 0 || strcmp(bin, "dbus-daemon") == 0) return m->has_gdbus;
    if (strcmp(bin, "grim") == 0) return m->has_grim;
    if (strcmp(bin, "spectacle") == 0) return m->has_spectacle;
    if (strcmp(bin, "gnome-screenshot") == 0) return m->has_gnome_screenshot;
    if (strcmp(bin, "wl-copy") == 0) return m->has_wl_copy;
    if (strcmp(bin, "xclip") == 0) return m->has_xclip;
    if (strcmp(bin, "xsel") == 0) return m->has_xsel;
    return false;
}

static ScDisplaySession detect_wayland_with(MockEnv *env) {
    env->xdg_session_type = "wayland";
    if (!env->wayland_display) env->wayland_display = "wayland-0";
    return sc_detect_display_session_custom(mock_getenv, mock_has_bin, NULL, NULL, NULL, env);
}

static void test_wayland_driver_priority_and_json(void) {
    /* wlroots desktop + grim -> grim first, even when the portal (gdbus) is available */
    MockEnv sway = { .desktop = "sway", .has_gdbus = true, .has_grim = true };
    ScDisplaySession s_sway = detect_wayland_with(&sway);
    assert(strcmp(s_sway.capture_driver, "grim (wlroots Wayland)") == 0);
    ScWaylandCaptureStep plan[SC_WL_CAPTURE_MAX_STEPS];
    size_t n = sc_wayland_capture_plan("sway", mock_has_bin, &sway, plan, SC_WL_CAPTURE_MAX_STEPS);
    assert(n == 3 && plan[0] == SC_WL_CAPTURE_GRIM && plan[1] == SC_WL_CAPTURE_PORTAL &&
           plan[2] == SC_WL_CAPTURE_GDK_ROOT);

    /* Case-insensitive substring matching (Hyprland, river, Wayfire) */
    assert(sc_desktop_is_wlroots("Hyprland"));
    assert(sc_desktop_is_wlroots("RIVER"));
    assert(sc_desktop_is_wlroots("wayfire:wlroots"));
    assert(!sc_desktop_is_wlroots("ubuntu:GNOME"));
    assert(!sc_desktop_is_wlroots(NULL));
    MockEnv hypr = { .desktop = "Hyprland", .has_gdbus = true, .has_grim = true };
    ScDisplaySession s_hypr = detect_wayland_with(&hypr);
    assert(strcmp(s_hypr.capture_driver, "grim (wlroots Wayland)") == 0);

    /* wlroots desktop WITHOUT grim -> portal */
    MockEnv sway_nogrim = { .desktop = "sway", .has_gdbus = true };
    ScDisplaySession s_sng = detect_wayland_with(&sway_nogrim);
    assert(strcmp(s_sng.capture_driver, "Native GDBus XDG Portal (org.freedesktop.portal.Screenshot)") == 0);

    /* GNOME + dbus + grim -> portal first, then grim -> spectacle -> gnome-screenshot -> GDK root */
    MockEnv gnome = { .desktop = "ubuntu:GNOME", .has_gdbus = true, .has_grim = true,
                      .has_spectacle = true, .has_gnome_screenshot = true };
    ScDisplaySession s_gnome = detect_wayland_with(&gnome);
    assert(strcmp(s_gnome.capture_driver, "Native GDBus XDG Portal (org.freedesktop.portal.Screenshot)") == 0);
    n = sc_wayland_capture_plan("ubuntu:GNOME", mock_has_bin, &gnome, plan, SC_WL_CAPTURE_MAX_STEPS);
    assert(n == 5);
    assert(plan[0] == SC_WL_CAPTURE_PORTAL && plan[1] == SC_WL_CAPTURE_GRIM &&
           plan[2] == SC_WL_CAPTURE_SPECTACLE && plan[3] == SC_WL_CAPTURE_GNOME_SCREENSHOT &&
           plan[4] == SC_WL_CAPTURE_GDK_ROOT);

    /* No dbus tooling: grim -> spectacle -> gnome-screenshot -> portal/GDK fallback */
    MockEnv kde_nodbus = { .desktop = "KDE", .has_grim = true, .has_spectacle = true };
    ScDisplaySession s_kn = detect_wayland_with(&kde_nodbus);
    assert(strcmp(s_kn.capture_driver, "grim (wlroots Wayland)") == 0);
    n = sc_wayland_capture_plan("KDE", mock_has_bin, &kde_nodbus, plan, SC_WL_CAPTURE_MAX_STEPS);
    assert(n == 4 && plan[0] == SC_WL_CAPTURE_GRIM && plan[1] == SC_WL_CAPTURE_SPECTACLE &&
           plan[2] == SC_WL_CAPTURE_PORTAL && plan[3] == SC_WL_CAPTURE_GDK_ROOT);
    MockEnv kde_spec = { .desktop = "KDE", .has_spectacle = true };
    assert(strcmp(detect_wayland_with(&kde_spec).capture_driver, "spectacle (KDE Wayland)") == 0);
    MockEnv gshot = { .desktop = "GNOME", .has_gnome_screenshot = true };
    assert(strcmp(detect_wayland_with(&gshot).capture_driver, "gnome-screenshot") == 0);
    MockEnv bare = { .desktop = "GNOME" };
    assert(strcmp(detect_wayland_with(&bare).capture_driver, "Native GDBus Portal / GDK Fallback") == 0);
    n = sc_wayland_capture_plan("GNOME", mock_has_bin, &bare, plan, SC_WL_CAPTURE_MAX_STEPS);
    assert(n == 2 && plan[0] == SC_WL_CAPTURE_PORTAL && plan[1] == SC_WL_CAPTURE_GDK_ROOT);

    /* xsel alone no longer claims PNG clipboard persistence */
    MockEnv x11_xsel = { .xdg_session_type = "x11", .display = ":0", .desktop = "XFCE", .has_xsel = true };
    ScDisplaySession s_xsel = sc_detect_display_session_custom(mock_getenv, mock_has_bin, NULL, NULL, NULL, &x11_xsel);
    assert(strcmp(s_xsel.clipboard_driver, "GtkClipboard (X11)") == 0);
    assert(strstr(s_xsel.clipboard_driver, "xsel") == NULL);

    /* JSON escaping of display names incl. quotes, backslashes and control characters */
    ScDisplaySession js = s_gnome;
    snprintf(js.wayland_display, sizeof(js.wayland_display), "%s", "wl\"0\\\n");
    snprintf(js.x11_display, sizeof(js.x11_display), "%s", ":0\x01");
    char json[4096];
    int len = sc_format_display_session_json(&js, json, sizeof(json));
    assert(len > 0 && (size_t)len < sizeof(json));
    assert(strstr(json, "\"wayland_display\": \"wl\\\"0\\\\\\u000a\"") != NULL);
    assert(strstr(json, "\"x11_display\": \":0\\u0001\"") != NULL);
    for (const char *p = json; *p; ++p) {
        assert(*p == '\n' || (unsigned char)*p >= 0x20);
    }
}

static void test_display_detection_cascade(void) {
    /* 1. Explicit Wayland session with KDE Plasma */
    MockEnv kde_wl = {
        .xdg_session_type = "  Wayland \n",
        .wayland_display = "wayland-0",
        .display = ":1",
        .desktop = "KDE",
        .has_gdbus = true,
        .has_wl_copy = true
    };
    ScDisplaySession s1 = sc_detect_display_session_custom(mock_getenv, mock_has_bin, NULL, NULL, NULL, &kde_wl);
    assert(s1.protocol == SC_PROTO_WAYLAND);
    assert(strcmp(s1.protocol_name, "wayland") == 0);
    assert(strcmp(s1.detection_source, "XDG_SESSION_TYPE=wayland") == 0);
    assert(strcmp(s1.gdk_backend, "wayland,x11") == 0);
    assert(strstr(s1.capture_driver, "Portal") != NULL);
    assert(strcmp(s1.clipboard_driver, "GtkClipboard + wl-copy") == 0);

    /* 2. XWayland ambiguity prefers WAYLAND_DISPLAY over DISPLAY when XDG_SESSION_TYPE unset */
    MockEnv sway_wl = {
        .xdg_session_type = "",
        .wayland_display = "wayland-1",
        .display = ":0",
        .desktop = "sway",
        .has_grim = true
    };
    ScDisplaySession s2 = sc_detect_display_session_custom(mock_getenv, mock_has_bin, NULL, NULL, NULL, &sway_wl);
    assert(s2.protocol == SC_PROTO_WAYLAND);
    assert(strcmp(s2.detection_source, "WAYLAND_DISPLAY=wayland-1") == 0);
    assert(strstr(s2.capture_driver, "grim") != NULL);

    /* 3. Stripped GUI installer environment discovers /run/user/<uid>/wayland-0 socket */
    MockEnv stripped = { 0 };
    ScDisplaySession s3 = sc_detect_display_session_custom(
        mock_getenv, mock_has_bin, "wayland-0", ":0", NULL, &stripped
    );
    assert(s3.protocol == SC_PROTO_WAYLAND);
    assert(strcmp(s3.wayland_display, "wayland-0") == 0);

    /* 4. Stripped GUI installer environment falls back to loginctl then X11 socket */
    ScDisplaySession s4 = sc_detect_display_session_custom(
        mock_getenv, mock_has_bin, NULL, ":0", "x11", &stripped
    );
    assert(s4.protocol == SC_PROTO_X11);
    assert(strcmp(s4.x11_display, ":0") == 0);
    assert(s4.supports_window_enumeration == true);

    /* 5. Explicit X11 session */
    MockEnv xfce_x11 = {
        .xdg_session_type = "X11",
        .display = ":0.0",
        .desktop = "XFCE",
        .has_xclip = true
    };
    ScDisplaySession s5 = sc_detect_display_session_custom(mock_getenv, mock_has_bin, NULL, NULL, NULL, &xfce_x11);
    assert(s5.protocol == SC_PROTO_X11);
    assert(strcmp(s5.gdk_backend, "x11") == 0);
    assert(strcmp(s5.clipboard_driver, "GtkClipboard + xclip") == 0);

    /* 6. Reconcile headless with live GdkWaylandDisplay (including full Wayland driver fields) */
    ScDisplaySession s6 = sc_detect_display_session_custom(mock_getenv, mock_has_bin, NULL, NULL, NULL, &stripped);
    assert(s6.protocol == SC_PROTO_HEADLESS);
    sc_reconcile_with_gdk_backend_name(&s6, "GdkWaylandDisplay");
    assert(s6.protocol == SC_PROTO_WAYLAND);
    assert(strcmp(s6.protocol_name, "wayland") == 0);
    assert(strcmp(s6.gdk_backend, "wayland,x11") == 0);
    assert(s6.capture_driver[0] != '\0');
    assert(s6.clipboard_driver[0] != '\0');

    /* 7. Explicit DISPLAY env var wins over stale wayland-0 runtime socket when WAYLAND_DISPLAY is unset */
    MockEnv x11_stale_wl = {
        .xdg_session_type = "unspecified",
        .wayland_display = NULL,
        .display = ":0",
        .desktop = "XFCE",
        .has_xclip = true
    };
    ScDisplaySession s7 = sc_detect_display_session_custom(
        mock_getenv, mock_has_bin, "wayland-0", ":0", NULL, &x11_stale_wl
    );
    assert(s7.protocol == SC_PROTO_X11);
    assert(strcmp(s7.protocol_name, "x11") == 0);
    assert(strcmp(s7.detection_source, "DISPLAY=:0") == 0);
    assert(strcmp(s7.gdk_backend, "x11") == 0);
    assert(s7.supports_window_enumeration == true);

    /* 8. XWayland DISPLAY does not override Wayland when loginctl confirms session Type=wayland */
    MockEnv wl_via_loginctl = {
        .xdg_session_type = "unspecified",
        .wayland_display = "",
        .display = ":0",
        .desktop = "GNOME",
        .has_gdbus = true
    };
    ScDisplaySession s8 = sc_detect_display_session_custom(
        mock_getenv, mock_has_bin, "wayland-0", ":0", "wayland", &wl_via_loginctl
    );
    assert(s8.protocol == SC_PROTO_WAYLAND);
    assert(strcmp(s8.wayland_display, "wayland-0") == 0);
    assert(strcmp(s8.detection_source, "loginctl session Type=wayland") == 0);

    /* 9. Runtime GdkDisplay fallback from Wayland to GdkX11Display updates full X11 session metadata */
    ScDisplaySession s9 = s1;
    assert(s9.protocol == SC_PROTO_WAYLAND);
    sc_reconcile_with_gdk_backend_name(&s9, "GdkX11Display");
    assert(s9.protocol == SC_PROTO_X11);
    assert(strcmp(s9.protocol_name, "x11") == 0);
    assert(strcmp(s9.gdk_backend, "x11") == 0);
    assert(strcmp(s9.detection_source, "GdkDisplay=GdkX11Display") == 0);
    assert(strstr(s9.capture_driver, "X11") != NULL);
    assert(s9.supports_window_enumeration == true);

    /* 10. sc_bootstrap_display_env replaces empty string env vars instead of leaving them blank */
    const char *orig_disp = getenv("DISPLAY");
    char saved_disp[128] = "";
    bool had_disp = (orig_disp != NULL);
    if (orig_disp) {
        snprintf(saved_disp, sizeof(saved_disp), "%s", orig_disp);
    }
    setenv("DISPLAY", "", 1);
    sc_bootstrap_display_env(&s7);
    assert(getenv("DISPLAY") != NULL && strcmp(getenv("DISPLAY"), ":0") == 0);
    if (had_disp) {
        setenv("DISPLAY", saved_disp, 1);
    } else {
        unsetenv("DISPLAY");
    }
}

static void test_window_sizing_math(void) {
    int w = 0, h = 0;

    /* Empty launcher mode defaults to compact 460x200 */
    sc_compute_window_size(0, 0, 1920, 1080, &w, &h);
    assert(w == SC_LAUNCHER_WIDTH && w == 460);
    assert(h == SC_LAUNCHER_HEIGHT && h == 200);

    /* Small snip (200x120) clamps up to editor minimum 560x380 */
    sc_compute_window_size(200, 120, 1920, 1080, &w, &h);
    assert(w == SC_EDITOR_MIN_WIDTH && w == 560);
    assert(h == SC_EDITOR_MIN_HEIGHT && h == 380);

    /* Medium snip (700x450) adds chrome padding (700+48=748, 450+136=586) */
    sc_compute_window_size(700, 450, 1920, 1080, &w, &h);
    assert(w == 748 && h == 586);

    /* Huge 4K snip (3840x2160) on 1920x1080 workarea clamps to 80% (1536x864) */
    sc_compute_window_size(3840, 2160, 1920, 1080, &w, &h);
    assert(w == 1536 && h == 864);
}

static void test_launcher_path_normalization(void) {
    char out[256];
    assert(!sc_normalize_launcher_path(NULL, out, sizeof(out)));
    assert(!sc_normalize_launcher_path("   ", out, sizeof(out)));
    assert(!sc_normalize_launcher_path("%f", out, sizeof(out)));
    assert(!sc_normalize_launcher_path("%U", out, sizeof(out)));

    assert(sc_normalize_launcher_path("file:///home/user/Pictures/My%20Snip.png", out, sizeof(out)));
    assert(strcmp(out, "/home/user/Pictures/My Snip.png") == 0);

    assert(sc_normalize_launcher_path("/tmp/capture.png", out, sizeof(out)));
    assert(strcmp(out, "/tmp/capture.png") == 0);
}

static void test_geometry_and_ruler_math(void) {
    ScRect r = sc_normalize_rect(350.0, 280.0, 100.0, -20.0, 1120, 640);
    assert(r.x == 100 && r.y == 0 && r.width == 250 && r.height == 280);

    /* P0-3: independent rounding must never overshoot the pixbuf bounds (99.5 -> 100, extent 0.5 -> 1) */
    ScRect edge = sc_normalize_rect(99.5, 99.5, 100.0, 100.0, 100, 100);
    assert(edge.x == 100 && edge.y == 100);
    assert(edge.width == 0 && edge.height == 0);
    assert(edge.x + edge.width <= 100 && edge.y + edge.height <= 100);
    ScRect edge2 = sc_normalize_rect(98.5, 0.0, 250.0, 49.5, 100, 50);
    assert(edge2.x + edge2.width <= 100 && edge2.y + edge2.height <= 50);
    assert(edge2.x == 99 && edge2.width == 1);

    ScPoint tri[3] = { { 40.0, 50.0 }, { 240.0, 65.0 }, { 190.0, 210.0 } };
    ScRect bbox;
    assert(sc_polygon_bbox(tri, 3, 800, 600, &bbox));
    assert(bbox.x == 40 && bbox.y == 50 && bbox.width == 200 && bbox.height == 160);
    assert(sc_point_in_polygon(160.0, 110.0, tri, 3));
    assert(!sc_point_in_polygon(10.0, 10.0, tri, 3));

    ScRuler ruler = { true, 300.0, 200.0, 0.0, 420.0, 28.0 };
    assert(sc_point_inside_ruler(310.0, 210.0, &ruler));
    ScPoint snapped = sc_snap_point_to_ruler(340.0, 235.0, &ruler, 16.0);
    assert(llround(snapped.x) == 340 && llround(snapped.y) == 228);

    ScPoint arrow_pts[2] = { { 50.0, 50.0 }, { 250.0, 50.0 } };
    assert(sc_hit_test_annotation(150.0, 56.0, SC_TOOL_ARROW, arrow_pts, 2, 12.0));
    assert(!sc_hit_test_annotation(150.0, 95.0, SC_TOOL_ARROW, arrow_pts, 2, 12.0));
}

static void test_hidpi_scale_rect(void) {
    ScRect logical = { 10, 20, 100, 50 };

    /* 1x: identity */
    ScRect s1 = sc_scale_rect_to_pixbuf(logical, 1000, 800, 1000, 800);
    assert(s1.x == 10 && s1.y == 20 && s1.width == 100 && s1.height == 50);

    /* 1.5x fractional HiDPI */
    ScRect s15 = sc_scale_rect_to_pixbuf(logical, 1000, 800, 1500, 1200);
    assert(s15.x == 15 && s15.y == 30 && s15.width == 150 && s15.height == 75);

    /* 2x Retina-class HiDPI */
    ScRect s2 = sc_scale_rect_to_pixbuf(logical, 1000, 800, 2000, 1600);
    assert(s2.x == 20 && s2.y == 40 && s2.width == 200 && s2.height == 100);

    /* 1.5x odd origin expands outward to whole physical pixels (7*1.5=10.5 -> 10, 20*1.5=30) */
    ScRect odd = { 7, 7, 13, 13 };
    ScRect s15b = sc_scale_rect_to_pixbuf(odd, 1000, 800, 1500, 1200);
    assert(s15b.x == 10 && s15b.y == 10 && s15b.width == 20 && s15b.height == 20);

    /* Reverse mapping (physical -> logical) and clamping at the far edge */
    ScRect phys = { 1900, 1500, 200, 200 };
    ScRect back = sc_scale_rect_to_pixbuf(phys, 2000, 1600, 1000, 800);
    assert(back.x == 950 && back.y == 750 && back.width == 50 && back.height == 50);
    assert(back.x + back.width <= 1000 && back.y + back.height <= 800);

    /* Degenerate logical size falls back to clamped normalization */
    ScRect deg = sc_scale_rect_to_pixbuf(logical, 0, 0, 50, 50);
    assert(deg.x == 10 && deg.y == 20 && deg.width == 40 && deg.height == 30);
}

static void make_temp_dir(char *out, size_t out_size) {
    const char *tmp = getenv("TMPDIR");
    if (!tmp || tmp[0] != '/') tmp = "/tmp";
    snprintf(out, out_size, "%s/snipclip_cfg_test_XXXXXX", tmp);
    char *made = mkdtemp(out);
    assert(made != NULL);
}

static void remove_tree_simple(const char *dir) {
    /* Remove only the files this test creates (no recursion into unknown content) */
    char p[1024];
    snprintf(p, sizeof(p), "%s/snipclip/config.ini", dir);
    unlink(p);
    snprintf(p, sizeof(p), "%s/snipclip", dir);
    chmod(p, 0700);
    rmdir(p);
    snprintf(p, sizeof(p), "%s/ro/snipclip", dir);
    rmdir(p);
    snprintf(p, sizeof(p), "%s/ro", dir);
    chmod(p, 0700);
    rmdir(p);
    snprintf(p, sizeof(p), "%s/malformed.ini", dir);
    unlink(p);
    rmdir(dir);
}

static void test_config_persistence(void) {
    char path[1024];

    /* Path resolution: XDG_CONFIG_HOME wins, HOME/.config fallback, relative XDG ignored */
    assert(sc_config_resolve_path_custom("/xdg/cfg", "/home/u", path, sizeof(path)));
    assert(strcmp(path, "/xdg/cfg/snipclip/config.ini") == 0);
    assert(sc_config_resolve_path_custom(NULL, "/home/u", path, sizeof(path)));
    assert(strcmp(path, "/home/u/.config/snipclip/config.ini") == 0);
    assert(sc_config_resolve_path_custom("relative/cfg", "/home/u", path, sizeof(path)));
    assert(strcmp(path, "/home/u/.config/snipclip/config.ini") == 0);
    assert(!sc_config_resolve_path_custom("", "", path, sizeof(path)));
    assert(!sc_config_resolve_path_custom(NULL, NULL, path, sizeof(path)));

    ScConfig defaults;
    sc_config_init_defaults(&defaults);
    assert(defaults.snip_mode == SC_MODE_RECTANGLE);
    assert(defaults.delay_seconds == 0);
    assert(strcmp(defaults.custom_shortcut, "Ctrl+Shift+S") == 0);

    char dir[512];
    make_temp_dir(dir, sizeof(dir));

    /* Round-trip save/load creates the missing snipclip/ parent directory with 0700 */
    assert(sc_config_resolve_path_custom(dir, NULL, path, sizeof(path)));
    ScConfig cfg;
    sc_config_init_defaults(&cfg);
    cfg.snip_mode = SC_MODE_FREEFORM;
    cfg.delay_seconds = 5;
    snprintf(cfg.custom_shortcut, sizeof(cfg.custom_shortcut), "%s", "<Control><Alt>p");
    assert(sc_config_save(path, &cfg));

    char parent[1024];
    snprintf(parent, sizeof(parent), "%s/snipclip", dir);
    struct stat st;
    assert(stat(parent, &st) == 0 && S_ISDIR(st.st_mode));
    assert((st.st_mode & 0777) == 0700);
    assert(stat(path, &st) == 0 && (st.st_mode & 0077) == 0);

    ScConfig loaded;
    sc_config_init_defaults(&loaded);
    assert(sc_config_load(path, &loaded));
    assert(loaded.snip_mode == SC_MODE_FREEFORM);
    assert(loaded.delay_seconds == 5);
    assert(strcmp(loaded.custom_shortcut, "<Control><Alt>p") == 0);

    /* Overwrite atomically with new values */
    cfg.snip_mode = SC_MODE_WINDOW;
    cfg.delay_seconds = 10;
    assert(sc_config_save(path, &cfg));
    sc_config_init_defaults(&loaded);
    assert(sc_config_load(path, &loaded));
    assert(loaded.snip_mode == SC_MODE_WINDOW && loaded.delay_seconds == 10);

    /* Invalid values are rejected on save and leave the previous file intact */
    ScConfig bad = cfg;
    bad.delay_seconds = 7;
    assert(!sc_config_save(path, &bad));
    sc_config_init_defaults(&loaded);
    assert(sc_config_load(path, &loaded));
    assert(loaded.delay_seconds == 10);

    /* Malformed INI resilience: garbage, bad values, foreign sections, over-long lines */
    char malformed[1024];
    snprintf(malformed, sizeof(malformed), "%s/malformed.ini", dir);
    FILE *fp = fopen(malformed, "w");
    assert(fp != NULL);
    fputs("this is not ini\n", fp);
    fputs("=novalue\n", fp);
    fputs("[other]\nsnip_mode=fullscreen\n", fp);
    fputs("[snipclip\n", fp);
    fputs("snip_mode=window\n", fp); /* inside a broken section header -> ignored */
    fputs("[ snipclip ]\n", fp);
    fputs("snip_mode = banana\n", fp);
    fputs("delay_seconds=7\n", fp);
    fputs("delay_seconds=3abc\n", fp);
    fputs("custom_shortcut=\n", fp);
    fputs("custom_shortcut=", fp);
    for (int i = 0; i < 700; ++i) fputc('A', fp);
    fputs("\n", fp);
    fputs("  delay_seconds = 3  \n", fp);
    fputs("; comment\n# comment\n", fp);
    fclose(fp);

    ScConfig m;
    sc_config_init_defaults(&m);
    assert(sc_config_load(malformed, &m));
    assert(m.snip_mode == SC_MODE_RECTANGLE);
    assert(m.delay_seconds == 3);
    assert(strcmp(m.custom_shortcut, "Ctrl+Shift+S") == 0);

    /* Missing file degrades silently and keeps defaults */
    char missing[1024];
    snprintf(missing, sizeof(missing), "%s/does-not-exist/config.ini", dir);
    ScConfig miss;
    sc_config_init_defaults(&miss);
    assert(!sc_config_load(missing, &miss));
    assert(miss.snip_mode == SC_MODE_RECTANGLE && miss.delay_seconds == 0);
    assert(!sc_config_load(NULL, &miss));
    assert(!sc_config_save(NULL, &cfg));

    /* Read-only parent directory: save fails cleanly (unless running as root) without crashing */
    char ro_dir[1024];
    snprintf(ro_dir, sizeof(ro_dir), "%s/ro", dir);
    assert(mkdir(ro_dir, 0500) == 0);
    char ro_path[1024];
    assert(sc_config_resolve_path_custom(ro_dir, NULL, ro_path, sizeof(ro_path)));
    bool saved_ro = sc_config_save(ro_path, &cfg);
    if (geteuid() != 0) {
        assert(!saved_ro);
        ScConfig ro_cfg;
        sc_config_init_defaults(&ro_cfg);
        assert(!sc_config_load(ro_path, &ro_cfg));
        assert(ro_cfg.snip_mode == SC_MODE_RECTANGLE);
    } else if (saved_ro) {
        unlink(ro_path);
    }

    remove_tree_simple(dir);
}

static void test_text_step_loupe_and_beautify_math(void) {
    assert(sc_text_font_size(1.0) >= 14.0);
    assert(sc_text_font_size(8.0) > sc_text_font_size(2.0));
    assert(sc_step_badge_radius(4.0) >= 12.0);
    assert(sc_color_is_light(1.0, 1.0, 0.9));
    assert(!sc_color_is_light(0.1, 0.1, 0.2));

    ScToolKind kinds[5] = {
        SC_TOOL_PEN,
        SC_TOOL_STEP,
        SC_TOOL_RECT,
        SC_TOOL_STEP,
        SC_TOOL_STEP
    };
    assert(sc_count_step_items(kinds, 5) == 3);
    assert(sc_step_number_at_index(kinds, 5, 0) == 0);
    assert(sc_step_number_at_index(kinds, 5, 1) == 1);
    assert(sc_step_number_at_index(kinds, 5, 3) == 2);
    assert(sc_step_number_at_index(kinds, 5, 4) == 3);

    ScPoint text_box[2] = { { 40.0, 40.0 }, { 140.0, 70.0 } };
    assert(sc_hit_test_annotation(90.0, 55.0, SC_TOOL_TEXT, text_box, 2, 10.0));
    assert(!sc_hit_test_annotation(10.0, 10.0, SC_TOOL_TEXT, text_box, 2, 10.0));

    ScLoupeLayout top_left = sc_compute_loupe_layout(100.0, 100.0, 1920, 1080, 180, 170, 20);
    assert(!top_left.flipped_left && !top_left.flipped_up);
    assert(top_left.box_x == 120 && top_left.box_y == 120);

    ScLoupeLayout bot_right = sc_compute_loupe_layout(1900.0, 1060.0, 1920, 1080, 180, 170, 20);
    assert(bot_right.flipped_left && bot_right.flipped_up);
    assert(bot_right.box_x + bot_right.box_w <= 1916);
    assert(bot_right.box_y + bot_right.box_h <= 1076);

    char hex[16];
    sc_format_hex_rgb(15, 165, 255, hex, sizeof(hex));
    assert(strcmp(hex, "#0FA5FF") == 0);

    ScBeautifyConfig bcfg;
    sc_beautify_init_defaults(&bcfg);
    assert(!bcfg.enabled && bcfg.padding == 40 && bcfg.style == SC_BEAUTIFY_OCEAN);
    int bw = 0, bh = 0;
    sc_compute_beautify_dimensions(400, 300, &bcfg, &bw, &bh);
    assert(bw == 400 && bh == 300);
    bcfg.enabled = true;
    bcfg.padding = 48;
    sc_compute_beautify_dimensions(400, 300, &bcfg, &bw, &bh);
    assert(bw == 496 && bh == 396);
}

static void test_ocr_redact_and_qr_parsing(void) {
    const char *tsv =
        "level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext\n"
        "4\t1\t1\t1\t1\t0\t10\t10\t200\t20\t-1\t\n"
        "5\t1\t1\t1\t1\t1\t10\t10\t60\t18\t95\tContact\n"
        "5\t1\t1\t1\t1\t2\t80\t10\t140\t18\t94\tadmin@example.com\n"
        "5\t1\t1\t1\t2\t1\t10\t40\t45\t18\t92\tHost:\n"
        "5\t1\t1\t1\t2\t2\t60\t40\t95\t18\t91\t192.168.10.42\n"
        "5\t1\t1\t1\t3\t1\t10\t70\t55\t18\t90\tBearer\n"
        "5\t1\t1\t1\t3\t2\t70\t70\t180\t18\t90\tsk_live_9988776655443322\n"
        "5\t1\t1\t1\t4\t1\t10\t100\t95\t18\t89\t415-555-0199\n";

    ScOcrWord words[32];
    size_t nw = sc_ocr_parse_tsv(tsv, words, 32);
    assert(nw == 7);

    char joined[1024];
    size_t jlen = sc_ocr_join_text(words, nw, joined, sizeof(joined));
    assert(jlen > 0);
    assert(strstr(joined, "Contact admin@example.com\nHost: 192.168.10.42\n") != NULL);

    assert(sc_ocr_is_email("user.name+1@snipclip.io"));
    assert(!sc_ocr_is_email("not-an-email"));
    assert(sc_ocr_is_ipv4("10.0.0.1"));
    assert(!sc_ocr_is_ipv4("999.0.0.1"));
    assert(sc_ocr_is_phone("+1 (415) 555-0199"));
    assert(!sc_ocr_is_phone("1920x1080"));
    assert(sc_ocr_is_api_token("ghp_1234567890abcdef1234"));
    assert(sc_ocr_is_api_token("eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxMjM0In0.sig12345"));

    ScOcrSensitiveMatch matches[16];
    size_t nm = sc_ocr_find_sensitive_matches(words, nw, 400, 300, matches, 16);
    assert(nm == 4);
    assert(matches[0].kind == SC_SENSITIVE_EMAIL);
    assert(matches[1].kind == SC_SENSITIVE_IPV4);
    assert(matches[2].kind == SC_SENSITIVE_TOKEN);
    assert(matches[2].bounds.x == 10 && matches[2].bounds.width == 240);
    assert(matches[3].kind == SC_SENSITIVE_PHONE);

    char qr[256];
    bool is_url = false;
    assert(sc_qr_parse_raw_output("  https://github.com/ddastoor/SnipClip \n", qr, sizeof(qr), &is_url));
    assert(is_url && strcmp(qr, "https://github.com/ddastoor/SnipClip") == 0);
    assert(sc_qr_parse_raw_output("WIFI:T:WPA;S:Lab;;\n", qr, sizeof(qr), &is_url));
    assert(!is_url && strcmp(qr, "WIFI:T:WPA;S:Lab;;") == 0);
    assert(!sc_qr_parse_raw_output("   \n ", qr, sizeof(qr), &is_url));
}

static void test_autostart_desktop_entry(void) {
    char path[1024];
    assert(sc_autostart_resolve_path_custom("/xdg/cfg", "/home/u", path, sizeof(path)));
    assert(strcmp(path, "/xdg/cfg/autostart/snipclip.desktop") == 0);
    assert(sc_autostart_resolve_path_custom("relative", "/home/u", path, sizeof(path)));
    assert(strcmp(path, "/home/u/.config/autostart/snipclip.desktop") == 0);

    char dir[512];
    make_temp_dir(dir, sizeof(dir));
    assert(sc_autostart_resolve_path_custom(dir, NULL, path, sizeof(path)));
    assert(!sc_autostart_is_enabled(path));

    assert(sc_autostart_set_enabled(path, true));
    assert(sc_autostart_is_enabled(path));

    struct stat st;
    assert(stat(path, &st) == 0 && S_ISREG(st.st_mode));
    assert((st.st_mode & 0077) == 0);

    FILE *fp = fopen(path, "r");
    assert(fp != NULL);
    char buf[1024];
    size_t nr = fread(buf, 1, sizeof(buf) - 1, fp);
    buf[nr] = '\0';
    fclose(fp);
    assert(strstr(buf, "Exec=snipclip --background") != NULL);

    assert(sc_autostart_set_enabled(path, false));
    assert(!sc_autostart_is_enabled(path));
    assert(stat(path, &st) != 0);

    char parent[1024];
    snprintf(parent, sizeof(parent), "%s/autostart", dir);
    rmdir(parent);
    rmdir(dir);
}

static bool rec_has_wf(const char *bin, void *ud) {
    (void)ud;
    return strcmp(bin, "wf-recorder") == 0;
}

static bool rec_has_ffmpeg(const char *bin, void *ud) {
    (void)ud;
    return strcmp(bin, "ffmpeg") == 0;
}

static void test_recorder_backend_and_argv(void) {
    ScRecordFormat fmt = SC_RECORD_MP4;
    assert(sc_record_format_from_string("WEBM", &fmt) && fmt == SC_RECORD_WEBM);
    assert(sc_record_format_from_string("gif", &fmt) && fmt == SC_RECORD_GIF);
    assert(strcmp(sc_record_format_ext(SC_RECORD_MP4), ".mp4") == 0);

    assert(sc_recorder_select_backend(SC_PROTO_WAYLAND, rec_has_wf, NULL) == SC_REC_WF_RECORDER);
    assert(sc_recorder_select_backend(SC_PROTO_WAYLAND, rec_has_ffmpeg, NULL) == SC_REC_NONE);
    assert(sc_recorder_select_backend(SC_PROTO_X11, rec_has_ffmpeg, NULL) == SC_REC_FFMPEG);

    ScRect r = { 10, 20, 301, 203 };
    ScRect ev = sc_recorder_even_rect(r, 1920, 1080);
    assert(ev.x == 10 && ev.y == 20 && ev.width == 300 && ev.height == 202);

    const char *argv[24];
    char scratch[512];
    size_t argc = sc_recorder_build_argv(
        SC_REC_FFMPEG,
        SC_RECORD_MP4,
        &ev,
        ":99",
        "/tmp/out.mp4",
        argv,
        24,
        scratch,
        sizeof(scratch)
    );
    assert(argc > 0 && argv[argc] == NULL);
    assert(strcmp(argv[0], "ffmpeg") == 0);
    assert(strcmp(argv[argc - 1], "/tmp/out.mp4") == 0);

    argc = sc_recorder_build_argv(
        SC_REC_WF_RECORDER,
        SC_RECORD_WEBM,
        &ev,
        NULL,
        "/tmp/out.webm",
        argv,
        24,
        scratch,
        sizeof(scratch)
    );
    assert(argc > 0 && argv[argc] == NULL);
    assert(strcmp(argv[0], "wf-recorder") == 0);
    assert(strcmp(argv[1], "-g") == 0);
    assert(strcmp(argv[2], "10,20 300x202") == 0);
}

static void test_feature_edge_cases_and_invariants(void) {
    /* 1. Pure geometry, Text/Step sc_hit_test_annotation, and launcher invariants */
    assert(SC_TOOL_COUNT == 12);
    assert(SC_TOOL_TEXT == 10);
    assert(SC_TOOL_STEP == 11);
    assert(SC_LAUNCHER_WIDTH == 460 && SC_LAUNCHER_HEIGHT == 200);
    assert(SC_EDITOR_MIN_WIDTH == 560 && SC_EDITOR_MIN_HEIGHT == 380);

    int lw = 0, lh = 0;
    sc_compute_window_size(0, 0, 380, 210, &lw, &lh);
    assert(lw == 348 && lh == 178);

    ScSnipMode parsed_mode = SC_MODE_RECTANGLE;
    assert(strcmp(sc_snip_mode_to_string(SC_MODE_RECTANGLE), "rectangle") == 0);
    assert(strcmp(sc_snip_mode_to_string(SC_MODE_WINDOW), "window") == 0);
    assert(strcmp(sc_snip_mode_to_string(SC_MODE_FULLSCREEN), "fullscreen") == 0);
    assert(strcmp(sc_snip_mode_to_string(SC_MODE_FREEFORM), "freeform") == 0);
    assert(sc_snip_mode_from_string("freeform", &parsed_mode) && parsed_mode == SC_MODE_FREEFORM);
    assert(sc_snip_mode_from_string("window", &parsed_mode) && parsed_mode == SC_MODE_WINDOW);
    assert(!sc_snip_mode_from_string("unknown", &parsed_mode));
    assert(!sc_snip_mode_from_string(NULL, &parsed_mode));

    assert(sc_text_font_size(0.0) == 14.0);
    assert(sc_text_font_size(100.0) == 44.0);
    assert(sc_step_badge_radius(0.0) == 12.0);
    assert(sc_step_badge_radius(100.0) == 26.0);
    assert(sc_color_is_light(0.95, 0.95, 0.2));
    assert(!sc_color_is_light(0.15, 0.39, 0.92));

    assert(sc_count_step_items(NULL, 0) == 0);
    assert(sc_step_number_at_index(NULL, 0, 0) == 0);
    ScToolKind remaining[3] = { SC_TOOL_PEN, SC_TOOL_STEP, SC_TOOL_STEP };
    assert(sc_count_step_items(remaining, 3) == 2);
    assert(sc_step_number_at_index(remaining, 3, 1) == 1);
    assert(sc_step_number_at_index(remaining, 3, 2) == 2);
    assert(sc_step_number_at_index(remaining, 3, 3) == 0);

    ScPoint step_pt[1] = { { 100.0, 100.0 } };
    assert(sc_hit_test_annotation(100.0, 100.0, SC_TOOL_STEP, step_pt, 1, 16.0));
    assert(sc_hit_test_annotation(112.0, 100.0, SC_TOOL_STEP, step_pt, 1, 16.0));
    assert(!sc_hit_test_annotation(130.0, 100.0, SC_TOOL_STEP, step_pt, 1, 16.0));
    assert(!sc_hit_test_annotation(100.0, 100.0, SC_TOOL_STEP, NULL, 0, 16.0));

    ScPoint inv_text[2] = { { 140.0, 70.0 }, { 40.0, 40.0 } };
    assert(sc_hit_test_annotation(90.0, 55.0, SC_TOOL_TEXT, inv_text, 2, 10.0));
    assert(sc_hit_test_annotation(34.0, 40.0, SC_TOOL_TEXT, inv_text, 2, 10.0));
    assert(!sc_hit_test_annotation(25.0, 40.0, SC_TOOL_TEXT, inv_text, 2, 10.0));

    ScLoupeLayout r_only = sc_compute_loupe_layout(1900.0, 100.0, 1920, 1080, 180, 170, 20);
    assert(r_only.flipped_left && !r_only.flipped_up && r_only.box_x + r_only.box_w <= 1916);
    ScLoupeLayout b_only = sc_compute_loupe_layout(100.0, 1060.0, 1920, 1080, 180, 170, 20);
    assert(!b_only.flipped_left && b_only.flipped_up && b_only.box_y + b_only.box_h <= 1076);
    ScLoupeLayout tiny_vp = sc_compute_loupe_layout(50.0, 50.0, 100, 100, 180, 170, 20);
    assert(tiny_vp.box_x >= 0 && tiny_vp.box_y >= 0);

    int bw = 0, bh = 0;
    sc_compute_beautify_dimensions(400, 300, NULL, &bw, &bh);
    assert(bw == 400 && bh == 300);
    ScBeautifyConfig bcfg;
    sc_beautify_init_defaults(&bcfg);
    bcfg.enabled = true;
    sc_compute_beautify_dimensions(0, 0, &bcfg, &bw, &bh);
    assert(bw == 0 && bh == 0);
    bcfg.padding = 2;
    sc_compute_beautify_dimensions(400, 300, &bcfg, &bw, &bh);
    assert(bw == 416 && bh == 316);
    bcfg.padding = 300;
    sc_compute_beautify_dimensions(400, 300, &bcfg, &bw, &bh);
    assert(bw == 720 && bh == 620);

    /* 2. OCR TSV parsing, line joining, sensitive patterns, and QR edge cases */
    ScOcrWord edge_words[16];
    assert(sc_ocr_parse_tsv(NULL, edge_words, 16) == 0);
    assert(sc_ocr_parse_tsv("", edge_words, 16) == 0);

    const char *mixed_tsv =
        "level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext\r\n"
        "1\t1\t0\t0\t0\t0\t0\t0\t400\t300\t-1\t\r\n"
        "5\t1\t1\t1\t1\t1\t10\t10\t0\t14\t90\tZeroW\r\n"
        "5\t1\t1\t1\t1\t2\t10\t10\t40\t14\t-1\tLowConf\r\n"
        "5\t1\t1\t1\t1\t3\t10\t10\t40\t14\t90\t   \r\n"
        "5\t1\t1\t1\t1\t4\t10\t10\t40\t14\t90\r\n"
        "5\t1\t1\t1\t1\t5\t10\t10\t35\t16\t95\t(415)\r\n"
        "5\t1\t1\t1\t1\t6\t50\t10\t75\t16\t95\t555-0199\r\n"
        "5\t1\t1\t1\t2\t1\t10\t35\t50\t16\t94\tBearer\r\n"
        "5\t1\t1\t1\t3\t1\t10\t60\t180\t16\t94\tsk_live_9988776655443322\r\n"
        "5\t1\t2\t1\t1\t1\t10\t90\t20\t16\t92\t+1\r\n"
        "5\t1\t2\t1\t1\t2\t34\t90\t28\t16\t92\t415\r\n"
        "5\t1\t2\t1\t1\t3\t66\t90\t74\t16\t92\t555-0199\r\n"
        "5\t1\t2\t1\t2\t1\t380\t120\t50\t16\t93\t<ops@snipclip.dev>,\r\n"
        "5\t1\t2\t1\t3\t1\t10\t150\t110\t16\t91\t[192.168.1.55]\r\n"
        "5\t1\t2\t1\t4\t1\t10\t180\t190\t16\t91\tAPI_KEY=ghp_1234567890abcdef1234\r\n";

    size_t n_mixed = sc_ocr_parse_tsv(mixed_tsv, edge_words, 16);
    assert(n_mixed == 10);
    assert(sc_ocr_parse_tsv(mixed_tsv, edge_words, 3) == 3);

    char small_buf[12];
    assert(sc_ocr_join_text(NULL, 0, small_buf, sizeof(small_buf)) == 0);
    size_t slen = sc_ocr_join_text(edge_words, n_mixed, small_buf, sizeof(small_buf));
    assert(slen == 11 && small_buf[11] == '\0');

    char full_join[512];
    sc_ocr_join_text(edge_words, n_mixed, full_join, sizeof(full_join));
    assert(strstr(full_join, "(415) 555-0199\nBearer\nsk_live_9988776655443322\n") != NULL);

    assert(sc_ocr_is_api_token("API_KEY=ghp_1234567890abcdef1234"));
    assert(sc_ocr_is_api_token("AKIAIOSFODNN7EXAMPLE"));
    assert(sc_ocr_is_api_token("AIzaSyDummyKey1234567890"));
    assert(!sc_ocr_is_api_token("short_tok"));
    assert(!sc_ocr_is_email("@broken"));
    assert(!sc_ocr_is_ipv4("256.0.0.1"));
    assert(!sc_ocr_is_ipv4("1.2.3"));
    assert(!sc_ocr_is_phone("2.1.0"));
    assert(!sc_ocr_is_phone("1920x1080"));

    ScOcrSensitiveMatch ematches[16];
    size_t nem = sc_ocr_find_sensitive_matches(edge_words, n_mixed, 400, 300, ematches, 16);
    assert(nem == 6);
    assert(ematches[0].kind == SC_SENSITIVE_PHONE);
    assert(ematches[0].bounds.x == 10 && ematches[0].bounds.width == 115);
    /* Bearer on line 2 and token on line 3 MUST NOT merge across lines */
    assert(ematches[1].kind == SC_SENSITIVE_TOKEN);
    assert(ematches[1].bounds.y == 60 && ematches[1].bounds.height == 16);
    assert(ematches[2].kind == SC_SENSITIVE_PHONE);
    assert(ematches[2].bounds.x == 10 && ematches[2].bounds.width == 130);
    assert(ematches[3].kind == SC_SENSITIVE_EMAIL);
    assert(ematches[3].bounds.x == 380 && ematches[3].bounds.width == 20);
    assert(ematches[4].kind == SC_SENSITIVE_IPV4);
    assert(ematches[5].kind == SC_SENSITIVE_TOKEN);
    assert(sc_ocr_find_sensitive_matches(edge_words, n_mixed, 400, 300, ematches, 2) == 2);

    char qr_buf[128];
    bool qr_url = true;
    assert(!sc_qr_parse_raw_output(NULL, qr_buf, sizeof(qr_buf), &qr_url));
    assert(sc_qr_parse_raw_output("  HTTPS://example.com/a \n\n ", qr_buf, sizeof(qr_buf), &qr_url));
    assert(qr_url && strcmp(qr_buf, "HTTPS://example.com/a") == 0);
    assert(sc_qr_parse_raw_output("  line1 \n\n  line2  ", qr_buf, sizeof(qr_buf), &qr_url));
    assert(!qr_url && strcmp(qr_buf, "line1\nline2") == 0);

    /* 3. XDG autostart edge cases */
    char apath[1024];
    char tiny_apath[10];
    assert(!sc_autostart_resolve_path_custom(NULL, NULL, apath, sizeof(apath)));
    assert(!sc_autostart_resolve_path_custom("", "", apath, sizeof(apath)));
    assert(!sc_autostart_resolve_path_custom("/xdg/cfg", "/home/u", tiny_apath, sizeof(tiny_apath)));
    assert(sc_autostart_resolve_path_custom(NULL, "/home/u", apath, sizeof(apath)));
    assert(strcmp(apath, "/home/u/.config/autostart/snipclip.desktop") == 0);

    char adir[512];
    make_temp_dir(adir, sizeof(adir));
    assert(sc_autostart_resolve_path_custom(adir, NULL, apath, sizeof(apath)));
    assert(sc_autostart_set_enabled(apath, true));

    char aparent[1024];
    snprintf(aparent, sizeof(aparent), "%s/autostart", adir);
    struct stat st;
    assert(stat(aparent, &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 0777) == 0700);
    assert(stat(apath, &st) == 0 && (st.st_mode & 0777) == 0600);

    /* Hidden=true or X-GNOME-Autostart-enabled=false reports disabled until re-enabled */
    FILE *afp = fopen(apath, "a");
    assert(afp != NULL);
    fputs("Hidden=true\n", afp);
    fclose(afp);
    assert(!sc_autostart_is_enabled(apath));
    assert(sc_autostart_set_enabled(apath, true));
    assert(sc_autostart_is_enabled(apath));

    /* Idempotent disable */
    assert(sc_autostart_set_enabled(apath, false));
    assert(sc_autostart_set_enabled(apath, false));

    /* sc_autostart_default_path honors XDG_CONFIG_HOME */
    const char *orig_xdg = getenv("XDG_CONFIG_HOME");
    char saved_xdg[512] = "";
    bool had_xdg = (orig_xdg != NULL);
    if (orig_xdg) snprintf(saved_xdg, sizeof(saved_xdg), "%s", orig_xdg);
    setenv("XDG_CONFIG_HOME", adir, 1);
    assert(sc_autostart_default_path(apath, sizeof(apath)));
    assert(strstr(apath, adir) == apath);
    if (had_xdg) setenv("XDG_CONFIG_HOME", saved_xdg, 1);
    else unsetenv("XDG_CONFIG_HOME");

    /* Read-only directory rejection when non-root */
    char ro_parent[1024];
    snprintf(ro_parent, sizeof(ro_parent), "%s/ro", adir);
    assert(mkdir(ro_parent, 0500) == 0);
    char ro_desktop[1024];
    assert(sc_autostart_resolve_path_custom(ro_parent, NULL, ro_desktop, sizeof(ro_desktop)));
    bool ro_ok = sc_autostart_set_enabled(ro_desktop, true);
    if (geteuid() != 0) {
        assert(!ro_ok);
    } else if (ro_ok) {
        unlink(ro_desktop);
    }
    chmod(ro_parent, 0700);
    snprintf(aparent, sizeof(aparent), "%s/ro/autostart", adir);
    rmdir(aparent);
    rmdir(ro_parent);
    snprintf(aparent, sizeof(aparent), "%s/autostart", adir);
    rmdir(aparent);
    rmdir(adir);

    /* 4. Recorder format/backend/argv edge cases */
    ScRecordFormat rfmt = SC_RECORD_MP4;
    assert(strcmp(sc_record_format_to_string(SC_RECORD_MP4), "mp4") == 0);
    assert(strcmp(sc_record_format_to_string(SC_RECORD_WEBM), "webm") == 0);
    assert(strcmp(sc_record_format_to_string(SC_RECORD_GIF), "gif") == 0);
    assert(strcmp(sc_record_format_ext(SC_RECORD_WEBM), ".webm") == 0);
    assert(strcmp(sc_record_format_ext(SC_RECORD_GIF), ".gif") == 0);
    assert(sc_record_format_from_string("mp4", &rfmt) && rfmt == SC_RECORD_MP4);
    assert(!sc_record_format_from_string("avi", &rfmt));

    assert(sc_recorder_select_backend(SC_PROTO_HEADLESS, rec_has_ffmpeg, NULL) == SC_REC_NONE);
    assert(sc_recorder_select_backend(SC_PROTO_X11, NULL, NULL) == SC_REC_NONE);

    ScRect oob = { 1901, 1061, 50, 50 };
    ScRect ev2 = sc_recorder_even_rect(oob, 1920, 1080);
    assert(ev2.x == 1901 && ev2.y == 1061 && ev2.width == 18 && ev2.height == 18);

    const char *argv[24];
    char scratch[512];
    size_t argc = sc_recorder_build_argv(
        SC_REC_FFMPEG, SC_RECORD_WEBM, NULL, ":0", "/tmp/full.webm", argv, 24, scratch, sizeof(scratch)
    );
    assert(argc > 0 && argv[argc] == NULL);
    assert(strcmp(argv[argc - 1], "/tmp/full.webm") == 0);
    argc = sc_recorder_build_argv(
        SC_REC_FFMPEG, SC_RECORD_GIF, &ev2, ":1", "/tmp/clip.gif", argv, 24, scratch, sizeof(scratch)
    );
    assert(argc > 0 && argv[argc] == NULL);
    assert(strcmp(argv[argc - 1], "/tmp/clip.gif") == 0);
    argc = sc_recorder_build_argv(
        SC_REC_WF_RECORDER, SC_RECORD_GIF, NULL, NULL, "/tmp/wl.gif", argv, 24, scratch, sizeof(scratch)
    );
    assert(argc > 0 && argv[argc] == NULL);
    assert(strcmp(argv[0], "wf-recorder") == 0);
    assert(strcmp(argv[argc - 1], "/tmp/wl.gif") == 0);
    assert(sc_recorder_build_argv(SC_REC_FFMPEG, SC_RECORD_MP4, NULL, ":0", "/tmp/a.mp4", argv, 2, scratch, sizeof(scratch)) == 0);
    assert(sc_recorder_build_argv(SC_REC_FFMPEG, SC_RECORD_MP4, NULL, ":0", "/tmp/a.mp4", argv, 24, scratch, 16) == 0);

    /* Multi-monitor negative origin clamping safety before ffmpeg x11grab */
    ScRect multi = { 0, 0, 801, 601 };
    if (multi.width >= 2) multi.width &= ~1;
    if (multi.height >= 2) multi.height &= ~1;
    assert(multi.width == 800 && multi.height == 600);
    argc = sc_recorder_build_argv(
        SC_REC_FFMPEG, SC_RECORD_MP4, &multi, ":0", "/tmp/multi.mp4", argv, 24, scratch, sizeof(scratch)
    );
    assert(argc > 0 && argv[argc] == NULL);
    bool saw_input = false;
    for (size_t i = 0; i < argc; ++i) {
        if (strcmp(argv[i], ":0+0,0") == 0) saw_input = true;
    }
    assert(saw_input);
}

int main(void) {
    test_display_detection_cascade();
    test_window_sizing_math();
    test_launcher_path_normalization();
    test_geometry_and_ruler_math();
    test_hidpi_scale_rect();
    test_wayland_driver_priority_and_json();
    test_config_persistence();
    test_text_step_loupe_and_beautify_math();
    test_ocr_redact_and_qr_parsing();
    test_autostart_desktop_entry();
    test_recorder_backend_and_argv();
    test_feature_edge_cases_and_invariants();
    printf("PASS: All native C SnipClip unit tests succeeded (v%s).\n", SNIPCLIP_VERSION);
    return 0;
}
