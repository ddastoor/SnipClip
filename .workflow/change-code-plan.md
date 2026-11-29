# SnipClip Scoped Architecture & Implementation Plan (All 8 Features)

This plan specifies the complete, non-regressive architecture to implement Features 1–8 across both **Surface A (Native C11 + GTK 3 + Cairo + GIO)** and **Surface B (Web Workbench React 19 + TypeScript + Vite 6)** while preserving 100% of existing behavior, CLI contracts, compact geometry (`460×200` launcher / `<=600` editor minimum width), Debian packaging constraints, and automated tests.

---

## Section 1: Scoped Architecture Plan & Minimal File Change List

### A. Native C11 / GTK 3 / Cairo / GIO Architecture

To preserve the strict separation between pure-C11 logic (`-lm`-only unit test target `native/build/test_snipclip_native`) and GTK 3/GIO desktop code (`native/build/snipclip` and `native/build/test_editor_gtk`), native changes are partitioned cleanly into two layers:

1. **Pure-C11 / POSIX Layer (ZERO GTK, GLib, Pango, GIO, or X11 headers; links with `-lm` ONLY)**
   - **`native/include/geometry.h` & `native/src/geometry.c`**:
     - Extend `ScToolKind` with `SC_TOOL_TEXT = 10` and `SC_TOOL_STEP = 11`.
     - Add pure-C helpers for text font sizing (`sc_text_font_size`), step badge radius (`sc_step_badge_radius`), active step re-sequencing (`sc_count_step_items`, `sc_step_number_at_index`), luminance contrast check (`sc_color_is_light`), `8x` capture loupe edge-flipping layout (`ScLoupeLayout`, `sc_compute_loupe_layout`, `sc_format_hex_rgb`), and Beautify padded canvas sizing (`ScBeautifyStyle`, `ScBeautifyConfig`, `sc_beautify_init_defaults`, `sc_compute_beautify_dimensions`).
     - Keep existing `sc_hit_test_annotation` signature unchanged; `SC_TOOL_TEXT` uses its two-point bounding box `[pts[0], pts[1]]`, and `SC_TOOL_STEP` uses its center point `pts[0]` with `count == 1`.
   - **`native/include/ocr_redact.h` & `native/src/ocr_redact.c`** *(new pure-C11 module)*:
     - Implement Tesseract TSV (`--psm 6 tsv`) line-oriented parser (`sc_ocr_parse_tsv`) collecting word boxes (`level == 5`, valid geometry & confidence), line-aware plain-text joining (`sc_ocr_join_text`), and sensitive-pattern matching (`sc_ocr_find_sensitive_matches`) covering emails, phone numbers, IPv4 addresses, and API/bearer/JWT tokens (including multi-token `"Bearer <token>"` adjacency on the same line).
     - Implement `sc_qr_parse_raw_output` for cleaning `zbarimg --quiet --raw` output lines and classifying URL vs text payloads.
   - **`native/include/autostart.h` & `native/src/autostart.c`** *(new pure-C11 module)*:
     - Implement XDG autostart path resolution (`$XDG_CONFIG_HOME/autostart/snipclip.desktop`, falling back to `$HOME/.config/autostart/snipclip.desktop`, ignoring relative `XDG_CONFIG_HOME`), state inspection (`sc_autostart_is_enabled`), and atomic `0700`/`0600` write (`Exec=snipclip --background`) or clean `unlink()` removal (`sc_autostart_set_enabled`), matching `config_store.c` safety guarantees (never writes to `stdout`/`stderr`).
   - **`native/include/recorder.h` & `native/src/recorder.c`** *(new pure-C11 module)*:
     - Implement `ScRecordFormat` (`mp4`, `webm`, `gif`), backend selection (`sc_recorder_select_backend` preferring `wf-recorder` on Wayland and `ffmpeg` on X11), even-dimension clamping (`sc_recorder_even_rect` for `yuv420p` encoders), and safe `argv[]` construction (`sc_recorder_build_argv`, zero shell interpolation).
   - **`native/tests/test_native.c`**:
     - Add unit tests for `SC_TOOL_TEXT`/`SC_TOOL_STEP` geometry & step numbering, `sc_compute_loupe_layout` edge auto-flipping, `sc_compute_beautify_dimensions`, TSV OCR parsing + sensitive-pattern bounding boxes, QR payload sanitization, XDG autostart atomic create/remove/permissions, and recorder backend/`argv[]` generation.

