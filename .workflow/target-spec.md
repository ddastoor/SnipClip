# Target Feature Specification

do them all but don't break any existing functionality !!!

Implement all 8 new features below across BOTH surfaces of SnipClip — (A) the Native C11 + GTK 3 + Cairo desktop application (`native/`, `packaging/`, `scripts/`) and (B) the React 19 + TypeScript + Vite 6 Web Workbench (`src/`, `tests/`) — while preserving 100% of existing functionality, CLI flags, shortcuts, UI geometry, Debian packaging rules, and existing automated test assertions (`SPEC.md` & `todo.md` invariants):

1. **Text Callout Tool & Auto-Incrementing Step Badges (`1`, `2`, `3`)**:
   - Extend `ScToolKind` (`native/include/geometry.h`) and `AnnotationTool` (`src/utils/snipEngine.ts`) with `Text` (`SC_TOOL_TEXT`) and `Step` (`SC_TOOL_STEP`).
   - **Text Tool**: Click on the editor canvas to place crisp text callouts rendered with Pango/Cairo in `native/src/editor_canvas.c` (using existing `gtk+-3.0` linkage; zero new shared-library `Depends`) and HTML5 Canvas 2D text in `src/components/SnipStudio.tsx`, honoring active ink color, stroke-width-scaled font size, `sc_hit_test_annotation` / `hitTestAnnotation` eraser support, Undo/Redo stacks, Crop flattening, and PNG/JPEG/Clipboard export.
   - **Step Badge Tool**: Single-click places an auto-incrementing numbered circle badge (`1`, `2`, `3`, ...) in the active ink color with contrasting numeral text; badge numbering derives cleanly from active step items so Undo, Eraser, and Clear Ink keep sequence numbers consistent.
   - Keep the native annotation toolbar inside `annot_scroll` (`GtkScrolledWindow` with `GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER`) and hidden in launcher mode.

2. **Offline "Text Actions" (OCR Extraction + 1-Click Sensitive Text Auto-Redact)**:
   - **Native C11/GTK 3**: Add a pure-C11 TSV bounding-box parser and sensitive-pattern detector (emails, phone numbers, IPv4 addresses, API/bearer token patterns) linked into `-lm`-only `test_snipclip_native`, plus editor **Text Actions** (`Copy All Text` & `Auto-Redact Sensitive Text`) invoking optional `tesseract` CLI on the flattened PNG via `g_spawn_sync` `argv[]` (never `sh -c`; add `tesseract-ocr` to `.deb` `Recommends` only, never `Depends`; show clean non-crashing status/dialog feedback if `tesseract` is absent). Auto-redact pushes Undo-able redact regions onto the canvas.
   - **Web Workbench**: Mirror **Text Actions** (`Copy All Text` and `Auto-Redact Sensitive Text`) in `src/utils/snipEngine.ts` and `src/components/SnipStudio.tsx` over captured simulated desktop window text / canvas OCR regions with Undo/Redo support and honest `navigator.clipboard` fallback handling.

3. **Capture Overlay `8x` Pixel Loupe Magnifier & Live `#HEX` Color Picker**:
   - In `native/src/overlay.c` and `src/components/SnipStudio.tsx`, render a cursor-following `8x` magnified pixel loupe crosshair HUD (auto-flipping near viewport edges) showing physical `(X, Y)` coordinates, live drag `W x H px` dimensions, and hovered pixel `#RRGGBB` color swatch + hex label.
   - Pressing `C` while hovering in the active capture overlay copies `#RRGGBB` to the clipboard (`GtkClipboard` + `wl-copy`/`xclip` on Linux; `navigator.clipboard.writeText` with honest fallback banner on Web) and reports/completes cleanly without breaking `Escape` or Right-Click cancellation.

4. **Pin Snip Always-on-Top (`Ctrl+P` Floating Reference Window)**:
   - **Native GTK 3**: Add a `Pin` editor action and `Ctrl+P` shortcut (and include `Ctrl+P` in reserved editor shortcut checks) that spawns an undecorated `gtk_window_set_keep_above(..., TRUE)` floating reference window displaying the flattened snip with left-drag move, scroll-wheel zoom (`25%–400%`), `Alt+Scroll` opacity (`20%–100%`), `Ctrl+C` copy, and `Escape` / close button dismissal without destroying the main SnipClip window.
   - **Web Workbench**: Mirror `Pin` (`Ctrl/Cmd+P` + toolbar button) in `src/components/SnipStudio.tsx` with a draggable, zoomable, opacity-adjustable floating reference card inside the Studio.

5. **"Beautify" Presentation Frame (Padding, Rounded Corners & Drop Shadow)**:
   - Add a non-destructive **Beautify** toggle (with clean backdrop/padding style support) in both `native/src/editor_canvas.c` (`main.c` toolbar) and `src/components/SnipStudio.tsx` that renders the snip centered inside configurable/preset padding with rounded corners and a soft Cairo / Canvas 2D drop shadow in live preview, `Copy`, and `Save PNG` / `Save JPEG` output.

