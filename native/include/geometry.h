#ifndef SNIPCLIP_GEOMETRY_H
#define SNIPCLIP_GEOMETRY_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    SC_MODE_RECTANGLE = 0,
    SC_MODE_WINDOW = 1,
    SC_MODE_FULLSCREEN = 2,
    SC_MODE_FREEFORM = 3
} ScSnipMode;

typedef enum {
    SC_TOOL_PEN = 0,
    SC_TOOL_HIGHLIGHTER = 1,
    SC_TOOL_ERASER = 2,
    SC_TOOL_RECT = 3,
    SC_TOOL_ELLIPSE = 4,
    SC_TOOL_LINE = 5,
    SC_TOOL_ARROW = 6,
    SC_TOOL_REDACT = 7,
    SC_TOOL_PIXELATE = 8,
    SC_TOOL_CROP = 9,
    SC_TOOL_TEXT = 10,
    SC_TOOL_STEP = 11
} ScToolKind;

#define SC_TOOL_COUNT 12

typedef enum {
    SC_BEAUTIFY_OCEAN = 0,
    SC_BEAUTIFY_SUNSET = 1,
    SC_BEAUTIFY_SLATE = 2,
    SC_BEAUTIFY_MINT = 3
} ScBeautifyStyle;

typedef struct {
    bool enabled;
    int padding;
    int corner_radius;
    ScBeautifyStyle style;
} ScBeautifyConfig;

typedef struct {
    int box_x;
    int box_y;
    int box_w;
    int box_h;
    bool flipped_left;
    bool flipped_up;
} ScLoupeLayout;

typedef struct {
    double x;
    double y;
} ScPoint;

typedef struct {
    int x;
    int y;
    int width;
    int height;
} ScRect;

typedef struct {
    bool visible;
    double cx;
    double cy;
    double angle_deg;
    double length;
    double half_thickness;
} ScRuler;

ScRect sc_normalize_rect(double x1, double y1, double x2, double y2, int max_w, int max_h);

/* Map a rectangle from a logical (widget / overlay) coordinate space of logical_w x logical_h
 * into the physical pixel space of a pixbuf_w x pixbuf_h pixbuf (HiDPI scale compensation).
 * The result is expanded outward to whole pixels and clamped to the pixbuf bounds.
 * Works in either direction (pass physical dims as "logical" to map physical -> logical). */
ScRect sc_scale_rect_to_pixbuf(ScRect logical_rect, int logical_w, int logical_h, int pixbuf_w, int pixbuf_h);

bool sc_polygon_bbox(const ScPoint *pts, size_t count, int max_w, int max_h, ScRect *out_rect);

bool sc_point_in_polygon(double px, double py, const ScPoint *pts, size_t count);

void sc_compute_arrow_wings(
    double x1,
    double y1,
    double x2,
    double y2,
    double stroke_width,
    ScPoint *out_left,
    ScPoint *out_right
);

ScRuler sc_fit_ruler_to_canvas(int canvas_w, int canvas_h, bool visible, double angle_deg);

bool sc_point_inside_ruler(double px, double py, const ScRuler *ruler);

ScPoint sc_snap_point_to_ruler(double px, double py, const ScRuler *ruler, double snap_threshold);

double sc_distance_to_segment(double px, double py, double ax, double ay, double bx, double by);

bool sc_hit_test_annotation(
    double px,
    double py,
    ScToolKind kind,
    const ScPoint *pts,
    size_t count,
    double threshold
);

#define SC_LAUNCHER_WIDTH 460
#define SC_LAUNCHER_HEIGHT 200
#define SC_EDITOR_MIN_WIDTH 560
#define SC_EDITOR_MIN_HEIGHT 380
#define SC_EDITOR_CHROME_W 48
#define SC_EDITOR_CHROME_H 136

void sc_compute_window_size(
    int image_w,
    int image_h,
    int workarea_w,
    int workarea_h,
    int *out_w,
    int *out_h
);

const char *sc_snip_mode_to_string(ScSnipMode mode);
bool sc_snip_mode_from_string(const char *str, ScSnipMode *out_mode);

double sc_text_font_size(double stroke_width);
double sc_step_badge_radius(double stroke_width);
int sc_count_step_items(const ScToolKind *kinds, size_t count);
int sc_step_number_at_index(const ScToolKind *kinds, size_t count, size_t index);
bool sc_color_is_light(double r, double g, double b);

ScLoupeLayout sc_compute_loupe_layout(
    double cursor_x,
    double cursor_y,
    int viewport_w,
    int viewport_h,
    int loupe_w,
    int loupe_h,
    int offset_px
);
void sc_format_hex_rgb(unsigned char r, unsigned char g, unsigned char b, char *out, size_t out_size);

void sc_beautify_init_defaults(ScBeautifyConfig *cfg);
void sc_compute_beautify_dimensions(
    int image_w,
    int image_h,
    const ScBeautifyConfig *cfg,
    int *out_w,
    int *out_h
);

#endif /* SNIPCLIP_GEOMETRY_H */