2. **GTK 3 / Cairo / Pango / GIO Layer (Desktop Binary + Xvfb GTK Test)**
   - **`native/include/editor_canvas.h` & `native/src/editor_canvas.c`**:
     - Add `char *text` ownership to `ScStrokeItem` (cloned/freed across undo/redo snapshots).
     - Render `SC_TOOL_TEXT` via PangoCairo (`<pango/pangocairo.h>`, already included in `gtk+-3.0` linkage -> zero new `.deb` `Depends`) honoring active ink color and stroke-scaled font size, measuring exact bounding box `(pts[0], pts[1])` for `sc_hit_test_annotation` eraser hit-testing. On realized widget left-click in `SC_TOOL_TEXT`, pop up an anchored `GtkPopover` with `GtkEntry` (`Enter` confirms, `Esc` cancels); also expose programmatic `sc_editor_add_text_annotation` for tests.
     - Render `SC_TOOL_STEP` on single left-click (no drag required) as filled ink circle + contrasting `1`, `2`, `3` numeral derived dynamically from active `SC_TOOL_STEP` entries in `items[]` (keeping Undo, Eraser, Clear Ink, and post-Crop numbering consistent).
     - Add `sc_editor_add_redact_rects` pushing a single undo snapshot for 1-click Auto-Redact.
     - Add non-destructive Beautify state (`ScBeautifyConfig`) rendered around the canvas in live preview (with pointer offset compensation so annotations hit exact image coords) and in `sc_editor_render_pixbuf()` (gradient backdrop, soft Cairo rounded drop shadow, rounded clip), while `sc_editor_apply_crop` crops the unframed image (`sc_editor_render_unframed_pixbuf`).
   - **`native/include/capture_backend.h` & `native/src/capture_backend.c`**:
     - Add `sc_copy_text_to_clipboard` (`GtkClipboard` UTF-8 text + non-blocking `wl-copy` / `xclip -selection clipboard -i` daemon pipe, reusing `SIGPIPE` protection).
   - **`native/include/overlay.h` & `native/src/overlay.c`**:
     - Queue redraw on pointer hover (`has_pointer`) and render the `8x` nearest-neighbor pixel loupe HUD via `sc_compute_loupe_layout`, showing physical `(X, Y)` coords, drag `W x H px`, color swatch, and `#RRGGBB`.
     - Handle `C` key press to copy `#RRGGBB` cleanly to clipboard and show an in-HUD `"Copied #RRGGBB"` confirmation + optional status callback without disturbing `Escape` or Right-Click cancellation.
     - Add `sc_launch_region_overlay` so Screen-Record mode can pick a screen `ScRect` using the same overlay.
   - **`native/include/pin_window.h` & `native/src/pin_window.c`** *(new GTK 3 module)*:
     - Implement undecorated `gtk_window_set_keep_above(..., TRUE)` floating reference window with left-drag move (`gtk_window_begin_move_drag`), scroll zoom (`25%–400%`), `Alt+Scroll` opacity (`20%–100%`), `Ctrl+C` copy, and `Escape` / close button dismissal independent of main window lifecycle.
   - **`native/include/tray_sni.h` & `native/src/tray_sni.c`** *(new GIO/GDBus module)*:
     - Implement non-blocking async `org.kde.StatusNotifierItem` + `com.canonical.dbusmenu` (`New Snip`, `Open Window`, `Quit SnipClip`) activated in `--background` mode; ignores absent `StatusNotifierWatcher` or absent session bus silently with zero `stderr` noise and zero `libappindicator` `Depends`.
   - **`native/src/main.c`**:
     - Expand `tool_btns` to `12`, add `Text` and `Step` buttons, `Text Actions` popover (`Copy All Text`, `Auto-Redact Sensitive Text`), `Scan QR` button, and `Beautify` toggle/style button inside `annot_bar` (within `annot_scroll`, hidden in launcher mode).
     - Add `Pin` button + `Ctrl+P` shortcut (and add `GDK_KEY_p` to `is_reserved_editor_chord`).
     - Add `"Start in background at login"` check button inside the `⋯` overflow popover wired to `autostart.c`, and attach `ScTraySni` in `--background` mode.
     - Add compact `Snip | Rec` mode switch in `cmd_bar`; in Record mode swap `delay_combo` in-place for `record_format_combo` (`MP4`/`WebM`/`GIF`) so `launcher_min_w <= 460` and `editor_min_w <= 600` stay invariant, spawn `wf-recorder`/`ffmpeg` via `g_spawn_async_with_pipes` (`argv[]` only), display elapsed timer + `Stop & Save` control, and show a clean modal fallback dialog if no recorder helper is installed.
   - **`native/tests/test_editor_gtk.c`**:
     - Add Xvfb tests for `SC_TOOL_TEXT`, `SC_TOOL_STEP` numbering across Undo/Eraser/Clear Ink, `sc_editor_add_redact_rects`, and `sc_editor_set_beautify` padded dimensions/rendering.
   - **`native/Makefile` & `scripts/build-deb.sh`**:
     - Wire new C modules into `APP_SRCS` / `TEST_SRCS` in `native/Makefile`.
     - Add `tesseract-ocr, zbar-tools, ffmpeg, wf-recorder` strictly to `RECOMMENDS_LIST` in `scripts/build-deb.sh` without modifying `DEPENDS_LIST`, `postinst`, `postrm`, `dpkg-deb -Zxz`, or the 16-file payload layout.

### B. Web Workbench TypeScript / React Architecture

To keep `src/components/SnipStudio.tsx` modular, focused utilities and subcomponents are extracted cleanly:

1. **`src/utils/snipEngine.ts`** *(shared core types & pure math/logic)*:
   - Extend `AnnotationTool` with `Text = 'text'` and `Step = 'step'`, and `AnnotationOperation` with `text?: string`.
   - Add pure functions: `stepBadgeRadius`, `textCalloutFontSize`, `getContrastingTextColor`, `computeStepNumbers`, `computeLoupeLayout`, `formatHexRgb`, `BeautifyStyle`, `BeautifyConfig`, `DEFAULT_BEAUTIFY_CONFIG`, `computeBeautifiedDimensions`.
   - Reserve `Ctrl+P` (without Alt/Shift) in `validateRecordedShortcut` while keeping `Ctrl+Alt+P` preset valid.
   - Keep `LinuxBinarySet` and `detectLinuxDisplaySession` signatures untouched so all existing presets and tests remain compatible.
2. **`src/utils/ocrRedact.ts`** *(new pure-TS module)*:
   - Mirror C `ocr_redact.c`: `parseOcrTsv`, `joinOcrWords`, `findSensitiveOcrRegions` (emails, phones, IPv4, API/bearer/JWT tokens), and `parseQrPayload`.
3. **`src/utils/canvasEffects.ts`** *(new Canvas 2D rendering & recording helper module)*:
   - Implement `drawTextAnnotation`, `drawStepBadgeAnnotation`, `renderBeautifiedCanvas` (backdrop gradient, rounded corner clip, soft drop shadow), `sampleCanvasPixelHex`, `drawLoupeMagnifierPatch`, and `createSimulatedRecordingBlob` (`MediaRecorder` + `canvas.captureStream` with deterministic `jsdom`-safe `.mp4`/`.webm`/`.gif` Blob fallback).