6. **On-Screen QR Code Scanner & 1-Click Copy**:
   - **Native GTK 3**: Add a `Scan QR` editor action invoking optional `zbarimg --quiet --raw` via `g_spawn_sync` `argv[]` (`zbar-tools` in `.deb` `Recommends` only, never `Depends`) and surfacing decoded text/URLs with a 1-click Copy action (or a clean non-fatal notice when `zbarimg` is missing or no QR code is present).
   - **Web Workbench**: Mirror `Scan QR` in `src/components/SnipStudio.tsx` (with deterministic support for QR payloads in the simulated desktop / uploaded images and honest copy feedback).

7. **XDG Autostart Toggle & GDBus `StatusNotifierItem` Tray Indicator for `--background` Mode**:
   - **Native C11/GTK 3**:
     - Implement pure-C11/POSIX XDG autostart management (`$XDG_CONFIG_HOME/autostart/snipclip.desktop` with `Exec=snipclip --background`, atomic `0700`/`0600` write and clean removal, tested in `-lm`-only `test_snipclip_native`) wired to a `"Start in background at login"` toggle inside the `⋯` overflow popover in `native/src/main.c`.
     - Implement an asynchronous GIO/GDBus `org.kde.StatusNotifierItem` background tray module for `--background` mode (actions for New Snip, Open Window, Quit SnipClip) that degrades silently with zero `stderr` errors when no `StatusNotifierWatcher` is present on D-Bus and adds **zero** `libappindicator` shared-library `Depends`.
   - **Web Workbench**: Expose matching background autostart / tray indicator simulation state and controls in the Web Workbench UI.

8. **Compact Launcher Snip / Screen-Record Mode Toggle (`.mp4` / `.webm` / `.gif`)**:
   - **Native GTK 3**: Add a compact Snip / Record mode switch in the launcher (`native/src/main.c`) that records a selected region or screen via optional `wf-recorder` / `ffmpeg` (`argv[]` spawn only; add `ffmpeg, wf-recorder` to `.deb` `Recommends` only, never `Depends`) with an active recording timer + `Stop & Save` flow and a clean modal fallback dialog when no recorder helper is installed.
   - **Web Workbench**: Mirror the Snip / Record toggle in `src/components/SnipStudio.tsx` with simulated canvas recording (`MediaRecorder` with deterministic `jsdom`-safe fallback) and `Stop & Save` download.

**Mandatory Non-Regression Guardrails (MUST NOT BREAK)**:
- `/usr/bin/snipclip` must remain a stripped 64-bit C11 ELF binary with **zero** `.py` files in the `.deb` and unchanged shared-library `Depends` (`libc6 (>= 2.35), libgtk-3-0t64 | libgtk-3-0, libglib2.0-0t64 | libglib2.0-0, libcairo2, libx11-6`); all optional CLI helpers (`tesseract-ocr`, `zbar-tools`, `ffmpeg`, `wf-recorder`) go strictly into `Recommends`.
- Preserve `dpkg-deb -Zxz --uniform-compression --root-owner-group --build` and `</dev/null >/dev/null 2>&1 || true` on every `DEBIAN/postinst` and `DEBIAN/postrm` command in `scripts/build-deb.sh`, and update `.deb` file-tree UI/tests cleanly if new packaged files are added or keep the 16-file layout intact.
- Preserve exact compact launcher geometry (`SC_LAUNCHER_WIDTH = 460`, `SC_LAUNCHER_HEIGHT = 200`, `launcher_min_w <= 460`, `editor_min_w <= 600` in `--print-ui-metrics` under `Xvfb` and `460x200` on `snip-launcher-window` in Web).
- Keep `native/build/test_snipclip_native` pure C11/POSIX linked with `-lm` ONLY (zero GTK/GLib/X11 headers in `geometry.*`, `display_detect.*`, `config_store.*`, or any new pure-C helper modules linked into `test_snipclip_native`).
- Probe Wayland/X11 sockets strictly via `stat()` + `S_ISSOCK()` (never `connect()`).
- Keep all 14 existing `data-testid` hooks, all existing CLI flags (`--help`, `--version`, `--detect-display`, `--print-ui-metrics`, `--mode`, `--delay`, `--shortcut`, `--capture-now`, `--background`), all 10 existing tools, ruler, crop, `25%–400%` zoom, and 5-way artifact parity (`bash ./scripts/build-deb.sh` syncing `VERSION`, `native/include/snipclip_version.h`, `public/releases/*.deb`, `public/releases/SHA256SUMS`, and `src/data/releaseInfo.json`) 100% green, with zero `console.error` calls in Vitest.