4. **`src/utils/desktopScene.ts`**:
   - Keep `DESKTOP_WIDTH` (`1120`), `DESKTOP_HEIGHT` (`620`), and all `SIMULATED_WINDOWS` dimensions/titles intact.
   - Add realistic sensitive telemetry line in `winInstaller` and a crisp visual QR pattern in `winNotes`, exporting `getSimulatedDesktopTextRegions` and `getSimulatedDesktopQrRegions` so OCR text actions, auto-redact, and QR scanning work deterministically in both real browsers and `jsdom`.
5. **`src/components/CaptureOverlay.tsx`** *(new component)*:
   - Encapsulates `capture-overlay-canvas` rendering, `8x` pixel loupe HUD (`capture-loupe-hud`), live `(X, Y)` / `W×H` / `#RRGGBB` swatch, and `C` key hex copy with honest clipboard fallback.
6. **`src/components/PinnedSnipCard.tsx`** *(new component)*:
   - Encapsulates the draggable, zoomable (`25%–400%`), opacity-adjustable (`20%–100%` via slider & `Alt+Wheel`), copyable, dismissible floating reference card.
7. **`src/components/SnipStudio.tsx`**:
   - Integrates `Text` + `Step` tools + inline `TextCalloutPopover`, `Text Actions` (`Copy All Text` & `Auto-Redact Sensitive Text`), `Scan QR` with 1-click copy, `Beautify` toggle/style/padding controls, `Pin` (`Ctrl/Cmd+P`) with `PinnedSnipCard`, XDG Autostart + `StatusNotifierItem` tray simulation in `⋯` settings popover, and compact `Snip | Record` toggle + format selector + timer + `Stop & Save` flow while keeping all 14 existing `data-testid` selectors and `460×200` launcher geometry intact.
8. **`src/utils/snipEngine.test.ts` & `tests/web-workbench.test.tsx`**:
   - Expand pure engine unit tests and Vitest/RTL UI tests covering all 8 features with zero `console.error` calls.

---

## Section 2: Exact File Paths, Module Exports & Function/Type/API Signatures

### Native C11 / GTK 3 Files

#### 1. `native/include/geometry.h` & `native/src/geometry.c` (Pure C11, `-lm` only)
```c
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
```

#### 2. `native/include/ocr_redact.h` & `native/src/ocr_redact.c` (New pure C11, `-lm` only)
```c
#ifndef SNIPCLIP_OCR_REDACT_H
#define SNIPCLIP_OCR_REDACT_H

#include <stdbool.h>
#include <stddef.h>
#include "geometry.h"

#define SC_OCR_WORD_MAX 128

typedef struct {
    int page_num;
    int block_num;
    int par_num;
    int line_num;
    int word_num;
    int conf;
    ScRect bounds;
    char text[SC_OCR_WORD_MAX];
} ScOcrWord;

typedef enum {
    SC_SENSITIVE_EMAIL = 0,
    SC_SENSITIVE_PHONE = 1,
    SC_SENSITIVE_IPV4 = 2,
    SC_SENSITIVE_TOKEN = 3
} ScOcrSensitiveKind;

typedef struct {
    ScOcrSensitiveKind kind;
    ScRect bounds;
    char token[SC_OCR_WORD_MAX];
} ScOcrSensitiveMatch;

size_t sc_ocr_parse_tsv(const char *tsv, ScOcrWord *out_words, size_t max_words);
size_t sc_ocr_join_text(const ScOcrWord *words, size_t word_count, char *out_buf, size_t buf_size);
size_t sc_ocr_find_sensitive_matches(
    const ScOcrWord *words,
    size_t word_count,
    int image_w,
    int image_h,
    ScOcrSensitiveMatch *out_matches,
    size_t max_matches
);
bool sc_ocr_is_email(const char *s);
bool sc_ocr_is_phone(const char *s);
bool sc_ocr_is_ipv4(const char *s);
bool sc_ocr_is_api_token(const char *s);
bool sc_qr_parse_raw_output(const char *raw_stdout, char *out_payload, size_t out_size, bool *out_is_url);

#endif
```

#### 3. `native/include/autostart.h` & `native/src/autostart.c` (New pure C11/POSIX, `-lm` only)
```c
#ifndef SNIPCLIP_AUTOSTART_H
#define SNIPCLIP_AUTOSTART_H

#include <stdbool.h>
#include <stddef.h>

bool sc_autostart_resolve_path_custom(
    const char *xdg_config_home,
    const char *home,
    char *out,
    size_t out_size
);
bool sc_autostart_default_path(char *out, size_t out_size);
bool sc_autostart_is_enabled(const char *desktop_file_path);
bool sc_autostart_set_enabled(const char *desktop_file_path, bool enabled);

#endif
```

#### 4. `native/include/recorder.h` & `native/src/recorder.c` (New pure C11, `-lm` only)
```c
#ifndef SNIPCLIP_RECORDER_H
#define SNIPCLIP_RECORDER_H

#include <stdbool.h>
#include <stddef.h>
#include "display_detect.h"
#include "geometry.h"

typedef enum {
    SC_RECORD_MP4 = 0,
    SC_RECORD_WEBM = 1,
    SC_RECORD_GIF = 2
} ScRecordFormat;

typedef enum {
    SC_REC_NONE = 0,
    SC_REC_WF_RECORDER = 1,
    SC_REC_FFMPEG = 2
} ScRecorderBackend;

const char *sc_record_format_to_string(ScRecordFormat fmt);
const char *sc_record_format_ext(ScRecordFormat fmt);
bool sc_record_format_from_string(const char *str, ScRecordFormat *out_fmt);
ScRecorderBackend sc_recorder_select_backend(
    ScDisplayProtocol proto,
    ScHasBinaryFn has_bin_fn,
    void *user_data
);
ScRect sc_recorder_even_rect(ScRect r, int max_w, int max_h);
size_t sc_recorder_build_argv(
    ScRecorderBackend backend,
    ScRecordFormat fmt,
    const ScRect *region,
    const char *x11_display,
    const char *output_path,
    const char **out_argv,
    size_t max_args,
    char *scratch,
    size_t scratch_sz
);

#endif
```

#### 5. `native/include/editor_canvas.h` & `native/src/editor_canvas.c`
Add alongside existing exports (preserving all existing functions):
```c
void sc_editor_add_text_annotation(ScEditorCanvas *ed, double x, double y, const char *text);
void sc_editor_add_step_annotation(ScEditorCanvas *ed, double x, double y);
void sc_editor_add_redact_rects(ScEditorCanvas *ed, const ScRect *rects, size_t count);
void sc_editor_set_beautify(ScEditorCanvas *ed, const ScBeautifyConfig *cfg);
void sc_editor_get_beautify(const ScEditorCanvas *ed, ScBeautifyConfig *out_cfg);
GdkPixbuf *sc_editor_render_unframed_pixbuf(const ScEditorCanvas *ed);
```

#### 6. `native/include/capture_backend.h` & `native/src/capture_backend.c`
Add:
```c
bool sc_copy_text_to_clipboard(const char *text, const ScDisplaySession *session);
```

#### 7. `native/include/overlay.h` & `native/src/overlay.c`
Add alongside existing `sc_launch_capture_overlay` (preserving its exact signature):
```c
typedef void (*ScColorCopiedFn)(const char *hex_color, void *user_data);
typedef void (*ScRegionSelectedFn)(ScRect physical_region, void *user_data);

void sc_overlay_set_color_copied_callback(ScColorCopiedFn cb, void *user_data);
void sc_launch_region_overlay(
    GdkPixbuf *desktop_pixbuf,
    int origin_x,
    int origin_y,
    bool fullscreen_default,
    ScRegionSelectedFn on_selected,
    ScSnipCancelledFn on_cancelled,
    void *user_data
);
```

#### 8. `native/include/pin_window.h` & `native/src/pin_window.c` (New GTK 3 module)
```c
#ifndef SNIPCLIP_PIN_WINDOW_H
#define SNIPCLIP_PIN_WINDOW_H

#include <gtk/gtk.h>
#include "display_detect.h"

typedef struct ScPinWindow ScPinWindow;
typedef void (*ScPinClosedFn)(ScPinWindow *pin, void *user_data);

ScPinWindow *sc_pin_window_new(
    GdkPixbuf *pixbuf,
    const ScDisplaySession *session,
    ScPinClosedFn on_closed,
    void *user_data
);
void sc_pin_window_destroy(ScPinWindow *pin);

#endif
```

#### 9. `native/include/tray_sni.h` & `native/src/tray_sni.c` (New GIO/GDBus module)
```c
#ifndef SNIPCLIP_TRAY_SNI_H
#define SNIPCLIP_TRAY_SNI_H

#include <stdbool.h>

typedef struct ScTraySni ScTraySni;

typedef struct {
    void (*on_new_snip)(void *user_data);
    void (*on_open_window)(void *user_data);
    void (*on_quit)(void *user_data);
} ScTrayCallbacks;

ScTraySni *sc_tray_sni_new(const ScTrayCallbacks *cbs, void *user_data);
bool sc_tray_sni_is_registered(const ScTraySni *tray);
void sc_tray_sni_free(ScTraySni *tray);

#endif
```

#### 10. `native/src/main.c`, `native/Makefile`, `scripts/build-deb.sh`
- `native/src/main.c`: Extend `ScApp` with `tool_btns[SC_TOOL_COUNT]`, `text_actions_btn`, `scan_qr_btn`, `beautify_btn`, `beautify_style_combo`, `pin_btn`, `autostart_check`, `tray_sni`, `pinned_windows` list, `record_mode_btn` / `snip_mode_btn`, `record_format_combo`, `record_stop_btn`, `record_timer_lbl`, `record_pid`, `record_tmp_path`, `record_timer_id`, `record_elapsed_sec`, `record_fmt`. Extend `is_reserved_editor_chord` with `GDK_KEY_p`.
- `native/Makefile`: Add `src/ocr_redact.c src/autostart.c src/recorder.c` to `APP_SRCS` & `TEST_SRCS`; add `src/pin_window.c src/tray_sni.c` to `APP_SRCS`.
- `scripts/build-deb.sh`: Update `RECOMMENDS_LIST` only with `, tesseract-ocr, zbar-tools, ffmpeg, wf-recorder`.

---

### Web Workbench TypeScript / React Files

#### 1. `src/utils/snipEngine.ts`
- `AnnotationTool`: add `Text = 'text'`, `Step = 'step'`.
- `AnnotationOperation`: add `text?: string`.
- Exports:
  - `export type BeautifyStyle = 'ocean' | 'sunset' | 'slate' | 'mint';`
  - `export interface BeautifyConfig { enabled: boolean; padding: number; cornerRadius: number; style: BeautifyStyle; }`
  - `export const DEFAULT_BEAUTIFY_CONFIG: BeautifyConfig`
  - `export interface LoupeLayout { boxX: number; boxY: number; boxW: number; boxH: number; flippedLeft: boolean; flippedUp: boolean; }`
  - `export function textCalloutFontSize(strokeWidth: number): number`
  - `export function stepBadgeRadius(strokeWidth: number): number`
  - `export function getContrastingTextColor(hexColor: string): '#0f172a' | '#ffffff'`
  - `export function computeStepNumbers(annotations: ReadonlyArray<AnnotationOperation>): Map<string, number>`
  - `export function formatHexRgb(r: number, g: number, b: number): string`
  - `export function computeLoupeLayout(cursorX: number, cursorY: number, viewportW: number, viewportH: number, loupeW?: number, loupeH?: number, offsetPx?: number): LoupeLayout`
  - `export function computeBeautifiedDimensions(imageWidth: number, imageHeight: number, cfg: BeautifyConfig): { width: number; height: number }`
  - Update `validateRecordedShortcut`: reject `Ctrl+P` (`ctrlOrMeta && !alt && !shift && normalizedKey === 'P'`) while preserving `Ctrl+Alt+P`.

#### 2. `src/utils/ocrRedact.ts` *(new pure-TS module)*
```ts
export interface OcrWordBox {
  pageNum: number;
  blockNum: number;
  parNum: number;
  lineNum: number;
  wordNum: number;
  conf: number;
  x: number;
  y: number;
  width: number;
  height: number;
  text: string;
}

export type SensitivePatternKind = 'email' | 'phone' | 'ipv4' | 'token';

export interface SensitiveOcrMatch {
  kind: SensitivePatternKind;
  text: string;
  bounds: RectBounds;
}

export interface QrScanResult {
  found: boolean;
  payload: string;
  isUrl: boolean;
}

export function parseOcrTsv(tsv: string): OcrWordBox[];
export function joinOcrWords(words: ReadonlyArray<OcrWordBox>): string;
export function findSensitiveOcrRegions(
  words: ReadonlyArray<OcrWordBox>,
  maxWidth: number,
  maxHeight: number
): SensitiveOcrMatch[];
export function parseQrPayload(rawOutput: string): QrScanResult;
```

#### 3. `src/utils/canvasEffects.ts` *(new browser Canvas 2D helper module)*
```ts
export type RecordFormat = 'mp4' | 'webm' | 'gif';

export function drawTextAnnotation(ctx: CanvasRenderingContext2D, op: AnnotationOperation): void;
export function drawStepBadgeAnnotation(
  ctx: CanvasRenderingContext2D,
  op: AnnotationOperation,
  stepNumber: number
): void;
export function renderBeautifiedCanvas(
  source: HTMLCanvasElement,
  cfg: BeautifyConfig
): HTMLCanvasElement;
export function sampleCanvasPixelHex(canvas: HTMLCanvasElement, x: number, y: number): string;
export function drawLoupeMagnifierPatch(
  targetCanvas: HTMLCanvasElement,
  sourceCanvas: HTMLCanvasElement,
  pxX: number,
  pxY: number,
  zoomFactor?: number
): void;
export function createSimulatedRecordingBlob(
  canvas: HTMLCanvasElement | null,
  format: RecordFormat
): Promise<{ blob: Blob; filenameExt: string; mimeType: string }>;
```

#### 4. `src/utils/desktopScene.ts`
```ts
export interface DesktopTextRegion {
  x: number;
  y: number;
  width: number;
  height: number;
  text: string;
  lineIndex: number;
}

export interface DesktopQrRegion {
  x: number;
  y: number;
  width: number;
  height: number;
  payload: string;
}

export function getSimulatedDesktopTextRegions(
  version: string,
  protocol: DisplayProtocol,
  desktopName: string,
  captureDriver: string
): DesktopTextRegion[];

export function getSimulatedDesktopQrRegions(version: string): DesktopQrRegion[];
```

#### 5. `src/components/CaptureOverlay.tsx` *(new component)*
```ts
export interface CaptureOverlayProps {
  simulatedDesktop: HTMLCanvasElement;
  snipMode: SnipMode;
  onChangeMode: (mode: SnipMode) => void;
  onCancel: () => void;
  onCaptureRect: (rect: RectBounds) => void;
  onCaptureWindow: (win: SimulatedWindow) => void;
  onCaptureFullscreen: () => void;
  onCaptureFreeform: (points: Point2D[]) => void;
  onColorCopied: (hex: string, clipboardSucceeded: boolean) => void;
}
export const CaptureOverlay: React.FC<CaptureOverlayProps>;
```

#### 6. `src/components/PinnedSnipCard.tsx` *(new component)*
```ts
export interface PinnedSnipState {
  id: string;
  dataUrl: string;
  width: number;
  height: number;
  zoom: number;
  opacity: number;
  x: number;
  y: number;
}

export interface PinnedSnipCardProps {
  pinned: PinnedSnipState;
  onUpdate: (updater: (prev: PinnedSnipState) => PinnedSnipState) => void;
  onCopy: () => Promise<void> | void;
  onClose: () => void;
}
export const PinnedSnipCard: React.FC<PinnedSnipCardProps>;
```

#### 7. `src/components/SnipStudio.tsx`
- Maintains `SnipStudioProps` (`version`, `debFilename`, `sessionInfo`) unchanged.
- Adds states/handlers for `Text`/`Step`, `Text Actions`, `Beautify`, `Scan QR`, `PinnedSnipCard`, `autostartEnabled`/`trayIndicatorEnabled`, and `Record` mode (`mp4`/`webm`/`gif`).

---

## Section 3: Exact UI `data-testid` Selectors

### Preserved Existing `data-testid` Hooks (ALL 14 MUST REMAIN UNCHANGED)
- `capture-overlay-canvas` (`src/components/CaptureOverlay.tsx` rendered inside `SnipStudio.tsx`)
- `snip-launcher-window` (`src/components/SnipStudio.tsx`)
- `snip-editor-window` (`src/components/SnipStudio.tsx`)
- `copy-snip-button` (`src/components/SnipStudio.tsx`)
- `save-snip-button` (`src/components/SnipStudio.tsx`)
- `editor-zoom-level` (`src/components/SnipStudio.tsx`)
- `snip-editor-canvas` (`src/components/SnipStudio.tsx`)
- `detected-protocol-value` (`src/components/DisplayDetectionPanel.tsx`)
- `detected-source-value` (`src/components/DisplayDetectionPanel.tsx`)
- `detected-capture-driver` (`src/components/DisplayDetectionPanel.tsx`)
- `detected-clipboard-driver` (`src/components/DisplayDetectionPanel.tsx`)
- `github-releases-link` (`src/components/DebReleaseSection.tsx`)
- `copy-fallback-status` (`src/components/DebReleaseSection.tsx`)
- `synced-deb-filename` (`src/components/DebReleaseSection.tsx`)

### New `data-testid` Hooks for Features 1–8
| Feature | Element | `data-testid` |
|---|---|---|
| 1. Text & Step Tools | Text annotation button | `tool-text-button` |
| 1. Text & Step Tools | Step badge annotation button | `tool-step-button` |
| 1. Text & Step Tools | Inline text input popover | `text-callout-popover` |
| 1. Text & Step Tools | Text callout `<input>` | `text-callout-input` |
| 1. Text & Step Tools | Confirm text button | `text-callout-submit` |
| 1. Text & Step Tools | Cancel text button | `text-callout-cancel` |
| 2. Offline Text Actions | Text Actions menu trigger | `text-actions-toggle` |
| 2. Offline Text Actions | Text Actions menu popover | `text-actions-menu` |
| 2. Offline Text Actions | Copy All Text button | `ocr-copy-all-button` |
| 2. Offline Text Actions | Auto-Redact Sensitive Text button | `ocr-auto-redact-button` |
| 2. Offline Text Actions | OCR copy/redaction status | `ocr-fallback-status` |
| 3. `8x` Pixel Loupe & `#HEX` | Loupe HUD container | `capture-loupe-hud` |
| 3. `8x` Pixel Loupe & `#HEX` | `8x` zoomed pixel grid canvas | `capture-loupe-canvas` |
| 3. `8x` Pixel Loupe & `#HEX` | `(X, Y)` coordinate readout | `capture-loupe-coords` |
| 3. `8x` Pixel Loupe & `#HEX` | Live `W × H px` readout | `capture-loupe-dims` |
| 3. `8x` Pixel Loupe & `#HEX` | `#RRGGBB` swatch + hex label | `capture-loupe-hex` |
| 3. `8x` Pixel Loupe & `#HEX` | `C` copy / fallback notice | `capture-loupe-status` |
| 4. Pin Always-on-Top | Pin toolbar button | `pin-snip-button` |
| 4. Pin Always-on-Top | Floating reference card | `pinned-reference-card` |
| 4. Pin Always-on-Top | Card drag handle | `pinned-card-drag-handle` |
| 4. Pin Always-on-Top | Card zoom readout (`25%–400%`) | `pinned-card-zoom` |
| 4. Pin Always-on-Top | Card zoom in button | `pinned-card-zoom-in` |
| 4. Pin Always-on-Top | Card zoom out button | `pinned-card-zoom-out` |
| 4. Pin Always-on-Top | Card opacity slider (`20–100`) | `pinned-card-opacity` |
| 4. Pin Always-on-Top | Card opacity `%` readout | `pinned-card-opacity-value` |
| 4. Pin Always-on-Top | Card Copy button | `pinned-card-copy` |
| 4. Pin Always-on-Top | Card Close button | `pinned-card-close` |
| 5. Beautify Frame | Beautify toggle button | `beautify-toggle-button` |
| 5. Beautify Frame | Beautify style `<select>` | `beautify-style-select` |
| 5. Beautify Frame | Beautify padding `<input type="range">` | `beautify-padding-range` |
| 6. QR Scanner | Scan QR toolbar button | `scan-qr-button` |
| 6. QR Scanner | QR scan result container | `qr-scan-result` |
| 6. QR Scanner | Decoded QR payload text | `qr-decoded-text` |
| 6. QR Scanner | 1-click Copy QR button | `qr-copy-button` |
| 6. QR Scanner | QR copy fallback / empty status | `qr-copy-fallback` |
| 7. Autostart & Tray | Autostart checkbox in `⋯` menu | `autostart-toggle` |
| 7. Autostart & Tray | Autostart `.desktop` path hint | `autostart-desktop-path` |
| 7. Autostart & Tray | Tray indicator toggle in `⋯` menu | `tray-indicator-toggle` |
| 7. Autostart & Tray | Simulated SNI tray pill trigger | `tray-indicator-pill` |
| 7. Autostart & Tray | Simulated tray popover menu | `tray-indicator-menu` |
| 7. Autostart & Tray | Tray `New Snip` button | `tray-action-new-snip` |
| 7. Autostart & Tray | Tray `Open Window` button | `tray-action-open-window` |
| 7. Autostart & Tray | Tray `Quit SnipClip` button | `tray-action-quit` |
| 8. Snip / Record Toggle | `Snip` mode toggle button | `mode-toggle-snip` |
| 8. Snip / Record Toggle | `Record` mode toggle button | `mode-toggle-record` |
| 8. Snip / Record Toggle | Recording format `<select>` | `record-format-select` |
| 8. Snip / Record Toggle | Primary `Record` button | `start-record-button` |
| 8. Snip / Record Toggle | Live recording timer (`MM:SS`) | `recording-timer` |
| 8. Snip / Record Toggle | `Stop & Save` button | `stop-record-button` |

---

## Section 4: Verified Build & Test Commands

- **Fast build, packaging sync & typecheck**:
  ```bash
  npm run build:deb && npm run lint && npm run build
  ```
  - Executes `scripts/build-deb.sh` (syncs `VERSION`, `native/include/snipclip_version.h`, compiles `native/build/snipclip` + `-lm`-only `native/build/test_snipclip_native`, runs `make -C native test`, packages `public/releases/snipclip_<ver>_<arch>.deb` with `-Zxz`, updates `SHA256SUMS` & `src/data/releaseInfo.json`), then runs `tsc --noEmit` and `vite build`.
- **Full native C11, headless GTK/Xvfb, ELF/.deb, TypeScript engine & UI suites**:
  ```bash
  npm test
  npm run test:ui
  ```
  - `npm test` (`scripts/run-tests.sh`) runs all 6 stages:
    1. `make -C native test` (`test_snipclip_native`, `-lm`-only)
    2. `xvfb-run -a -s "-screen 0 1920x1080x24" make -C native test-gtk` (`test_editor_gtk`)
    3. `python3 -m unittest discover -s linux/tests -p "test_*.py" -v` (ELF64, `ldd`, GLIBC ceiling, `--version`, `--help`, `--detect-display`, `--print-ui-metrics`, `-Zxz`, `control`, `md5sums`, `postinst`/`postrm`, X11 hotkey collision)
    4. `npx --yes tsx --test src/utils/snipEngine.test.ts`
    5. `npm run test:ui` (`vitest run` with zero `console.error` tolerance)
    6. `npm run lint` (`tsc --noEmit`)

### Implementation Pitfalls to Avoid
- **Compiler sysroot & `-lm`-only rule**: `gcc` targets the configured sysroot; never add headers like `<gtk/gtk.h>` or `<glib.h>` to `geometry.*`, `display_detect.*`, `config_store.*`, `ocr_redact.*`, `autostart.*`, or `recorder.*`.
- **Launcher & editor width metrics**: Place new editor-only annotation/OCR/QR/Beautify buttons inside `annot_scroll` (`GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER`), and in Record mode swap `delay_combo` in-place for `record_format_combo` so `launcher_min_w <= 460` and `editor_min_w <= 600` hold under `Xvfb`.
- **GDBus silence**: `tray_sni.c` and `global_hotkey.c` must use `G_DBUS_CALL_FLAGS_NO_AUTO_START` + `GCancellable` and swallow errors silently so `--background` under `Xvfb` (even with no D-Bus session or no `StatusNotifierWatcher`) emits zero `stderr` messages.
- **`jsdom` canvas stub**: `tests/setup.ts` stubs `getContext('2d')` with zeroed `getImageData` and omits `MediaRecorder`/`captureStream`; keep Web OCR, QR scanning, loupe sampling, and screen-recording fallback completely safe when `getImageData` is all-zeros or `MediaRecorder` is undefined, emitting zero `console.error` calls.
- **`LinuxBinarySet` compatibility**: Do not add required keys to `LinuxBinarySet` in `snipEngine.ts` so existing callers in `snipEngine.test.ts` and `DisplayDetectionPanel.tsx` keep compiling unchanged.

---

## Section 5: `## Acceptance Checklist`

## Acceptance Checklist

### Feature 1: Text Callout Tool & Auto-Incrementing Step Badges (`1`, `2`, `3`)
- [x] Extend `ScToolKind` (`native/include/geometry.h`) with `SC_TOOL_TEXT`, `SC_TOOL_STEP` and `AnnotationTool` (`src/utils/snipEngine.ts`) with `Text`, `Step`.
- [x] Native `editor_canvas.c` renders Text callouts via Pango/Cairo using existing `gtk+-3.0` linkage (zero new `.deb` `Depends`), honoring active ink color, stroke-width-scaled font size, eraser hit-testing, Undo/Redo, Crop flattening, and PNG/JPEG/Clipboard export.
- [x] Web `SnipStudio.tsx` renders Canvas 2D Text callouts via inline `text-callout-popover` (`tool-text-button`), honoring color, font size, `hitTestAnnotation`, Undo/Redo, Crop flattening, and export.
- [x] Single-click `Step` badge places auto-incrementing numbered circles (`1`, `2`, `3`, ...) with contrasting numeral color, derived cleanly from active step items so Undo, Eraser, and Clear Ink keep numbering consistent on both Native and Web.
- [x] Native Text & Step toolbar buttons reside inside `annot_scroll` (`GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER`) and stay hidden in launcher mode.

### Feature 2: Offline "Text Actions" (OCR Extraction + 1-Click Sensitive Text Auto-Redact)
- [x] Pure-C11 `ocr_redact.c` parses Tesseract TSV word boxes and detects emails, phone numbers, IPv4 addresses, and API/bearer/JWT tokens, linked into `-lm`-only `test_snipclip_native`.
- [x] Native editor provides `Copy All Text` & `Auto-Redact Sensitive Text` invoking `tesseract` via `g_spawn_sync` `argv[]` (never `sh -c`), pushing atomic undoable `SC_TOOL_REDACT` boxes and showing non-crashing feedback when `tesseract` is missing.
- [x] `tesseract-ocr` added strictly to `RECOMMENDS_LIST` in `scripts/build-deb.sh` (never `DEPENDS_LIST`).
- [x] Web `ocrRedact.ts` + `SnipStudio.tsx` mirror `Copy All Text` and `Auto-Redact Sensitive Text` (`text-actions-toggle`, `ocr-copy-all-button`, `ocr-auto-redact-button`) with Undo/Redo and honest `navigator.clipboard.writeText` fallback (`ocr-fallback-status`).

### Feature 3: Capture Overlay `8x` Pixel Loupe Magnifier & Live `#HEX` Color Picker
- [x] Native `overlay.c` + pure-C `sc_compute_loupe_layout` render a cursor-following `8x` nearest-neighbor magnified pixel loupe HUD auto-flipping near edges, showing `(X, Y)`, drag `W x H px`, color swatch, and `#RRGGBB`.
- [x] Pressing `C` in active native overlay copies `#RRGGBB` to clipboard (`GtkClipboard` + `wl-copy`/`xclip`) and reports cleanly without breaking `Escape` or Right-Click cancel.
- [x] Web `CaptureOverlay.tsx` mirrors `8x` pixel loupe (`capture-loupe-hud`, `capture-loupe-canvas`, `capture-loupe-coords`, `capture-loupe-hex`) and `C` key `#RRGGBB` copy with honest `navigator.clipboard.writeText` fallback (`capture-loupe-status`) and intact `Escape` cancel.

### Feature 4: Pin Snip Always-on-Top (`Ctrl+P` Floating Reference Window)
- [x] Native `pin_window.c` + `main.c` add `Pin` action and `Ctrl+P` shortcut (and add `GDK_KEY_p` to `is_reserved_editor_chord`), opening an undecorated `gtk_window_set_keep_above(..., TRUE)` reference window with left-drag move, `25%–400%` scroll zoom, `Alt+Scroll` `20%–100%` opacity, `Ctrl+C` copy, and `Escape`/close dismissal without closing main SnipClip.
- [x] Web `PinnedSnipCard.tsx` + `SnipStudio.tsx` mirror `Pin` (`pin-snip-button`, `Ctrl/Cmd+P`) with a draggable, zoomable, opacity-adjustable, copyable, dismissible floating card (`pinned-reference-card`).

### Feature 5: "Beautify" Presentation Frame (Padding, Rounded Corners & Drop Shadow)
- [x] Pure-C11 `sc_compute_beautify_dimensions` and `editor_canvas.c` implement non-destructive Beautify toggle & backdrop styles with configurable/preset padding, rounded corners, and soft Cairo drop shadow reflected in live preview, `Copy`, `Save PNG`/`JPEG`, and `Pin` while keeping Crop non-corrupted.
- [x] Web `canvasEffects.ts` + `SnipStudio.tsx` mirror Beautify toggle/style/padding controls (`beautify-toggle-button`, `beautify-style-select`, `beautify-padding-range`) in live canvas preview, `Copy`, `Save PNG`/`JPEG`, and `Pin`.

### Feature 6: On-Screen QR Code Scanner & 1-Click Copy
- [x] Native `main.c` + `ocr_redact.c` add `Scan QR` invoking optional `zbarimg --quiet --raw` via `g_spawn_sync` `argv[]` (`zbar-tools` in `.deb` `Recommends` only), surfacing decoded text/URL with 1-click Copy or clean non-fatal notice when `zbarimg`/QR is absent.
- [x] Web `SnipStudio.tsx` + `desktopScene.ts` mirror `Scan QR` (`scan-qr-button`, `qr-scan-result`, `qr-decoded-text`, `qr-copy-button`) with deterministic simulated desktop / uploaded image QR support and honest clipboard fallback (`qr-copy-fallback`).

### Feature 7: XDG Autostart Toggle & GDBus `StatusNotifierItem` Tray Indicator
- [x] Pure-C11/POSIX `autostart.c` manages `$XDG_CONFIG_HOME/autostart/snipclip.desktop` (`Exec=snipclip --background`, atomic `0700`/`0600` write, clean unlink), tested in `-lm`-only `test_snipclip_native` and wired to `"Start in background at login"` in the `⋯` popover.
- [x] Asynchronous GIO/GDBus `tray_sni.c` exposes `org.kde.StatusNotifierItem` + `com.canonical.dbusmenu` (`New Snip`, `Open Window`, `Quit SnipClip`) in `--background` mode, degrading silently with zero `stderr` when `StatusNotifierWatcher` is absent and adding zero `libappindicator` `Depends`.
- [x] Web `SnipStudio.tsx` exposes matching autostart toggle (`autostart-toggle`) and simulated `StatusNotifierItem` tray indicator controls (`tray-indicator-toggle`, `tray-indicator-pill`, `tray-action-new-snip`, `tray-action-open-window`, `tray-action-quit`).

### Feature 8: Compact Launcher Snip / Screen-Record Mode Toggle (`.mp4` / `.webm` / `.gif`)
- [x] Native pure-C11 `recorder.c` + `main.c` add compact Snip/Record toggle, `.mp4`/`.webm`/`.gif` format selector, optional `wf-recorder`/`ffmpeg` `argv[]` spawn (`ffmpeg, wf-recorder` in `.deb` `Recommends` only), active recording timer + `Stop & Save` flow, and clean modal fallback dialog when no recorder is installed.
- [x] Web `SnipStudio.tsx` + `canvasEffects.ts` mirror compact Snip/Record toggle (`mode-toggle-snip`, `mode-toggle-record`), format selector (`record-format-select`), `Record` (`start-record-button`), live timer (`recording-timer`), and `Stop & Save` (`stop-record-button`) download with `jsdom`-safe deterministic fallback.

### Mandatory Non-Regression Guardrails
- [x] `/usr/bin/snipclip` remains a stripped 64-bit C11 ELF binary with zero `.py` files in `.deb` and unchanged `Depends` (`libc6 (>= 2.35), libgtk-3-0t64 | libgtk-3-0, libglib2.0-0t64 | libglib2.0-0, libcairo2, libx11-6`); `tesseract-ocr`, `zbar-tools`, `ffmpeg`, `wf-recorder` are strictly in `Recommends`.
- [x] `scripts/build-deb.sh` preserves `dpkg-deb -Zxz --uniform-compression --root-owner-group --build`, `</dev/null >/dev/null 2>&1 || true` on every `DEBIAN/postinst`/`postrm` command, and the 16-file `.deb` layout.
- [x] Compact launcher & editor metrics remain intact (`SC_LAUNCHER_WIDTH = 460`, `SC_LAUNCHER_HEIGHT = 200`, `launcher_min_w <= 460`, `editor_min_w <= 600` in `--print-ui-metrics` under `Xvfb`, and `460x200` on `snip-launcher-window` in Web).
- [x] `native/build/test_snipclip_native` remains pure C11/POSIX linked with `-lm` ONLY (zero GTK/GLib/X11 headers in `geometry.*`, `display_detect.*`, `config_store.*`, `ocr_redact.*`, `autostart.*`, `recorder.*`).
- [x] Wayland/X11 socket probing uses `stat()` + `S_ISSOCK()` strictly (never `connect()`).
- [x] All 14 existing `data-testid` hooks, all existing CLI flags, all 10 existing tools, ruler, crop, `25%–400%` zoom, and 5-way artifact parity (`bash ./scripts/build-deb.sh`) remain 100% passing with zero `console.error` calls in Vitest.
