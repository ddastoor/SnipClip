<!-- spec-baseline-commit: 4d292c40a5fc73a719238f8482221328f4423282 -->
# SnipClip — Exhaustive "As-Is" System Specification (`v2.2.0`)

> **Document Scope & Ground-Truth Guarantee**: This specification documents the exact, verified **as-is** implementation of the `ddastoor/SnipClip` repository (`main`, version `2.2.0`, baseline commit `4d292c40a5fc73a719238f8482221328f4423282`). Every file path, C struct, GTK widget hierarchy, TypeScript symbol, CLI flag, GDBus call, Debian packaging rule, environment variable, CI workflow, and test assertion below has been verified directly against source files in the repository.

---

## Table of Contents

1. [System Overview & Purpose](#1-system-overview--purpose)
2. [Tech Stack, Runtime & Dependencies](#2-tech-stack-runtime--dependencies)
3. [Repository Structure & Module Inventory](#3-repository-structure--module-inventory)
4. [System Architecture & Execution Lifecycle](#4-system-architecture--execution-lifecycle)
5. [Data Architecture, Schemas & State Management](#5-data-architecture-schemas--state-management)
6. [Interfaces, APIs, Routes, CLI & UI Surface](#6-interfaces-apis-routes-cli--ui-surface)
7. [Core Domain Logic, Algorithms & Workflows](#7-core-domain-logic-algorithms--workflows)
8. [Authentication, Authorization & Security Controls](#8-authentication-authorization--security-controls)
9. [External Integrations & Third-Party Services](#9-external-integrations--third-party-services)
10. [Configuration, Environment Variables & Feature Flags](#10-configuration-environment-variables--feature-flags)
11. [Error Handling, Resilience & Observability](#11-error-handling-resilience--observability)
12. [Build, Tooling, Testing & CI/CD Pipeline](#12-build-tooling-testing--cicd-pipeline)
13. [Known Constraints, Quirk Behaviors & Technical Debt](#13-known-constraints-quirk-behaviors--technical-debt)

---

## 1. System Overview & Purpose

**SnipClip** brings the **Microsoft Windows 11 Snipping Tool** workflow to Debian-based Linux distributions (**Debian 12 Bookworm**, **Debian 13 Trixie**, **Ubuntu 22.04 / 24.04 / 24.10 / 25.04**, **Kubuntu**, **Linux Mint 21/22**, **Pop!\_OS**, **Kali Linux**, **Zorin OS**, and **MX Linux**) with zero command-line configuration required for end users.

The repository implements a **dual-surface architecture** synchronized to a single semantic version (`VERSION` = `2.2.0`):

1. **Native Compiled Linux Desktop Application (`native/`, `packaging/`, `scripts/`)**:
   - Produces a stripped 64-bit C11 ELF executable (`/usr/bin/snipclip`, `182,488` bytes, compiled from 13 C11 modules in `native/src/*.c` with GTK 3, Pango/Cairo, GdkPixbuf, GIO/GDBus, and `libX11`) packaged inside an `xz`-compressed Debian binary archive (`snipclip_2.2.0_amd64.deb`, `81,272` bytes).
   - **Zero interpreted or extra shared-library runtime dependencies**: `/usr/bin/snipclip` contains no Python, Node.js, Electron, `libappindicator`, `libtesseract`, `libzbar`, or `libavcodec` linkage; optional CLI integrations (`tesseract-ocr`, `zbar-tools`, `ffmpeg`, `wf-recorder`) reside strictly in `.deb` `Recommends`, and `python3` is used only at build time (`scripts/generate_icons.py`) and in the integration test suite (`linux/tests/test_native_elf_and_deb.py`).
   - **Automatic GUI Startup Display Detection & 1:1 Capture Plan**: Prior to calling `gtk_init_check()`, the binary executes a 7-tier cascade across `XDG_SESSION_TYPE`, `WAYLAND_DISPLAY`, `DISPLAY`, `loginctl`, `$XDG_RUNTIME_DIR/wayland-*` (or `/run/user/<uid>/wayland-*`), and `/tmp/.X11-unix/X*` sockets, bootstraps `GDK_BACKEND` / `WAYLAND_DISPLAY` / `XDG_RUNTIME_DIR` / `DISPLAY`, reconciles against the live `GdkDisplay` runtime type (`GdkWaylandDisplay` vs `GdkX11Display`), and executes `sc_wayland_capture_plan()` matching the reported `capture_driver` 1:1.
   - **Complete Snipping, Annotation, Presentation, OCR/QR, Background Tray & Recording UX**: Opens in a compact **`460×200` px** launcher window (with a `Snip` / `Rec` toggle swapping `delay_combo` and `record_format_combo` in-place to keep `launcher_min_w <= 460`) or starts resident and hidden via `--background` with XDG autostart management (`$XDG_CONFIG_HOME/autostart/snipclip.desktop`) and an async GDBus `org.kde.StatusNotifierItem` tray indicator; persists user preferences (`snip_mode`, `delay_seconds`, `custom_shortcut`) atomically in `$XDG_CONFIG_HOME/snipclip/config.ini`; registers system-wide `PrintScreen` and custom capture hotkeys via X11 `XGrabKey` and async Wayland `org.freedesktop.portal.GlobalShortcuts`; provides **4 snip modes** (`Rectangle`, `Window`, `Fullscreen`, `Freeform` lasso) with an `8×` cursor-following **Pixel Loupe** HUD (`C` to copy `#RRGGBB`), HiDPI scaling (`sc_scale_rect_to_pixbuf`), and multi-monitor fullscreen (`GDK_FULLSCREEN_ON_ALL_MONITORS`); **12 canvas tools** (`Pen`, `Highlighter`, `Eraser`, `Rect`, `Ellipse`, `Line`, `Arrow`, Pango/Cairo `Text`, auto-incrementing `Step` badges, `Redact`, `Pixelate`/`Blur`, `Crop`); a draggable/rotatable **graduated Ruler** (`0°–180°` in native C with straight-edge stroke snapping); **Zoom** (`25%–400%`); **40-step Undo/Redo**; offline **Text Actions** (`Copy All Text` & sensitive `Auto-Redact` via optional `tesseract`); **Scan QR** (via optional `zbarimg`); non-destructive **Beautify** presentation frame (`Ocean`, `Sunset`, `Slate`, `Mint` gradients, rounded corners, soft drop shadow); **Always-on-Top Pin (`Ctrl+P`)** floating reference windows; dual-layer **Clipboard persistence** (`GtkClipboard` + `wl-copy` or `xclip`); **PNG/JPEG export**; and region/fullscreen **Screen Recording** (`.mp4`, `.webm`, `.gif` via optional `wf-recorder` or `ffmpeg`).

2. **Interactive React 19 + TypeScript Web Workbench (`src/`, `tests/`, `index.html`, `public/`)**:
   - A client-side Vite 6 Single-Page Application (SPA) styled with Tailwind CSS v4 that runs completely in the browser with **zero backend server**.
   - Provides three interactive sections verified by an automated 31-test Vitest + React Testing Library suite (`tests/web-workbench.test.tsx`):
     1. **Snipping Studio (`src/components/SnipStudio.tsx`, `CaptureOverlay.tsx`, `PinnedSnipCard.tsx`)**: A live HTML5 `<canvas>` simulation of the `460×200` launcher (including `Snip`/`Record` mode, `.mp4`/`.webm`/`.gif` recording timer, `Stop & Save`, XDG autostart toggle, and simulated `StatusNotifierItem` tray pill), simulated `1120×620` Debian 12 desktop (`src/utils/desktopScene.ts`), fullscreen capture overlay with `8×` pixel loupe & `C` `#HEX` copy, all 4 snip modes, delay countdowns, all 12 annotation tools (`Text` callout popover + auto-incrementing `Step` badges), `Text Actions` (`Copy All Text` & `Auto-Redact Sensitive Text`), `Scan QR`, `Beautify` frame + style/padding controls, `Pin` (`Ctrl/Cmd+P`) floating reference card, ruler (angle slider `0°–179°` and wheel `±5°` rotation), crop, `25%–400%` zoom (`Ctrl/Cmd+Wheel` + toolbar buttons), 30-step undo/redo, `localStorage`-backed shortcuts, honest clipboard export feedback, and PNG/JPEG download toggle.
     2. **Display Detection Explorer (`src/components/DisplayDetectionPanel.tsx`)**: Interactive simulator for testing how session environment variables (`XDG_SESSION_TYPE`, `WAYLAND_DISPLAY`, `DISPLAY`, `XDG_CURRENT_DESKTOP`) and 6 optional helper toggles (`xdg-desktop-portal`, `grim`, `wl-copy`, `xclip`, `spectacle`, `gnome-screenshot`) resolve SnipClip's startup capture and clipboard pipeline, coupled live to the Snipping Studio's simulated desktop.
     3. **Debian Package & GitHub Release Showcase (`src/components/DebReleaseSection.tsx`)**: Displays canonical `ddastoor/SnipClip` `src/data/releaseInfo.json` metadata, outbound links to [`github.com/ddastoor/SnipClip/releases`](https://github.com/ddastoor/SnipClip/releases), interactive GitHub tag-to-`.deb` version sync preview, inspectable `DEBIAN/control` / verbatim `?raw` `release-deb.yml` / 16-file `.deb` file tree tabs, and a magic-byte verified (`!<arch>\n` + `debian-binary`) `.deb` and `SHA256SUMS` downloader (`src/utils/debDownload.ts`) backed by embedded base64 (`debBase64`) with static `/releases/snipclip_2.2.0_amd64.deb` fallback.

---

## 2. Tech Stack, Runtime & Dependencies

### 2.1 Toolchain & Library Versions: Local / CI Host vs. Official Release Container

| Layer / Component | Local / Ubuntu 24.04-Base Host (Verified As-Is) | Official Release Container (`.github/workflows/release-deb.yml`) | Role in SnipClip |
| :--- | :--- | :--- | :--- |
| **Operating System** | Ubuntu `24.04` / Zorin OS (`amd64`) | `debian:bookworm` (Debian 12, `amd64`) | Build & test host OS |
| **C Compiler** | `gcc` `13.3.0` (`-std=c11 -O2 -Wall -Wextra -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2`) | `gcc` `12.2.0` (Debian Bookworm `build-essential`) | Compiles `native/build/snipclip`, `test_snipclip_native`, and `test_editor_gtk` |
| **Build Automation** | GNU Make `4.3`, `pkg-config`, `binutils` (`strip`, `ar`, `objdump`) | GNU Make `4.3`, `pkg-config`, `binutils` | Native C compilation, symbol stripping, ELF/ar inspection |
| **GNU C Library (`libc6`)** | `GLIBC 2.39` (emits `GLIBC_2.38` symbol ceiling in local `.deb`) | `GLIBC 2.36` (enforces `<= GLIBC_2.36` ceiling for multi-distro `.deb` portability) | Standard C / POSIX runtime (`libc.so.6`, `libm.so.6`) |
| **GTK 3 (`gtk+-3.0`)** | `3.24.41` (`libgtk-3-dev` / `libgtk-3-0t64`) | `3.24.38` (`libgtk-3-dev` / `libgtk-3-0`) | Native windowing, widgets, CSS provider, PangoCairo, clipboard, dialogs |
| **GLib / GIO / GDBus (`gio-2.0`)** | `2.80.0` (`libglib2.0-0t64`) | `2.74.6` (`libglib2.0-0`) | Main loop, process spawning, D-Bus Screenshot, GlobalShortcuts & StatusNotifierItem |
| **Cairo & Pango (`cairo`, `pangocairo`)** | `Cairo 1.18.0` (`libcairo2`) | `Cairo 1.16.0` (`libcairo2`) | 2D vector rendering for overlay loupe/cutouts, text/step badges, shapes, ruler, Beautify frame |
| **GdkPixbuf (`gdk-pixbuf-2.0`)** | `2.42.10` | `2.42.10` | Raster pixel buffers, cropping, PNG/JPEG encoding/decoding |
| **X11 Client Library (`x11`)** | `1.8.7` (`libx11-dev` / `libx11-6`) | `1.8.4` (`libx11-dev` / `libx11-6`) | Direct `_NET_CLIENT_LIST_STACKING` window snapping & root `XGrabKey` hotkeys |
| **Debian Packager** | `dpkg-deb` `1.22.x` (forced `-Zxz --uniform-compression`) | `dpkg-deb` `1.21.22` (`-Zxz --uniform-compression`) | Builds `snipclip_2.2.0_amd64.deb` without Ubuntu's default `zstd` compression |
| **Headless X Server** | `Xvfb` + `xauth` | Installed in `.github/workflows/ci.yml` (`ubuntu-latest`); omitted in `debian:bookworm` release container | Executes `make -C native test-gtk`, `--print-ui-metrics`, `--background`, and X11 `XGrabKey` tests |
| **Python** | `Python 3.12` (stdlib only: `zlib`, `struct`, `unittest`, `ctypes`, `xml.etree`) | `Python 3.11.x` (Debian Bookworm `python3`) | Build-time PNG icon generator & 12-test ELF/`.deb` integration runner |
| **Node.js & npm** | Node.js `v22.23.5`, `npm 10.9.9` | Node.js `22` (`actions/setup-node@v4` in `ci.yml`; omitted in `release-deb.yml`) | Web Workbench dev server, production bundle, `node:test`, and `vitest` UI runner |

> [!IMPORTANT]
> **ABI Portability Distinction (`GLIBC_2.38` vs `GLIBC_2.36`)**: Because `public/releases/snipclip_2.2.0_amd64.deb` currently committed in Git (`sha256: 2badbfdc49284dec1a181067abf45f010cba64edfc053d702c4b3795fead4b28`, `81,272` bytes, built `2026-11-30T05:53:27Z`) was built on a `GLIBC 2.39` host with `-D_FORTIFY_SOURCE=2`, `objdump -T` shows its embedded `/usr/bin/snipclip` (`182,488` bytes) references `GLIBC_2.38`. Consequently, the in-repo `.deb` binary executes natively on Ubuntu 24.04+, Zorin OS, Mint 22, and Debian 13+, whereas the official `v2.2.0` GitHub Release `.deb` asset (`81,996` bytes, published at [`github.com/ddastoor/SnipClip/releases/tag/v2.2.0`](https://github.com/ddastoor/SnipClip/releases/tag/v2.2.0)) built by `.github/workflows/release-deb.yml` inside `debian:bookworm` caps symbols at `<= GLIBC_2.36` so it also runs on Debian 12 and Ubuntu 22.04.

### 2.2 Web Workbench `package.json` Dependencies

Manifest metadata (`package.json` lines 1–5): `"name": "snipclip"`, `"private": true`, `"version": "2.2.0"`, `"type": "module"`. No lockfile (`package-lock.json`, `pnpm-lock.yaml`, or `yarn.lock`) is committed to the repository; CI installs via `npm install --no-package-lock --no-audit --no-fund` when `package-lock.json` is absent.

| Category | Package | Version Constraint | Concrete Role in Codebase |
| :--- | :--- | :--- | :--- |
| **Runtime (`dependencies`, L15–19)** | `lucide-react` | `^0.511.0` | Vector toolbar and UI icons across `Header.tsx`, `SnipStudio.tsx`, `PinnedSnipCard.tsx`, `DisplayDetectionPanel.tsx`, and `DebReleaseSection.tsx` |
| **Runtime (`dependencies`, L15–19)** | `react` | `^19.0.0` | UI component rendering (`StrictMode`, hooks, refs, memos) |
| **Runtime (`dependencies`, L15–19)** | `react-dom` | `^19.0.0` | Browser DOM mounting (`createRoot` in `src/main.tsx`) |
| **Dev/Build (`devDependencies`, L20–34)** | `@tailwindcss/vite` | `^4.1.0` | Vite CSS-first Tailwind v4 integration plugin |
| **Dev/Test (`devDependencies`, L20–34)** | `@testing-library/dom` | `^10.4.2` | DOM query/assertion peer dependency for React Testing Library |
| **Dev/Test (`devDependencies`, L20–34)** | `@testing-library/react` | `^16.3.3` | Headless React 19 UI rendering, `fireEvent`, and `cleanup` in `tests/` |
| **Dev/Types (`devDependencies`, L20–34)** | `@types/node` | `^22.14.0` | Node.js ambient TypeScript types (`node:test`, `fs`, `path`, `crypto`) |
| **Dev/Types (`devDependencies`, L20–34)** | `@types/react` | `^19.0.0` | React 19 TypeScript type declarations |
| **Dev/Types (`devDependencies`, L20–34)** | `@types/react-dom` | `^19.0.0` | React DOM TypeScript type declarations |
| **Dev/Build (`devDependencies`, L20–34)** | `@vitejs/plugin-react` | `^4.4.1` | React JSX transform & Fast Refresh plugin for Vite 6 |
| **Dev/Test (`devDependencies`, L20–34)** | `jsdom` | `^31.0.1` | Headless browser DOM runtime for Vitest (`vite.config.ts`) |
| **Dev/Build (`devDependencies`, L20–34)** | `tailwindcss` | `^4.1.0` | Tailwind CSS v4 utility engine (`@import "tailwindcss";` in `src/index.css`) |
| **Dev/Test (`devDependencies`, L20–34)** | `tsx` | `^4.19.0` | TypeScript execution runner for `node:test` (`src/utils/snipEngine.test.ts`) |
| **Dev/Lint (`devDependencies`, L20–34)** | `typescript` | `~5.8.2` | Static typechecker (`tsc --noEmit` via `npm run lint`) |
| **Dev/Build (`devDependencies`, L20–34)** | `vite` | `^6.2.0` | Dev server (`0.0.0.0:3000`) and Rollup static asset bundler (`dist/`) |
| **Dev/Test (`devDependencies`, L20–34)** | `vitest` | `^5.1.1` | Headless UI test runner (`npm run test:ui`) |

### 2.3 Local Debian / Ubuntu `apt` Prerequisites

- **Build & Test Dependencies** (required to compile `native/`, build `.deb`, and run all 6 test stages):
  ```bash
  sudo apt-get update && sudo apt-get install -y \
    build-essential pkg-config libgtk-3-dev libx11-dev \
    dpkg-dev binutils python3 xvfb xauth
  ```
- **End-User `.deb` Runtime `Depends`** (`scripts/build-deb.sh` line 30):
  `libc6 (>= 2.35), libgtk-3-0t64 | libgtk-3-0, libglib2.0-0t64 | libglib2.0-0, libcairo2, libx11-6`
- **End-User `.deb` Runtime `Recommends`** (`scripts/build-deb.sh` line 31):
  `xdg-desktop-portal, xdg-desktop-portal-gtk | xdg-desktop-portal-kde | xdg-desktop-portal-gnome, wl-clipboard, xclip, grim, desktop-file-utils, shared-mime-info, tesseract-ocr, zbar-tools, ffmpeg, wf-recorder`

---

## 3. Repository Structure & Module Inventory

Git tracks **70** files in `HEAD` (`git ls-files`): `scripts/build-deb.sh`, `scripts/generate_icons.py`, and `scripts/run-tests.sh` carry executable file mode **`100755`**, while the remaining `67` source, packaging, test, artifact, and documentation files carry **`100644`**.

```text
SnipClip/
├── .github/
│   └── workflows/
│       ├── ci.yml                          # Push/PR CI on ubuntu-latest: apt deps, Node 22, build-deb.sh, 6-stage run-tests.sh, npm run build
│       └── release-deb.yml                 # Release pipeline in debian:bookworm container: builds ABI-portable .deb + publishes GitHub Release
├── linux/
│   └── tests/
│       ├── __pycache__/                    # [GITIGNORED] Python bytecode cache from unittest runs
│       └── test_native_elf_and_deb.py      # 12-method Python unittest suite verifying ELF64, ldd/GLIBC, CLI, Xvfb 460x200 UI, xz .deb, t64 Depends, optional Recommends, canonical metadata, X11 XGrabKey, and --background SNI D-Bus
├── native/
│   ├── build/                              # [GITIGNORED] Compiled C artifacts: stripped `snipclip` ELF + `test_snipclip_native` + `test_editor_gtk`
│   ├── include/
│   │   ├── autostart.h                     # Pure-C11 XDG autostart API ($XDG_CONFIG_HOME/autostart/snipclip.desktop)
│   │   ├── capture_backend.h               # Screen capture, Wayland interactive window portal, libX11 window enumeration (SC_MAX_WINDOWS=128), image & UTF-8 text clipboard declarations
│   │   ├── config_store.h                  # Pure-C11/POSIX preference store ($XDG_CONFIG_HOME/snipclip/config.ini) for snip_mode, delay_seconds, custom_shortcut
│   │   ├── display_detect.h                # ScDisplayProtocol, ScDisplaySession, 7-tier detector, env bootstrap, GdkDisplay reconciler, 1:1 sc_wayland_capture_plan, JSON serializer, path normalizer
│   │   ├── editor_canvas.h                 # Opaque ScEditorCanvas widget API: 12 tools, text/step/redact helpers, Beautify frame, ruler, zoom, 40-step undo/redo, crop, framed/unframed pixbuf export
│   │   ├── geometry.h                      # Pure math types, sc_normalize_rect, sc_scale_rect_to_pixbuf (HiDPI), 460x200 sizing, step re-sequencing, 8x loupe layout, Beautify dimensions, hit-testing
│   │   ├── global_hotkey.h                 # System-wide hotkey API (X11 XGrabKey + async Wayland org.freedesktop.portal.GlobalShortcuts)
│   │   ├── ocr_redact.h                    # Pure-C11 Tesseract TSV parser, sensitive pattern detector (email/phone/IPv4/token), and zbarimg QR output sanitizer
│   │   ├── overlay.h                       # Fullscreen HiDPI capture overlay API (sc_launch_capture_overlay), 8x loupe C color-copied callback, and sc_launch_region_overlay for recording
│   │   ├── pin_window.h                    # Always-on-top undecorated GTK floating reference window API (ScPinWindow)
│   │   ├── recorder.h                      # Pure-C11 screen-recording format, backend selector (wf-recorder/ffmpeg), even-dimension aligner, and argv[] builder
│   │   ├── snipclip_version.h              # Auto-generated C macros (SNIPCLIP_VERSION="2.2.0", SNIPCLIP_DEB_FILENAME, SNIPCLIP_RELEASE_TAG) synced by scripts/build-deb.sh
│   │   └── tray_sni.h                      # Asynchronous GIO/GDBus org.kde.StatusNotifierItem + com.canonical.dbusmenu tray API
│   ├── src/
│   │   ├── autostart.c                     # Pure-C11/POSIX XDG autostart desktop file reader and atomic 0700/0600 writer/remover
│   │   ├── capture_backend.c               # GDBus XDG Portal Screenshot client, sc_wayland_capture_plan executor, multi-monitor GDK root grab, libX11 stacking query, SIGPIPE-safe wl-copy/xclip image & text pipes
│   │   ├── config_store.c                  # GTK/GLib-free INI parser & atomic writer (0700 parent dirs + 0600 temp file + fsync + rename)
│   │   ├── display_detect.c                # Environment/socket/loginctl cascade, GDK_BACKEND bootstrap, wlroots+grim capture plan, \u00XX-escaped JSON formatter, %f / file:// URI decoder
│   │   ├── editor_canvas.c                 # Cairo + PangoCairo custom GtkDrawingArea annotation engine (Pen..Step/Text/Crop), alpha-preserving pixelate, Beautify rounded/shadow frame, 40-slot undo/redo stacks
│   │   ├── geometry.c                      # Pure C11 math implementation (rect clamp, HiDPI scale, raycast, arrow wings, ruler, step numbering, loupe edge-flip layout, Beautify sizing)
│   │   ├── global_hotkey.c                 # Root XGrabKey across NumLock/CapsLock masks behind X11 error trap + async GDBus GlobalShortcuts session with atomic ref-counted HkBox
│   │   ├── main.c                          # CLI parser (--background, flags), config.ini load/save, GTK startup, 460x200 launcher (Snip/Rec toggle), editor UI, OCR/QR/Pin/Beautify/Autostart/SNI wiring
│   │   ├── ocr_redact.c                    # Pure-C11 Tesseract TSV parser, email/phone/IPv4/token redaction box finder, and zbarimg QR output classifier
│   │   ├── overlay.c                       # Undecorated all-monitors fullscreen Cairo overlay, HiDPI scaling, 8x nearest-neighbor pixel loupe HUD, C hex copy, mode switcher, region-select mode
│   │   ├── pin_window.c                    # Undecorated keep-above GTK reference card (drag move, 25%–400% scroll zoom, Alt+Scroll opacity, Ctrl+C copy, Esc/close dismiss)
│   │   ├── recorder.c                      # Pure-C11 screen-recording format helpers, wf-recorder/ffmpeg backend selection, even-rect alignment, and argv[] builder
│   │   └── tray_sni.c                      # Non-blocking GDBus org.kde.StatusNotifierItem + com.canonical.dbusmenu implementation with silent missing-watcher degradation
│   ├── tests/
│   │   ├── test_editor_gtk.c               # Headless GTK 3 / Cairo / PinWindow test binary (10 functions, 397 runtime CHECK() verifications under Xvfb)
│   │   └── test_native.c                   # Headless pure-C11 unit test binary (12 functions, 326 static assert() statements) linked with -lm only (zero GTK/X11 dependencies)
│   └── Makefile                            # Builds build/snipclip (stripped), build/test_snipclip_native (-lm), and build/test_editor_gtk (test-gtk target)
├── packaging/
│   ├── snipclip.desktop                    # Freedesktop launcher (`Exec=snipclip %f`) + 3 desktop context actions (RectSnip, WindowSnip, FullSnip)
│   ├── snipclip.menu                       # Legacy Debian Menu entry (`Applications/Graphics`, `/usr/bin/snipclip`)
│   └── snipclip.svg                        # Scalable 128x128 vector app icon (dark slate badge #0F172A, dashed cyan frame #38BDF8, white scissors #F8FAFC)
├── public/
│   └── releases/
│       ├── SHA256SUMS                      # Standard sha256sum manifest for snipclip_2.2.0_amd64.deb
│       └── snipclip_2.2.0_amd64.deb        # Built xz-compressed Debian binary package (81,272 bytes) served statically at /releases/snipclip_2.2.0_amd64.deb
├── scripts/
│   ├── build-deb.sh                        # [Mode 100755 in Git] Master release script: syncs VERSION + snipclip_version.h, compiles C, stages .deb, writes SHA256SUMS & releaseInfo.json
│   ├── generate_icons.py                   # [Mode 100755 in Git] Deterministic pure-Python 2x2-supersampled SDF rasterizer generating 16..256px hicolor/pixmap/app PNG icons
│   └── run-tests.sh                        # [Mode 100755 in Git] 6-stage unified test runner: C unit -> Xvfb GTK canvas -> Python ELF/.deb -> TS node:test -> Vitest UI -> tsc --noEmit
├── src/
│   ├── components/
│   │   ├── CaptureOverlay.tsx              # Extracted interactive 1120x620 capture overlay with 8x loupe HUD, live (X,Y)/WxH/#HEX readout, and C hex copy
│   │   ├── DebReleaseSection.tsx           # Web section #debian-package & #github-release: metrics, install commands, tag->version simulator, ?raw release-deb.yml & 16-file tree tabs, .deb download, GitHub Releases link
│   │   ├── DisplayDetectionPanel.tsx       # Web section #display-detection: 5 Linux desktop presets, live env/binary controls, resolved 7-row startup telemetry table
│   │   ├── Header.tsx                      # Sticky top navigation bar (#studio, #display-detection, #debian-package, #github-release), GitHub Releases link + primary Download .deb CTA
│   │   ├── PinnedSnipCard.tsx              # Draggable, zoomable (25%–400%), opacity-adjustable (20%–100% + Alt+Wheel), copyable always-on-top card mirror
│   │   └── SnipStudio.tsx                  # Web section #studio: 460x200 launcher (Snip/Record), 12-tool editor (Text/Step/OCR/QR/Beautify/Pin), autostart/SNI tray simulation, 400% zoom, PNG/JPEG export
│   ├── data/
│   │   └── releaseInfo.json                # Auto-generated 14-key JSON artifact manifest including full base64-encoded .deb payload (`debBase64`, 108,364 chars)
│   ├── utils/
│   │   ├── canvasEffects.ts                # Canvas 2D text callouts, step badges, Beautify gradient/shadow frame, pixel hex sampler, 8x loupe patch, and MediaRecorder/jsdom-fallback screen recorder
│   │   ├── debDownload.ts                  # Base64 decoder, Debian `!<arch>\n` + `debian-binary` magic-byte validator, and Blob download triggers
│   │   ├── desktopScene.ts                 # Procedural 1120x620 Debian 12 desktop wallpaper, 3 windows, deterministic text/QR regions (`getSimulatedDesktopTextRegions`, `getSimulatedDesktopQrRegions`)
│   │   ├── ocrRedact.ts                    # Pure-TS Tesseract TSV parser, email/phone/IPv4/token sensitive matcher, and QR payload parser mirroring native C
│   │   ├── snipEngine.test.ts              # 25-test Node `node:test` suite testing TS geometry/detection/shortcuts/OCR/QR/Beautify/Loupe + 5-way parity across VERSION, C header, ELF, and .deb
│   │   └── snipEngine.ts                   # Pure TypeScript domain engine (3 enums, 16 interfaces, 9 constants, 24 exported functions) mirroring native C logic
│   ├── App.tsx                             # Top-level React state coordinator linking session presets/custom env inputs across SnipStudio, DisplayDetectionPanel, DebReleaseSection, and footer links
│   ├── index.css                           # Tailwind CSS v4 import and custom `@theme` typography tokens (`Plus Jakarta Sans`, `JetBrains Mono`)
│   ├── main.tsx                            # Browser React 19 entry point mounting `<StrictMode><App /></StrictMode>` into `#root`
│   └── vite-env.d.ts                       # Vite client ambient types (`/// <reference types="vite/client" />`) enabling `?raw` asset imports
├── tests/
│   ├── setup.ts                            # Vitest jsdom setup: deterministic CanvasRenderingContext2D & pointer-capture polyfills + strict zero-console.error enforcement
│   └── web-workbench.test.tsx              # 31-test Vitest + React Testing Library UI suite covering all baseline hooks plus all 8 v2.2.0 feature workflows & edge cases
├── dist/                                   # [GITIGNORED] Vite production build output (`dist/index.html`, `dist/assets/*`, copied `public/*`)
├── node_modules/                           # [GITIGNORED] Installed npm packages
├── .env.example                            # Sanitized environment variable reference template (documents runtime/build/CI/Vite variables)
├── .gitignore                              # Ignores node_modules/, dist/, native/build/, __pycache__/, *.py[cod], .DS_Store, *.swp, .env, .env.* (except !.env.example)
├── index.html                              # Vite HTML entry shell loading Google Fonts (`Plus Jakarta Sans`, `JetBrains Mono`) and `/src/main.tsx`
├── metadata.json                           # Sanitized project metadata file (`requestFramePermissions: []`, `majorCapabilities: []`)
├── package.json                            # Web Workbench manifest (`version: "2.2.0"`, `"type": "module"`, 7 npm scripts including `test` and `test:ui`)
├── README.md                               # Public-facing overview, graphical `.deb` install instructions, and build/test quickstart
├── SPEC.md                                 # This exhaustive "As-Is" System Specification
├── todo.md                                 # Actionable continuation tracker, completed roadmap ledger, and guardrails log
├── tsconfig.json                           # TypeScript ~5.8.2 compiler config (`strict: true`, `noEmit: true`, `moduleResolution: "bundler"`, `include: ["src"]`, `@/*` path alias)
├── VERSION                                 # Single-line canonical semantic version source of truth (`2.2.0\n`)
└── vite.config.ts                          # Vite 6 + Vitest config (`react()`, `tailwindcss()`, `@` alias, `port: 3000`, `host: '0.0.0.0'`, `jsdom` test runner)
```

---

## 4. System Architecture & Execution Lifecycle

### 4.1 Component Architecture Diagram

```mermaid
flowchart TD
    subgraph Shared_Truth["Version, Packaging & CI Synchronization"]
        VER["VERSION (2.2.0)"]
        BLD["scripts/build-deb.sh"]
        ICONS["scripts/generate_icons.py"]
        VHDR["native/include/snipclip_version.h"]
        DEB["public/releases/snipclip_2.2.0_amd64.deb"]
        SUMS["public/releases/SHA256SUMS"]
        RJSON["src/data/releaseInfo.json (includes debBase64)"]
        CIYML[".github/workflows/ci.yml"]
        RELYML[".github/workflows/release-deb.yml"]
        TESTSH["scripts/run-tests.sh"]
    end

    subgraph Native_GTK_App["Native Linux Desktop App (/usr/bin/snipclip)"]
        MAIN["native/src/main.c (CLI + GtkWindow + Dialogs + Record)"]
        CFG["native/src/config_store.c (config.ini)"]
        AUTO["native/src/autostart.c (XDG autostart .desktop)"]
        DDET["native/src/display_detect.c (7-Tier Cascade + Plan)"]
        GEOM["native/src/geometry.c (Pure C11 Math, Loupe & Beautify)"]
        OCR["native/src/ocr_redact.c (TSV OCR, Redact & QR Parser)"]
        REC["native/src/recorder.c (wf-recorder / ffmpeg argv Builder)"]
        CAP["native/src/capture_backend.c (Capture + Window Tree + Clipboard)"]
        OVL["native/src/overlay.c (HiDPI Overlay + 8x Pixel Loupe)"]
        ED["native/src/editor_canvas.c (Cairo/Pango Editor + Beautify)"]
        PIN["native/src/pin_window.c (Always-on-Top Pin Window)"]
        HK["native/src/global_hotkey.c (System-Wide Capture Hotkeys)"]
        SNI["native/src/tray_sni.c (GDBus StatusNotifierItem Tray)"]
    end

    subgraph Linux_OS_Interfaces["Linux Desktop & Session Services"]
        PORTAL["GDBus org.freedesktop.portal & StatusNotifierItem"]
        WL_CLI["Optional CLI Helpers (grim, tesseract, zbarimg, wf-recorder, ffmpeg, wl-copy)"]
        X11_LIB["libX11 (_NET_CLIENT_LIST_STACKING + XGrabKey) + GDK Root + xclip"]
        LOGINCTL["systemd loginctl + Wayland/X11 UNIX Sockets"]
    end

    subgraph Web_Workbench["React 19 + Vite 6 Web Workbench (src/)"]
        APP["src/App.tsx"]
        HDR["src/components/Header.tsx"]
        STUDIO["src/components/SnipStudio.tsx"]
        COVL["src/components/CaptureOverlay.tsx"]
        PCARD["src/components/PinnedSnipCard.tsx"]
        DPANEL["src/components/DisplayDetectionPanel.tsx"]
        DEBSEC["src/components/DebReleaseSection.tsx"]
        SENG["src/utils/snipEngine.ts (24 Pure Functions)"]
        WOCR["src/utils/ocrRedact.ts (TSV OCR, Redact & QR)"]
        CEFX["src/utils/canvasEffects.ts (Text, Step, Beautify, Loupe, Record)"]
        DSCENE["src/utils/desktopScene.ts (1120x620 Simulated Desktop)"]
        DDOWN["src/utils/debDownload.ts (ar Magic-Byte Verifier)"]
    end

    VER --> BLD
    ICONS --> BLD
    BLD --> VHDR
    BLD --> DEB
    BLD --> SUMS
    BLD --> RJSON
    CIYML --> BLD
    CIYML --> TESTSH
    RELYML --> BLD

    VHDR --> MAIN
    MAIN --> CFG
    MAIN --> AUTO
    MAIN --> DDET
    MAIN --> GEOM
    MAIN --> OCR
    MAIN --> REC
    MAIN --> CAP
    MAIN --> OVL
    MAIN --> ED
    MAIN --> PIN
    MAIN --> HK
    MAIN --> SNI
    OVL --> GEOM
    OVL --> CAP
    ED --> GEOM
    PIN --> CAP
    CAP --> DDET
    DDET --> LOGINCTL
    CAP --> PORTAL
    CAP --> WL_CLI
    CAP --> X11_LIB
    MAIN --> WL_CLI
    HK --> PORTAL
    HK --> X11_LIB
    SNI --> PORTAL

    RJSON --> APP
    RELYML -. "?raw import" .-> DEBSEC
    DEB -. "Fallback fetch" .-> DDOWN
    APP --> HDR
    APP --> STUDIO
    APP --> DPANEL
    APP --> DEBSEC
    STUDIO --> COVL
    STUDIO --> PCARD
    STUDIO --> SENG
    STUDIO --> WOCR
    STUDIO --> CEFX
    STUDIO --> DSCENE
    COVL --> SENG
    COVL --> CEFX
    COVL --> DSCENE
    DPANEL --> SENG
    DEBSEC --> SENG
    DEBSEC --> DDOWN
    APP --> DDOWN
```

### 4.2 End-to-End Flow A: Native `/usr/bin/snipclip` Startup, Capture/Record, Overlay, Annotation & Export

```mermaid
sequenceDiagram
    actor User
    participant Main as "main.c (ScApp)"
    participant Cfg as "config_store.c / autostart.c"
    participant Detect as "display_detect.c"
    participant GTK as "GTK 3 / GdkDisplay"
    participant Hk as "global_hotkey.c / tray_sni.c"
    participant Cap as "capture_backend.c"
    participant Ovl as "overlay.c (ScOverlayCtx)"
    participant Ed as "editor_canvas.c / pin_window.c"

    User->>Main: Launch /usr/bin/snipclip (App Menu snipclip %f, CLI, or --background)
    Main->>Cfg: sc_config_default_path() + sc_config_load() & sc_autostart_is_enabled()
    Main->>Main: Parse CLI overrides (--mode, --delay, --shortcut, --background) & sc_normalize_launcher_path()
    Main->>Detect: sc_detect_display_session() (env -> loginctl -> UNIX sockets)
    Detect-->>Main: ScDisplaySession (protocol, gdk_backend, capture_driver, clipboard_driver)
    Main->>Detect: sc_bootstrap_display_env(session)
    Main->>GTK: gtk_init_check(argc, argv) + sc_reconcile_with_gdk_backend_name()
    Main->>Ed: sc_editor_canvas_new(on_editor_state_changed, app)
    Main->>Main: build_main_window() -> 460x200 Launcher (hidden when --background)
    Main->>Hk: sc_global_hotkey_new() + sc_global_hotkey_bind() & sc_tray_sni_new() if --background

    alt Record Mode (Snip/Rec Toggle -> Rec)
        User->>Main: Click Record -> select region via sc_launch_region_overlay()
        Main->>Main: Spawn wf-recorder or ffmpeg via g_spawn_async_with_pipes() + 1s timer
        User->>Main: Click Stop & Save -> SIGINT child -> save_recorded_file_dialog()
    else Snip Mode (Click + New or PrintScreen / Custom Shortcut)
        opt Delay > 0s (3s / 5s / 10s; Esc cancels)
            Main->>Main: g_timeout_add(1000, on_countdown_tick) updates button label
        end
        Main->>Main: begin_capture_sequence() hides visible window, pumps GTK events, waits 200ms/40ms settle delay
        alt Wayland + Initial Window Mode (SC_MODE_WINDOW)
            Main->>Cap: sc_capture_wayland_window_interactive() (Interactive Portal)
            alt Portal returns window pixbuf
                Cap-->>Main: Window GdkPixbuf -> on_snip_completed()
            else Cancelled or NULL
                Main->>Cap: Fall through to sc_capture_desktop_pixbuf(session, false, ox, oy)
                Main->>Ovl: sc_launch_capture_overlay() (downgrades Window->Rectangle if window_count == 0)
            end
        else Full-Desktop Grab + Interactive Overlay (with 8x Pixel Loupe & C hex copy)
            Main->>Cap: sc_capture_desktop_pixbuf(session, false, ox, oy)
            opt X11 Session
                Main->>Cap: sc_enumerate_x11_windows(wins, 128)
            end
            Main->>Ovl: sc_launch_capture_overlay(session, desktop, ox, oy, wins, mode)
            Ovl->>User: All-monitors fullscreen Cairo scrim + 8x loupe HUD + C hex copy
            User->>Ovl: Drag Rectangle / Click Window / Freeform Lasso / Fullscreen
            Ovl->>Main: on_snip_completed(cropped_pixbuf, mode, app)
        end
    end

    Main->>Ed: sc_editor_set_pixbuf(editor, captured) + sc_copy_pixbuf_to_clipboard()
    Main->>Main: app_sync_window_mode(app, true) expands window (560x380..80% workarea)
    User->>Ed: Annotate (Pen..Step/Text/Redact/Crop), Beautify, OCR Text Actions, Scan QR, Pin (Ctrl+P)
    User->>Main: Copy (Ctrl+C) or Save (Ctrl+S, PNG/JPEG with Beautify applied)
```

### 4.3 End-to-End Flow B: `scripts/build-deb.sh` 5-Artifact Build & Parity Pipeline

```mermaid
sequenceDiagram
    participant Dev as "Developer / GitHub Actions"
    participant Script as "scripts/build-deb.sh"
    participant Make as "native/Makefile (gcc + strip)"
    participant Icons as "scripts/generate_icons.py"
    participant Dpkg as "dpkg-deb (-Zxz)"
    participant Repo as "Tracked Repository Files"

    Dev->>Script: ./scripts/build-deb.sh [version] (arg1 -> GITHUB_REF_NAME -> VERSION)
    Script->>Script: Strip leading v, validate Debian semver regex, query DEB_ARCH / dpkg --print-architecture
    Script->>Repo: 1. Write VERSION (2.2.0)
    Script->>Repo: 2. Generate native/include/snipclip_version.h (SNIPCLIP_VERSION, SNIPCLIP_DEB_FILENAME)
    Script->>Make: make -C native clean all && make -C native test
    Make-->>Script: Stripped native/build/snipclip ELF64 + passing 326-assertion C unit test run
    Script->>Script: Create STAGE_DIR (mktemp -d), stage /usr/bin/snipclip (0755), .desktop, .menu, .svg
    Script->>Icons: python3 scripts/generate_icons.py STAGE_DIR
    Icons-->>Script: Render 16,24,32,48,64,128,256px RGBA PNGs into hicolor, pixmaps (64px), usr/share/snipclip (128px)
    Script->>Script: Generate canonical ddastoor/SnipClip metainfo.xml, copyright, changelog.Debian.gz, DEBIAN/{control,postinst,postrm,md5sums}
    Script->>Dpkg: 3. dpkg-deb -Zxz --uniform-compression --root-owner-group --build
    Dpkg-->>Repo: public/releases/snipclip_2.2.0_amd64.deb
    Script->>Repo: 4. sha256sum -> public/releases/SHA256SUMS
    Script->>Repo: 5. Base64-encode .deb + metadata -> src/data/releaseInfo.json
```

### 4.4 Detailed Application Lifecycle & Concurrency Model

#### Native GTK 3 Binary (`native/src/main.c`)
1. **Process Identity, `config.ini` Load & Resilient CLI Parsing (`main.c:2293–2369`)**:
   - Sets `g_set_prgname("snipclip")` and `g_set_application_name("SnipClip")` so Wayland compositors and X11 window managers match `StartupWMClass=snipclip` in `snipclip.desktop`.
   - Initializes `ScConfig` defaults (`rectangle`, `0s`, `Ctrl+Shift+S`), resolves `$XDG_CONFIG_HOME/snipclip/config.ini` (fallback `~/.config/snipclip/config.ini`) via `sc_config_default_path()`, and silently loads saved preferences via `sc_config_load()` **before** parsing `argv` so explicit CLI flags override disk settings for that run without overwriting `config.ini`.
   - Iterates `argv[1..argc-1]` handling `-h`/`--help`, `-v`/`--version`, `--detect-display`, `--print-ui-metrics`, `--capture-now`, `--background`, `-m`/`--mode[=]` (`rectangle|window|fullscreen|freeform`), `-d`/`--delay[=]` (`0|3|5|10`), and `--shortcut[=]` (supporting human specs including `Ctrl++`, `Ctrl+Plus`, `Ctrl+-`, `PrtSc`, and GTK `<Control><Shift>s` syntax, while rejecting reserved editor chords `Ctrl+Z`, `Ctrl+Shift+Z`, `Ctrl+Y`, `Ctrl+C`, `Ctrl+S`, `Ctrl+N`, `Ctrl+O`, and `Ctrl+P`).
   - Unknown flags starting with `-` are silently ignored; the first positional argument passes through `sc_normalize_launcher_path()` (ignoring `%f`/`%F`/`%u`/`%U`/`%i`/`%c`/`%k`, stripping `file://` and `file://localhost/`, and decoding `%XX` hex escapes), while subsequent positional arguments are ignored.
   - `--help` and `--version` print to `stdout` and return `0` immediately before OS display probing or GTK initialization.
2. **7-Tier Pre-GTK Display Detection (`sc_detect_display_session`, `display_detect.c`)**:
   - Discovers candidate Wayland UNIX sockets (`wayland-[0-9]*`, skipping `*.lock`, verified with `stat()` + `S_ISSOCK`) in `$XDG_RUNTIME_DIR` or `/run/user/<uid>` and X11 UNIX sockets (`X[0-9]+`, `S_ISSOCK`) in `/tmp/.X11-unix`.
   - Evaluates `sc_detect_display_session_custom()` in strict priority order:
     1. `XDG_SESSION_TYPE == "wayland"` -> `SC_PROTO_WAYLAND` (with socket backfill).
     2. `XDG_SESSION_TYPE == "x11"` -> `SC_PROTO_X11` (with socket backfill).
     3. `WAYLAND_DISPLAY != ""` -> `SC_PROTO_WAYLAND` (resolves XWayland ambiguity).
     4. `DISPLAY != ""` **and** `loginctl_type != "wayland"` -> `SC_PROTO_X11` (prioritizes explicit X11 `DISPLAY` over stale Wayland sockets unless `loginctl` confirms Wayland).
     5. `loginctl_type` is `"wayland"` or `"x11"` -> matching protocol + socket backfill.
     6. Discovered live Wayland UNIX socket (`wayland-0`) -> `SC_PROTO_WAYLAND` (handles stripped GUI launcher environments).
     7. Discovered live X11 UNIX socket (`/tmp/.X11-unix/X0`) -> `SC_PROTO_X11`.
     8. Fallback -> `SC_PROTO_HEADLESS` (`gdk_backend = "broadway"`).
   - If `--detect-display` was passed, formats JSON via `sc_format_display_session_json()` (escaping quotes, backslashes, and `< 0x20` control bytes as `\u00XX`), prints to `stdout`, and exits `0`.
3. **Environment Bootstrap, `gtk_init_check` Reconciliation, Hotkeys & Tray (`main.c:2379–2487`)**:
   - `sc_bootstrap_display_env()` sets `GDK_BACKEND` (`"wayland,x11"` or `"x11"`) only when unset/empty and backfills blank `WAYLAND_DISPLAY`, `XDG_RUNTIME_DIR`, or `DISPLAY`.
   - Calls `gtk_init_check(&argc, &argv)` (prints error to `stderr` and exits `1` if unreachable), reconciles session state against `G_OBJECT_TYPE_NAME(gdk_display_get_default())` via `sc_reconcile_with_gdk_backend_name()`, and installs `quiet_monitorless_gdk_log` on `"Gdk"` `G_LOG_LEVEL_CRITICAL` when `gdk_display_get_n_monitors(disp) == 0` to silence benign `gdk_monitor_get_scale_factor` messages on headless/nested Wayland compositors.
   - Registers system-wide capture hotkeys via `sc_global_hotkey_new()` + `sc_global_hotkey_bind()` (skipped during `--print-ui-metrics`), and when `app.background_mode` is true, launches asynchronous GDBus `org.kde.StatusNotifierItem` via `sc_tray_sni_new()`.
4. **Dual-Mode Window Construction (`build_main_window`, `main.c:1826–2260`)**:
   - Loads `APP_CSS` at `GTK_STYLE_PROVIDER_PRIORITY_APPLICATION` and builds the 5-row vertical `GtkBox`:
     - **Row 1 (`cmd_bar`)**: `+ New` (switches to `● Rec` in Record mode), `Snip` / `Rec` mode pills, Mode `GtkComboBoxText`, Delay `GtkComboBoxText` (swapped in-place with `record_format_combo` `MP4`/`WebM`/`GIF`, `record_timer_lbl` `00:00`, and `Stop & Save` button so `launcher_min_w` stays `<= 460`), expanding spacer, `editor_actions_box` (`Undo`, `Redo`, `Copy`, `Save` — hidden in launcher mode), `Open` button, and `⋯` `GtkMenuButton` popover containing `Open Image (Ctrl+O)` (with trailing three-dot ellipsis), `Shortcut: <label>` (with trailing three-dot ellipsis), `Close Current Snip`, `"Start in background at login"` `GtkCheckButton` wired to `autostart.c`, a horizontal separator, `Display & Version (<PROTO> · v<VER>)`, and `Quit SnipClip`.
     - **Row 2 (`annot_scroll`)**: Horizontally scrollable (`GTK_POLICY_AUTOMATIC`, `GTK_POLICY_NEVER`) strip with 12 tool buttons (`Pen`, `Highlight`, `Eraser`, `Rect`, `Ellipse`, `Line`, `Arrow`, `Text`, `Step`, `Redact`, `Blur`, `Crop`), `Ruler` toggle, `GtkColorButton` (`#ef4444` default), `GtkScale` stroke width (`1..16`, default `3`), `Clear Ink`, separator, `Text Actions` popover (`Copy All Text`, `Auto-Redact Sensitive Text`), `Scan QR`, `Beautify` toggle + style selector (`Ocean`, `Sunset`, `Slate`, `Mint`), and `Pin` (`Ctrl+P`) — hidden in launcher mode.
     - **Row 3 (`crop_banner`)**: Contextual blue banner (`Apply Crop`, `Cancel`) — shown only when `has_img && sc_editor_is_crop_active()`.
     - **Row 4 (`scroll`)**: `GtkScrolledWindow` wrapping `ScEditorCanvas`'s `GtkDrawingArea`.
     - **Row 5 (`status_bar`)**: Session summary, status message, dimensions (`"W x H px"`), and zoom percentage (`"100%"`) — hidden in launcher mode.
   - Computes initial window size via `sc_compute_window_size()`: `460×200` when empty; `clamp(image_w + 48, 560, 0.80 * workarea_w) × clamp(image_h + 136, 380, 0.80 * workarea_h)` when an image is loaded. When `--background` is passed, keeps `app->window` hidden until a snip completes or is cancelled from a previously visible window, and `on_window_delete` hides instead of destroying the window.
5. **Teardown (`on_window_destroy` at `main.c:1740–1785` & Post-`gtk_main()` at `main.c:2489–2499`)**:
   - On window destruction, `on_window_destroy()` removes active `countdown_timer_id`, `grab_timer_id`, `record_timer_id`, and `record_watch_id`, sends `SIGTERM` to any active `record_pid`, destroys any open `ScPinWindow` instances in `app->pinned_windows`, frees `app->tray_sni` and `app->hotkey`, and calls `gtk_main_quit()`.
   - After `gtk_main()` returns, `main()` guards against un-freed `app.tray_sni` and `app.hotkey`, frees `app.editor` via `sc_editor_canvas_free()`, and returns `0`.

#### Concurrency & Event-Loop Architecture
- **Native GTK**: Single-threaded GLib/GTK main loop (`gtk_main()`). Countdown ticks (`1000` ms), settle delays (`200` ms visible / `40` ms hidden), Wayland window recapture (`150` ms), recording elapsed timer (`1000` ms), `g_child_watch_add` on recording child PIDs (`G_SPAWN_DO_NOT_REAP_CHILD`), and hotkey/tray callbacks (`g_idle_add`) all execute on the GTK main thread. Synchronous Wayland Screenshot Portal capture runs a temporary nested `GMainLoop` bounded by `g_timeout_add`. Both `global_hotkey.c` (`HkBox`) and `tray_sni.c` (`TrayBox`) use non-blocking async GDBus calls guarded by `GCancellable` and atomic reference counters (`g_atomic_int_inc` / `g_atomic_int_dec_and_test`).
- **Web Workbench**: Single-threaded browser event loop driven by React 19 state/refs, `useEffect` timers (`1000` ms countdown and recording elapsed intervals), synchronous HTML5 `<canvas>` rendering, capture-phase `window` keyboard listeners, and native `{ passive: false }` wheel listeners on `SnipStudio.tsx` and `PinnedSnipCard.tsx`.

#### Web Workbench (`src/main.tsx` -> `src/App.tsx`)
1. `index.html` loads `Plus Jakarta Sans` and `JetBrains Mono` from Google Fonts and executes `/src/main.tsx`.
2. `src/main.tsx` mounts `<StrictMode><App /></StrictMode>` into `#root`.
3. `src/App.tsx` initializes `activePresetId`, `env`, and `bins` from `SESSION_PRESETS[0]` (`debian-gnome-wayland`), computes `detectedSession = useMemo(() => detectLinuxDisplaySession(env, bins), [env, bins])`, and passes `releaseData` (`src/data/releaseInfo.json`) plus `detectedSession` down to `Header`, `SnipStudio`, `DisplayDetectionPanel`, and `DebReleaseSection`. Editing any env field or binary checkbox switches `activePresetId` to `'custom'`.
4. `SnipStudio.tsx` reads `snipclip.printScreenEnabled` and `snipclip.customShortcut` from `window.localStorage`, renders `simulatedDesktop` via `renderSimulatedDebianDesktop()`, and attaches capture-phase `keydown` and `keyup` listeners on `window`.

---

## 5. Data Architecture, Schemas & State Management

### 5.1 Database Status
**Not Applicable**: SnipClip uses **no SQL or NoSQL database**, ORM, migration framework, or remote state store in either the native Linux binary or the Web Workbench.

### 5.2 Core Native C Data Structures & Enums

| Header / Source File | Type Name | Kind | Fields / Enumerators |
| :--- | :--- | :--- | :--- |
| `native/include/geometry.h` | `ScSnipMode` | `enum` | `SC_MODE_RECTANGLE = 0`, `SC_MODE_WINDOW = 1`, `SC_MODE_FULLSCREEN = 2`, `SC_MODE_FREEFORM = 3` |
| `native/include/geometry.h` | `ScToolKind` | `enum` | `SC_TOOL_PEN = 0`, `SC_TOOL_HIGHLIGHTER = 1`, `SC_TOOL_ERASER = 2`, `SC_TOOL_RECT = 3`, `SC_TOOL_ELLIPSE = 4`, `SC_TOOL_LINE = 5`, `SC_TOOL_ARROW = 6`, `SC_TOOL_REDACT = 7`, `SC_TOOL_PIXELATE = 8`, `SC_TOOL_CROP = 9`, `SC_TOOL_TEXT = 10`, `SC_TOOL_STEP = 11` (`SC_TOOL_COUNT = 12`) |
| `native/include/geometry.h` | `ScPoint`, `ScRect`, `ScRuler` | `struct` | `ScPoint { double x, y; }`; `ScRect { int x, y, width, height; }`; `ScRuler { bool visible; double cx, cy, angle_deg, length, half_thickness; }` |
| `native/include/geometry.h` | `ScBeautifyStyle`, `ScBeautifyConfig`, `ScLoupeLayout` | `enum` / `struct` | `ScBeautifyStyle { SC_BEAUTIFY_OCEAN=0, SUNSET=1, SLATE=2, MINT=3 }`; `ScBeautifyConfig { bool enabled; int padding; int corner_radius; ScBeautifyStyle style; }`; `ScLoupeLayout { int box_x, box_y, box_w, box_h; bool flipped_left, flipped_up; }` |
| `native/include/display_detect.h` | `ScDisplayProtocol`, `ScWaylandCaptureStep`, `ScDisplaySession` | `enum` / `struct` | `SC_PROTO_{HEADLESS,WAYLAND,X11}`; `SC_WL_CAPTURE_{GRIM,PORTAL,SPECTACLE,GNOME_SCREENSHOT,GDK_ROOT}`; `ScDisplaySession` (`protocol`, `protocol_name[16]`, `detection_source[128]`, `gdk_backend[32]`, `desktop_environment[64]`, `wayland_display[64]`, `x11_display[64]`, `capture_driver[96]`, `clipboard_driver[64]`, `supports_window_enumeration`) |
| `native/include/ocr_redact.h` | `ScOcrWord`, `ScOcrSensitiveKind`, `ScOcrSensitiveMatch` | `struct` / `enum` | `ScOcrWord` (`page_num`, `block_num`, `par_num`, `line_num`, `word_num`, `conf`, `ScRect bounds`, `text[128]`); `SC_SENSITIVE_{EMAIL,PHONE,IPV4,TOKEN}`; `ScOcrSensitiveMatch` (`kind`, `bounds`, `token[128]`) |
| `native/include/recorder.h` | `ScRecordFormat`, `ScRecorderBackend` | `enum` | `SC_RECORD_{MP4,WEBM,GIF}`; `SC_REC_{NONE,WF_RECORDER,FFMPEG}` |
| `native/include/config_store.h` | `ScConfig` | `struct` | `ScSnipMode snip_mode; int delay_seconds; char custom_shortcut[64];` |
| `native/include/global_hotkey.h` / `tray_sni.h` | `ScGlobalHotkey` & `ScTraySni` | `struct` (opaque) | `ScGlobalHotkey` (X11 `ScX11Grab[2]` + async GDBus `GlobalShortcuts` + atomic `HkBox`); `ScTraySni` (`ScTrayCallbacks`, `GDBusConnection`, `GDBusNodeInfo`, `own_name_id`, `registered`, `bus_name[128]`, atomic `TrayBox`) |
| `native/include/pin_window.h` / `capture_backend.h` | `ScPinWindow` & `ScWindowInfo` | `struct` | `ScPinWindow` (`window`, `drawing_area`, `hud_label`, `pixbuf`, `session`, `zoom`, `opacity`, `destroying`, `on_closed`); `ScWindowInfo` (`window_id`, `title[128]`, `ScRect bounds`) |
| `native/src/overlay.c` | `ScOverlayCtx` | `struct` (private) | `window`, `drawing_area`, `mode_btns[4]`, `desktop_pixbuf`, `origin_x/y`, `mode`, `windows[128]`, `window_count`, `hovered_window_idx`, `has_pointer`, `dragging`, `start_x/y`, `curr_x/y`, `copied_hex[16]`, `lasso_pts`, `region_select_only`, callbacks |
| `native/src/editor_canvas.c` | `ScStrokeItem`, `ScSnapshot`, `ScEditorCanvas` | `struct` (private) | `ScStrokeItem` (`kind`, `color`, `width`, `pts`, `count`, `cap`, `char *text`); `ScSnapshot` (`pixbuf`, `strokes`, `stroke_count`); `ScEditorCanvas` (`area`, `base_pixbuf`, `strokes`, `undo_stack[40]`, `redo_stack[40]`, `tool`, `color`, `stroke_width`, `zoom`, `ruler`, `beautify`, `crop_active`, `crop_rect`, drag state, `on_state_changed`) |
| `native/src/main.c` | `ScApp` | `struct` (private) | All GTK widget pointers (`tool_btns[12]`, `text_actions_btn`, `scan_qr_btn`, `beautify_btn`, `beautify_style_combo`, `pin_btn`, `autostart_check`, `snip_mode_btn`, `record_mode_btn`, `record_format_combo`, `record_timer_lbl`, `record_stop_btn`), `editor`, `session`, `snip_mode`, `delay_seconds`, timers, `record_pid`, `record_tmp_path`, `record_fmt`, `pinned_windows`, `tray_sni`, `config`, `config_path[4096]`, `hotkey` |

### 5.3 Core TypeScript Enums, Interfaces & State Types (`src/`)

- **Exported Enums (`src/utils/snipEngine.ts`)**: `SnipMode` (`Rectangle`, `Window`, `Fullscreen`, `Freeform`), `AnnotationTool` (`Pen`, `Highlighter`, `Eraser`, `Rect`, `Ellipse`, `Line`, `Arrow`, `Redact`, `Pixelate`, `Crop`, `Text`, `Step`), `DisplayProtocol` (`Wayland`, `X11`, `Headless`).
- **Exported Interfaces & Types (`src/utils/*.ts`, `src/components/*.tsx`)**:
  - `snipEngine.ts`: `Point2D`, `RectBounds`, `RulerState`, `AnnotationOperation` (includes optional `text?: string`), `LinuxEnvInput`, `LinuxBinarySet` (`7` booleans: `gdbus`, `grim`, `gnomeScreenshot`, `spectacle`, `wlCopy`, `xclip`, `xsel`), `DetectedSessionResult`, `ReleaseVersionSync`, `SnipWindowDimensions`, `ShortcutBinding`, `KeyboardEventLike`, `ShortcutValidationResult`, `CaptureShortcutCheckOptions`, `CaptureShortcutCheckResult`, `BeautifyStyle`, `BeautifyConfig`, `LoupeLayout`.
  - `ocrRedact.ts`: `OcrWordBox`, `SensitivePatternKind`, `SensitiveOcrMatch`, `QrScanResult`.
  - `canvasEffects.ts`: `RecordFormat` (`'mp4' | 'webm' | 'gif'`).
  - `desktopScene.ts`: `SimulatedWindow`, `DesktopTextRegion`, `DesktopQrRegion`.
  - `debDownload.ts`: `DebReleasePayload`.
  - `CaptureOverlay.tsx` / `PinnedSnipCard.tsx` / `DisplayDetectionPanel.tsx` / `SnipStudio.tsx`: `CaptureOverlayProps`, `PinnedSnipState`, `PinnedSnipCardProps`, `SessionPreset`, `ExportFormat` (`'png' | 'jpeg'`), plus internal `EditorSnapshot`, `CodeTab`, and component prop interfaces.

### 5.4 `src/data/releaseInfo.json` 14-Key Schema

Generated automatically by `scripts/build-deb.sh` (lines 263–280) and verified by `linux/tests/test_native_elf_and_deb.py` and `src/utils/snipEngine.test.ts`:

| JSON Key | Type | Current `v2.2.0` Value / Format |
| :--- | :--- | :--- |
| `packageName` | `string` | `"snipclip"` |
| `version` | `string` | `"2.2.0"` |
| `releaseTag` | `string` | `"v2.2.0"` |
| `architecture` | `string` | `"amd64"` |
| `debFilename` | `string` | `"snipclip_2.2.0_amd64.deb"` |
| `downloadPath` | `string` | `"/releases/snipclip_2.2.0_amd64.deb"` |
| `sha256` | `string` | `"2badbfdc49284dec1a181067abf45f010cba64edfc053d702c4b3795fead4b28"` |
| `sha256sumLine` | `string` | `"2badbfdc49284dec1a181067abf45f010cba64edfc053d702c4b3795fead4b28  snipclip_2.2.0_amd64.deb"` |
| `sizeBytes` | `number` | `81272` |
| `installedSizeKb` | `number` | `356` |
| `builtAtIso` | `string` | `"2026-11-30T05:53:27Z"` (ISO-8601 UTC) |
| `depends` | `string` | `"libc6 (>= 2.35), libgtk-3-0t64 \| libgtk-3-0, libglib2.0-0t64 \| libglib2.0-0, libcairo2, libx11-6"` |
| `recommends` | `string` | `"xdg-desktop-portal, xdg-desktop-portal-gtk \| xdg-desktop-portal-kde \| xdg-desktop-portal-gnome, wl-clipboard, xclip, grim, desktop-file-utils, shared-mime-info, tesseract-ocr, zbar-tools, ffmpeg, wf-recorder"` |
| `debBase64` | `string` | Single-line RFC 4648 base64 string (`108,364` chars) decoding to exact `81,272`-byte `snipclip_2.2.0_amd64.deb` |

### 5.5 Persistence, Temporary Files & Packaged `.deb` Layout

1. **Native User Preferences (`$XDG_CONFIG_HOME/snipclip/config.ini`) & XDG Autostart (`$XDG_CONFIG_HOME/autostart/snipclip.desktop`)**:
   - `config.ini` (`config_store.c`): Default path `~/.config/snipclip/config.ini` when `XDG_CONFIG_HOME` is unset or relative; INI `[snipclip]` storing `snip_mode`, `delay_seconds`, and `custom_shortcut`; `0700` parent dirs + atomic `0600` temp + `fsync` + `rename`.
   - `snipclip.desktop` (`autostart.c`): Resolved via `$XDG_CONFIG_HOME/autostart/snipclip.desktop` (fallback `~/.config/autostart/snipclip.desktop`); written atomically (`0700`/`0600`) with `Exec=snipclip --background` when enabled and cleanly unlinked when disabled.
2. **Browser `localStorage` (`src/components/SnipStudio.tsx`)**:
   - `snipclip.printScreenEnabled` (`SnipStudio.tsx:323, 583`): `"true"` or `"false"` (defaults to `true`).
   - `snipclip.customShortcut` (`SnipStudio.tsx:330, 591`): Formatted shortcut string such as `"Ctrl+Shift+S"` (defaults to `DEFAULT_CUSTOM_SHORTCUT`). Both are wrapped in `try/catch`.
3. **Temporary & Export Files (`capture_backend.c`, `main.c`)**:
   - Portal (`file://<local-path>`), Wayland CLI screenshots (`snipclip_XXXXXX.png`), and temporary OCR/QR PNGs (`snipclip_scan_XXXXXX.png`) via `g_file_open_tmp` (respecting `TMPDIR`) are unlinked (`g_unlink`) immediately after loading/scanning.
   - Image Save dialog defaults to `g_get_user_special_dir(G_USER_DIRECTORY_PICTURES)` (`XDG_PICTURES_DIR`) and `SnipClip-Capture.png` (auto-appending `.png` if extensionless). Recording Save dialog defaults to `g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS)` (`XDG_VIDEOS_DIR`) and `SnipClip-Recording.<ext>`, moving from `g_get_tmp_dir()/snipclip_rec_<pid>.<ext>` via `g_file_move`.
4. **Packaged `.deb` Archive Layout (`snipclip_2.2.0_amd64.deb`, `81,272` B)**:
   - `ar` archive (`!<arch>\n`) containing `debian-binary` (`2.0`), `control.tar.xz` (`control`, `md5sums` with 16 entries, `postinst` `0755`, `postrm` `0755`), and `data.tar.xz` containing **16 regular files**:
     - `/usr/bin/snipclip` (`0755`, **`182,488` bytes** stripped ELF64)
     - `/usr/share/applications/snipclip.desktop` (`0644`)
     - `/usr/share/metainfo/snipclip.metainfo.xml` (`0644`, `io.github.ddastoor` / `https://github.com/ddastoor/SnipClip`)
     - `/usr/share/menu/snipclip` (`0644`, from `packaging/snipclip.menu`)
     - `/usr/share/icons/hicolor/{16x16,24x24,32x32,48x48,64x64,128x128,256x256}/apps/snipclip.png` (`7` files, `0644`)
     - `/usr/share/icons/hicolor/scalable/apps/snipclip.svg` (`0644`, from `packaging/snipclip.svg`)
     - `/usr/share/pixmaps/snipclip.png` (`0644`, `64×64`)
     - `/usr/share/snipclip/snipclip.png` (`0644`, `128×128`)
     - `/usr/share/doc/snipclip/copyright` (`0644`)
     - `/usr/share/doc/snipclip/changelog.Debian.gz` (`0644`)

---

## 6. Interfaces, APIs, Routes, CLI & UI Surface

### 6.1 Network / HTTP API & GDBus IPC Surface

- **HTTP / REST / GraphQL / WebSocket Servers**: **Not Applicable** — zero backend HTTP/RPC servers exist; Vite serves static SPA assets and static files under `public/` (`/releases/snipclip_2.2.0_amd64.deb`, `/releases/SHA256SUMS`).
- **GDBus Session Bus Contracts (`capture_backend.c`, `global_hotkey.c`, `tray_sni.c`)**:
  - **Screenshot Portal (`capture_backend.c`)**: Session bus `"org.freedesktop.portal.Desktop"` (`/org/freedesktop/portal/desktop`) calling `"org.freedesktop.portal.Screenshot.Screenshot"` `(sa{sv}) -> (o)` (`5000` ms call timeout) and awaiting `org.freedesktop.portal.Request::Response` `(ua{sv})` (`G_DBUS_SIGNAL_FLAGS_NO_MATCH_RULE`, `30,000` ms interactive / `8,000` ms non-interactive).
  - **GlobalShortcuts Portal (`global_hotkey.c`)**: Async `"org.freedesktop.portal.GlobalShortcuts"` `CreateSession` -> `BindShortcuts` (`"snipclip-print"` & `"snipclip-custom"`) -> `Activated` signal `(osta{sv})`, plus `Session.Close` on teardown (`G_DBUS_CALL_FLAGS_NO_AUTO_START`).
  - **StatusNotifierItem & DBusMenu (`tray_sni.c`)**: Owns `org.kde.StatusNotifierItem-<pid>-1`, exports `/StatusNotifierItem` (`org.kde.StatusNotifierItem` properties `Category`, `Id`, `Title`, `Status`, `IconName`, `ItemIsMenu`, `Menu` + methods `ContextMenu`, `Activate`, `SecondaryActivate`) and `/MenuBar` (`com.canonical.dbusmenu` `GetLayout` returning IDs `1` = `"New Snip"`, `2` = `"Open Window"`, `3` = `"Quit SnipClip"`, `Event`, `AboutToShow`), and invokes `org.kde.StatusNotifierWatcher.RegisterStatusNotifierItem` with `G_DBUS_CALL_FLAGS_NO_AUTO_START`, silently ignoring absent bus/watcher errors.

### 6.2 Native `/usr/bin/snipclip` CLI, Desktop Actions & Shell Scripts

**Synopsis**: `snipclip [options] [image_file]`

| Flag / Argument | Accepted Values | Behavior & Output | Exit Code |
| :--- | :--- | :--- | :--- |
| `-h`, `--help` | None | Prints usage banner (including `--background` and `config.ini` note) to `stdout` and exits immediately. | `0` |
| `-v`, `--version` | None | Prints `SnipClip 2.2.0 (snipclip_2.2.0_amd64.deb, release v2.2.0)\n` to `stdout` and exits immediately. | `0` |
| `--detect-display` | None | Runs `sc_detect_display_session()` and prints 9-key escaped JSON telemetry to `stdout` without requiring an active GUI window. | `0` |
| `--print-ui-metrics` | None | Initializes GTK, constructs hidden launcher window (without registering global hotkeys), measures launcher + `640×400` editor widths, prints 5-key JSON to `stdout`, and exits. | `0` (`1` if `gtk_init_check` fails) |
| `-m MODE`, `--mode MODE`, `--mode=MODE` | `rectangle`, `window`, `fullscreen`, `freeform` | Overrides `config.ini` `snip_mode` for this run without modifying `config.ini` on disk (invalid values silently ignored). | `0` (`1` if no display) |
| `-d SEC`, `--delay SEC`, `--delay=SEC` | `0`, `3`, `5`, `10` | Overrides `config.ini` `delay_seconds` for this run without modifying `config.ini` on disk (invalid values silently ignored). | `0` (`1` if no display) |
| `--capture-now` | None | Starts capture immediately upon GTK main loop idle (`g_idle_add`); hides initial launcher unless `delay > 0`. | `0` (`1` if no display) |
| `--shortcut KEYS`, `--shortcut=KEYS` | Human (`Ctrl+Shift+S`, `Ctrl++`) or GTK (`<Control><Shift>s`) | Overrides `config.ini` capture shortcut for this run (reserved editor chords emit a warning on `stderr` and fall back to `Ctrl+Shift+S`). | `0` (`1` if no display) |
| `--background` | None | Starts resident without presenting the launcher window; activates `PrintScreen`/custom global hotkeys + `StatusNotifierItem` tray; closing the window hides it. | `0` (`1` if no display) |
| `[image_file]` | File path or `file://` URI | Normalizes first positional argument (ignoring `%f`/`%F`/`%u`/`%U`/`%i`/`%c`/`%k`), loads image into editor (warning to `stderr` if unreadable), and opens in dynamic editor mode. | `0` (`1` if no display) |

**`--print-ui-metrics` JSON Output Schema** (verified under `xvfb-run -a -s "-screen 0 1920x1080x24"`):
```json
{"launcher_default_w":460,"launcher_default_h":200,"launcher_min_w":448,"launcher_nat_w":448,"editor_min_w":578}
```
*(Always satisfies `launcher_default_w == 460`, `launcher_default_h == 200`, `launcher_min_w <= 460`, and `editor_min_w <= 600`.)*

**Freedesktop `.desktop` Quick Actions (`packaging/snipclip.desktop`)**:
- Default Launch: `Exec=snipclip %f` (`StartupWMClass=snipclip`, `MimeType=image/png;image/jpeg;image/webp;image/bmp;`, `Categories=Utility;Graphics;2DGraphics;RasterGraphics;GTK;`).
- Actions: `RectSnip` (`--mode rectangle --capture-now`), `WindowSnip` (`--mode window --capture-now`), `FullSnip` (`--mode fullscreen --capture-now`).

**`package.json` & Script Commands**:
- `npm run dev`: `vite --port=3000 --host=0.0.0.0`
- `npm run build`: `vite build`
- `npm run preview`: `vite preview --port=3000 --host=0.0.0.0`
- `npm run lint`: `tsc --noEmit` (`tsconfig.json` `"include": ["src"]`, excludes `tests/`)
- `npm run test:ui`: `vitest run` (`31` tests in `tests/web-workbench.test.tsx`)
- `npm test`: `bash ./scripts/run-tests.sh` (Stages 1–6, skipping Stage 2 if `xvfb-run` or `test-gtk:` is missing and Stage 5 if `test:ui` is missing)
- `npm run build:deb`: `bash ./scripts/build-deb.sh` (`./scripts/build-deb.sh [version]`, exits `1` on invalid semver)
- `python3 ./scripts/generate_icons.py <stage_dir>`: generates 9 PNG icons (`0644`), exits `1` if `len(sys.argv) != 2`.

### 6.3 Frontend SPA & Native UI Surface, Shortcuts & `data-testid` Contracts

**Keyboard & Pointer Interaction Matrix**:
- `PrintScreen` / `SysRq` & Custom Shortcut (`Ctrl+Shift+S` default): Trigger capture (`500` ms `keyup` fallback on Web; X11 `XGrabKey` / Wayland `GlobalShortcuts` on Linux).
- `C` (unmodified) inside active capture overlay: Copies hovered `#RRGGBB` pixel hex to clipboard (`GtkClipboard` + `wl-copy`/`xclip` on Linux; `navigator.clipboard.writeText` with fallback banner on Web).
- `Ctrl+P`: Opens always-on-top pinned reference window/card (`Ctrl+P` blocked in Native `is_reserved_editor_chord` and Web `validateRecordedShortcut`, while preserving `Ctrl+Alt+P`). Inside pinned card/window: drag move, wheel zoom (`25%–400%`), `Alt+Wheel` opacity (`20%–100%`), `Ctrl+C` copy, and `Escape`/close dismiss.
- `Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z`: Undo / Redo (`40` steps in Native GTK, `30` steps in Web).
- `Ctrl+N` / `Ctrl+O` (Native GTK only); `Ctrl+C` / `Ctrl+S` (both surfaces; Web `Ctrl+C` respects active DOM text selection).
- Canvas Zoom (`25%–400%`): Native GTK supports `Ctrl+Plus`/`Equal`, `Ctrl+Shift+Plus`, `Ctrl+Minus`, `Ctrl+0` (`±0.25`) + `Ctrl+Scroll` (`±0.10`); Web supports toolbar buttons (`±0.25`) + native `{ passive: false }` `Ctrl/Cmd+Wheel` (`±0.25`).
- Ruler Rotation: Plain wheel over ruler (`±5°`), drag move (`0°–180°` in C; `0°–179°` slider in Web).
- Cancel Gesture: `Escape` or Right-Click cancels capture overlay on both surfaces (plus Web `Escape` 5-stage priority: text popover/recorder -> capture overlay -> countdown -> pinned card / settings popover -> Crop).

**Web Workbench `data-testid` Hooks (All Verified in `src/` & `tests/web-workbench.test.tsx`)**:

| Group / Feature | `data-testid` Hooks & Source Locations |
| :--- | :--- |
| **Baseline Launcher, Overlay, Editor** | `capture-overlay-canvas` (`CaptureOverlay.tsx:356`), `snip-launcher-window` (`SnipStudio.tsx:2081`), `snip-editor-window` (`SnipStudio.tsx:2165`), `copy-snip-button` (`SnipStudio.tsx:2374`), `save-snip-button` (`SnipStudio.tsx:2417`), `editor-zoom-level` (`SnipStudio.tsx:2603`), `snip-editor-canvas` (`SnipStudio.tsx:2722`) |
| **Display Detection & `.deb` Release** | `detected-protocol-value` (`DisplayDetectionPanel.tsx:299`), `detected-source-value` (`DisplayDetectionPanel.tsx:308`), `detected-capture-driver` (`DisplayDetectionPanel.tsx:329`), `detected-clipboard-driver` (`DisplayDetectionPanel.tsx:338`), `github-releases-link` (`DebReleaseSection.tsx:124`), `copy-fallback-status` (`DebReleaseSection.tsx:245`), `synced-deb-filename` (`DebReleaseSection.tsx:283`) |
| **1. Text & Step Tools** | `tool-text-button` & `tool-step-button` (`SnipStudio.tsx:2241`), `text-callout-popover` (`2736`), `text-callout-input` (`2743`), `text-callout-submit` (`2762`), `text-callout-cancel` (`2770`) |
| **2. Offline Text Actions** | `text-actions-toggle` (`SnipStudio.tsx:2300`), `text-actions-menu` (`2316`), `ocr-copy-all-button` (`2323`), `ocr-auto-redact-button` (`2331`), `ocr-fallback-status` (`2339`) |
| **3. `8x` Pixel Loupe & `#HEX`** | `capture-loupe-hud` (`CaptureOverlay.tsx:369`), `capture-loupe-coords` (`375`), `capture-loupe-canvas` (`381`), `capture-loupe-dims` (`387`), `capture-loupe-hex` (`391`), `capture-loupe-status` (`403`) |
| **4. Pin Always-on-Top (`Ctrl+P`)** | `pin-snip-button` (`SnipStudio.tsx:2363`), `pinned-reference-card` (`PinnedSnipCard.tsx:76`), `pinned-card-drag-handle` (`88`), `pinned-card-zoom-out` (`121`), `pinned-card-zoom` (`135`), `pinned-card-zoom-in` (`142`), `pinned-card-copy` (`158`), `pinned-card-close` (`168`), `pinned-card-opacity` (`196`), `pinned-card-opacity-value` (`210`) |
| **5. Beautify Frame** | `beautify-toggle-button` (`SnipStudio.tsx:2498`), `beautify-style-select` (`2514`), `beautify-padding-range` (`2532`) |
| **6. QR Code Scanner** | `scan-qr-button` (`SnipStudio.tsx:2352`), `qr-scan-result` (`2662`), `qr-decoded-text` (`2668`), `qr-copy-button` (`2680`), `qr-copy-fallback` (`2689`) |
| **7. Autostart & SNI Tray** | `autostart-toggle` (`SnipStudio.tsx:1749`), `autostart-desktop-path` (`1765`), `tray-indicator-toggle` (`1778`), `tray-indicator-pill` (`1993`), `tray-indicator-menu` (`2003`), `tray-action-new-snip` (`2011`), `tray-action-open-window` (`2023`), `tray-action-quit` (`2036`) |
| **8. Snip / Record Toggle** | `mode-toggle-snip` (`SnipStudio.tsx:1828`), `mode-toggle-record` (`1843`), `record-format-select` (`1912`), `start-record-button` (`1927`), `recording-timer` (`1937`), `stop-record-button` (`1944`) |

### 6.4 Public Internal Library & Module API Signatures

#### Native C Headers (All 13 Headers in `native/include/*.h`)
- **`native/include/snipclip_version.h` (`6` `#define` constants)**: `SNIPCLIP_NAME` (`"SnipClip"`), `SNIPCLIP_PKG_NAME` (`"snipclip"`), `SNIPCLIP_VERSION` (`"2.2.0"`), `SNIPCLIP_DEB_ARCH` (`"amd64"`), `SNIPCLIP_DEB_FILENAME` (`"snipclip_2.2.0_amd64.deb"`), `SNIPCLIP_RELEASE_TAG` (`"v2.2.0"`).
- **`native/include/geometry.h` (`7` `#define` constants + `22` functions)**:
  - Constants: `SC_TOOL_COUNT = 12`, `SC_LAUNCHER_WIDTH = 460`, `SC_LAUNCHER_HEIGHT = 200`, `SC_EDITOR_MIN_WIDTH = 560`, `SC_EDITOR_MIN_HEIGHT = 380`, `SC_EDITOR_CHROME_W = 48`, `SC_EDITOR_CHROME_H = 136`.
  - Functions:
    - `ScRect sc_normalize_rect(double x1, double y1, double x2, double y2, int max_w, int max_h)`
    - `ScRect sc_scale_rect_to_pixbuf(ScRect logical_rect, int logical_w, int logical_h, int pixbuf_w, int pixbuf_h)`
    - `bool sc_polygon_bbox(const ScPoint *pts, size_t count, int max_w, int max_h, ScRect *out_rect)`
    - `bool sc_point_in_polygon(double px, double py, const ScPoint *pts, size_t count)`
    - `void sc_compute_arrow_wings(double x1, double y1, double x2, double y2, double stroke_width, ScPoint *out_left, ScPoint *out_right)`
    - `ScRuler sc_fit_ruler_to_canvas(int canvas_w, int canvas_h, bool visible, double angle_deg)`
    - `bool sc_point_inside_ruler(double px, double py, const ScRuler *ruler)`
    - `ScPoint sc_snap_point_to_ruler(double px, double py, const ScRuler *ruler, double snap_threshold)`
    - `double sc_distance_to_segment(double px, double py, double ax, double ay, double bx, double by)`
    - `bool sc_hit_test_annotation(double px, double py, ScToolKind kind, const ScPoint *pts, size_t count, double threshold)`
    - `void sc_compute_window_size(int image_w, int image_h, int workarea_w, int workarea_h, int *out_w, int *out_h)`
    - `const char *sc_snip_mode_to_string(ScSnipMode mode)`
    - `bool sc_snip_mode_from_string(const char *str, ScSnipMode *out_mode)`
    - `double sc_text_font_size(double stroke_width)`
    - `double sc_step_badge_radius(double stroke_width)`
    - `int sc_count_step_items(const ScToolKind *kinds, size_t count)`
    - `int sc_step_number_at_index(const ScToolKind *kinds, size_t count, size_t index)`
    - `bool sc_color_is_light(double r, double g, double b)`
    - `ScLoupeLayout sc_compute_loupe_layout(double cursor_x, double cursor_y, int viewport_w, int viewport_h, int loupe_w, int loupe_h, int offset_px)`
    - `void sc_format_hex_rgb(unsigned char r, unsigned char g, unsigned char b, char *out, size_t out_size)`
    - `void sc_beautify_init_defaults(ScBeautifyConfig *cfg)`
    - `void sc_compute_beautify_dimensions(int image_w, int image_h, const ScBeautifyConfig *cfg, int *out_w, int *out_h)`
- **`native/include/display_detect.h` (`1` constant + `2` callback `typedef`s + `9` functions)**:
  - Constant & Callbacks: `SC_WL_CAPTURE_MAX_STEPS = 5`, `typedef const char *(*ScGetenvFn)(const char *name, void *user_data)`, `typedef bool (*ScHasBinaryFn)(const char *bin_name, void *user_data)`.
  - Functions:
    - `ScDisplaySession sc_detect_display_session_custom(ScGetenvFn getenv_fn, ScHasBinaryFn has_bin_fn, const char *discovered_wayland_sock, const char *discovered_x11_sock, const char *loginctl_type, void *user_data)`
    - `ScDisplaySession sc_detect_display_session(void)`
    - `void sc_bootstrap_display_env(const ScDisplaySession *session)`
    - `void sc_reconcile_with_gdk_backend_name(ScDisplaySession *session, const char *gdk_type_name)`
    - `int sc_format_display_session_json(const ScDisplaySession *session, char *buf, size_t buf_size)`
    - `bool sc_normalize_launcher_path(const char *raw_arg, char *out_path, size_t out_size)`
    - `bool sc_has_binary_in_path(const char *bin_name, void *user_data)`
    - `bool sc_desktop_is_wlroots(const char *desktop_environment)`
    - `size_t sc_wayland_capture_plan(const char *desktop_environment, ScHasBinaryFn has_bin_fn, void *user_data, ScWaylandCaptureStep *out_steps, size_t max_steps)`
- **`native/include/ocr_redact.h` (`SC_OCR_WORD_MAX = 128` + `8` functions)**:
  - `size_t sc_ocr_parse_tsv(const char *tsv, ScOcrWord *out_words, size_t max_words)`
  - `size_t sc_ocr_join_text(const ScOcrWord *words, size_t word_count, char *out_buf, size_t buf_size)`
  - `size_t sc_ocr_find_sensitive_matches(const ScOcrWord *words, size_t word_count, int image_w, int image_h, ScOcrSensitiveMatch *out_matches, size_t max_matches)`
  - `bool sc_ocr_is_email(const char *s)`
  - `bool sc_ocr_is_phone(const char *s)`
  - `bool sc_ocr_is_ipv4(const char *s)`
  - `bool sc_ocr_is_api_token(const char *s)`
  - `bool sc_qr_parse_raw_output(const char *raw_stdout, char *out_payload, size_t out_size, bool *out_is_url)`
- **`native/include/autostart.h` (`4` functions)**:
  - `bool sc_autostart_resolve_path_custom(const char *xdg_config_home, const char *home, char *out, size_t out_size)`
  - `bool sc_autostart_default_path(char *out, size_t out_size)`
  - `bool sc_autostart_is_enabled(const char *desktop_file_path)`
  - `bool sc_autostart_set_enabled(const char *desktop_file_path, bool enabled)`
- **`native/include/recorder.h` (`6` functions)**:
  - `const char *sc_record_format_to_string(ScRecordFormat fmt)`
  - `const char *sc_record_format_ext(ScRecordFormat fmt)`
  - `bool sc_record_format_from_string(const char *str, ScRecordFormat *out_fmt)`
  - `ScRecorderBackend sc_recorder_select_backend(ScDisplayProtocol proto, ScHasBinaryFn has_bin_fn, void *user_data)`
  - `ScRect sc_recorder_even_rect(ScRect r, int max_w, int max_h)`
  - `size_t sc_recorder_build_argv(ScRecorderBackend backend, ScRecordFormat fmt, const ScRect *region, const char *x11_display, const char *output_path, const char **out_argv, size_t max_args, char *scratch, size_t scratch_sz)`
- **`native/include/capture_backend.h` (`SC_MAX_WINDOWS = 128` + `5` functions)**:
  - `GdkPixbuf *sc_capture_desktop_pixbuf(const ScDisplaySession *session, bool interactive_window, int *out_origin_x, int *out_origin_y)`
  - `GdkPixbuf *sc_capture_wayland_window_interactive(void)`
  - `size_t sc_enumerate_x11_windows(ScWindowInfo *out_windows, size_t max_windows)`
  - `bool sc_copy_pixbuf_to_clipboard(GdkPixbuf *pixbuf, const ScDisplaySession *session)`
  - `bool sc_copy_text_to_clipboard(const char *text, const ScDisplaySession *session)`
- **`native/include/config_store.h` (`2` constants + `6` functions)**:
  - Constants: `SC_CONFIG_SHORTCUT_MAX = 64`, `SC_CONFIG_DEFAULT_SHORTCUT = "Ctrl+Shift+S"`.
  - Functions:
    - `void sc_config_init_defaults(ScConfig *cfg)`
    - `bool sc_config_is_valid_delay(int delay_seconds)`
    - `bool sc_config_resolve_path_custom(const char *xdg_config_home, const char *home, char *out, size_t out_size)`
    - `bool sc_config_default_path(char *out, size_t out_size)`
    - `bool sc_config_load(const char *path, ScConfig *cfg)`
    - `bool sc_config_save(const char *path, const ScConfig *cfg)`
- **`native/include/editor_canvas.h` (`SC_MAX_HISTORY = 40`, `ScEditorStateCb` + `32` functions)**:
  - Callback: `typedef void (*ScEditorStateCb)(void *user_data)`.
  - Lifecycle & Pixbuf State: `ScEditorCanvas *sc_editor_canvas_new(ScEditorStateCb on_state_changed, void *user_data)`, `void sc_editor_canvas_free(ScEditorCanvas *ed)`, `GtkWidget *sc_editor_canvas_widget(ScEditorCanvas *ed)`, `void sc_editor_set_pixbuf(ScEditorCanvas *ed, GdkPixbuf *pixbuf)`, `void sc_editor_reset_to_empty(ScEditorCanvas *ed)`, `bool sc_editor_has_image(const ScEditorCanvas *ed)`, `void sc_editor_get_dimensions(const ScEditorCanvas *ed, int *out_w, int *out_h)`.
  - Tool, Ink, Ruler & Viewport Accessors: `void sc_editor_set_tool(ScEditorCanvas *ed, ScToolKind tool)`, `ScToolKind sc_editor_get_tool(const ScEditorCanvas *ed)`, `void sc_editor_set_color_rgba(ScEditorCanvas *ed, const GdkRGBA *rgba)`, `void sc_editor_get_color_rgba(const ScEditorCanvas *ed, GdkRGBA *out_rgba)`, `void sc_editor_set_stroke_width(ScEditorCanvas *ed, double width)`, `double sc_editor_get_stroke_width(const ScEditorCanvas *ed)`, `void sc_editor_set_ruler_visible(ScEditorCanvas *ed, bool visible)`, `bool sc_editor_get_ruler_visible(const ScEditorCanvas *ed)`, `void sc_editor_set_zoom(ScEditorCanvas *ed, double zoom)`, `double sc_editor_get_zoom(const ScEditorCanvas *ed)`.
  - History, Crop & Rendering: `bool sc_editor_can_undo(const ScEditorCanvas *ed)`, `bool sc_editor_can_redo(const ScEditorCanvas *ed)`, `void sc_editor_undo(ScEditorCanvas *ed)`, `void sc_editor_redo(ScEditorCanvas *ed)`, `void sc_editor_clear_ink(ScEditorCanvas *ed)`, `bool sc_editor_is_crop_active(const ScEditorCanvas *ed)`, `void sc_editor_apply_crop(ScEditorCanvas *ed)`, `void sc_editor_cancel_crop(ScEditorCanvas *ed)`, `GdkPixbuf *sc_editor_render_pixbuf(const ScEditorCanvas *ed)`, `GdkPixbuf *sc_editor_render_unframed_pixbuf(const ScEditorCanvas *ed)`.
  - `v2.2.0` Programmatic Annotation & Beautify Helpers: `void sc_editor_add_text_annotation(ScEditorCanvas *ed, double x, double y, const char *text)`, `void sc_editor_add_step_annotation(ScEditorCanvas *ed, double x, double y)`, `void sc_editor_add_redact_rects(ScEditorCanvas *ed, const ScRect *rects, size_t count)`, `void sc_editor_set_beautify(ScEditorCanvas *ed, const ScBeautifyConfig *cfg)`, `void sc_editor_get_beautify(const ScEditorCanvas *ed, ScBeautifyConfig *out_cfg)`.
- **`native/include/overlay.h` (`5` callback `typedef`s + `3` functions)**:
  - Callbacks: `typedef void (*ScSnipCompletedFn)(GdkPixbuf *captured, ScSnipMode mode, void *user_data)`, `typedef void (*ScSnipCancelledFn)(void *user_data)`, `typedef void (*ScSnipWindowRecaptureFn)(void *user_data)`, `typedef void (*ScColorCopiedFn)(const char *hex_color, void *user_data)`, `typedef void (*ScRegionSelectedFn)(ScRect physical_region, void *user_data)`.
  - Functions:
    - `void sc_launch_capture_overlay(GdkPixbuf *desktop_pixbuf, int origin_x, int origin_y, ScSnipMode initial_mode, const ScWindowInfo *windows, size_t window_count, ScSnipCompletedFn on_completed, ScSnipCancelledFn on_cancelled, ScSnipWindowRecaptureFn on_window_recapture, void *user_data)`
    - `void sc_overlay_set_color_copied_callback(ScColorCopiedFn cb, void *user_data)`
    - `void sc_launch_region_overlay(GdkPixbuf *desktop_pixbuf, int origin_x, int origin_y, bool fullscreen_default, ScRegionSelectedFn on_selected, ScSnipCancelledFn on_cancelled, void *user_data)`
- **`native/include/pin_window.h` (`1` callback `typedef` + `2` functions)**:
  - Callback: `typedef void (*ScPinClosedFn)(ScPinWindow *pin, void *user_data)`.
  - Functions: `ScPinWindow *sc_pin_window_new(GdkPixbuf *pixbuf, const ScDisplaySession *session, ScPinClosedFn on_closed, void *user_data)`, `void sc_pin_window_destroy(ScPinWindow *pin)`.
- **`native/include/global_hotkey.h` (`1` callback `typedef` + `4` functions)**:
  - Callback: `typedef void (*ScHotkeyActivatedFn)(void *user_data)`.
  - Functions: `ScGlobalHotkey *sc_global_hotkey_new(const ScDisplaySession *session, ScHotkeyActivatedFn on_activated, void *user_data)`, `bool sc_global_hotkey_bind(ScGlobalHotkey *hk, guint custom_keyval, GdkModifierType custom_mods)`, `int sc_global_hotkey_x11_conflicts(const ScGlobalHotkey *hk)`, `void sc_global_hotkey_free(ScGlobalHotkey *hk)`.
- **`native/include/tray_sni.h` (`1` callback struct + `3` functions)**:
  - Struct: `ScTrayCallbacks { void (*on_new_snip)(void *user_data); void (*on_open_window)(void *user_data); void (*on_quit)(void *user_data); }`.
  - Functions: `ScTraySni *sc_tray_sni_new(const ScTrayCallbacks *cbs, void *user_data)`, `bool sc_tray_sni_is_registered(const ScTraySni *tray)`, `void sc_tray_sni_free(ScTraySni *tray)`.

#### TypeScript Module Exports (`src/` & `src/vite-env.d.ts`)
- **`src/utils/snipEngine.ts` (`9` constants + `24` pure non-throwing functions)**:
  - Constants: `LAUNCHER_WINDOW_WIDTH = 460`, `LAUNCHER_WINDOW_HEIGHT = 200`, `EDITOR_MIN_WIDTH = 560`, `EDITOR_MIN_HEIGHT = 380`, `EDITOR_CHROME_WIDTH = 48`, `EDITOR_CHROME_HEIGHT = 136`, `DEFAULT_CUSTOM_SHORTCUT: ShortcutBinding`, `SHORTCUT_PRESETS: ReadonlyArray<{ label: string; binding: ShortcutBinding }>`, `DEFAULT_BEAUTIFY_CONFIG: BeautifyConfig`.
  - Functions:
    - `computeSnipWindowDimensions(imageWidth: number, imageHeight: number, workareaWidth = 1920, workareaHeight = 1080): SnipWindowDimensions`
    - `detectLinuxDisplaySession(env: LinuxEnvInput, bins: LinuxBinarySet): DetectedSessionResult`
    - `normalizeRect(start: Point2D, end: Point2D, maxWidth: number, maxHeight: number): RectBounds`
    - `computePolygonBounds(points: Point2D[], maxWidth: number, maxHeight: number): RectBounds | null`
    - `fitRulerToCanvas(canvasWidth: number, canvasHeight: number, prev?: Partial<RulerState>): RulerState`
    - `snapPointToRuler(point: Point2D, ruler: RulerState, snapThreshold = 18): Point2D`
    - `hitTestAnnotation(point: Point2D, op: AnnotationOperation, threshold = 14): boolean`
    - `resolveVersionReleaseMetadata(rawTagOrVersion: string): ReleaseVersionSync`
    - `isModifierOnlyKey(key: string): boolean`
    - `isPrintScreenKey(key: string, code?: string): boolean`
    - `normalizeShortcutKey(key: string, code?: string): string`
    - `formatShortcutBinding(binding: ShortcutBinding): string`
    - `parseShortcutString(formatted: string): ShortcutBinding | null`
    - `isEditableElement(target: { tagName?: string; isContentEditable?: boolean } | null | undefined): boolean`
    - `validateRecordedShortcut(event: KeyboardEventLike): ShortcutValidationResult`
    - `matchesShortcutBinding(event: KeyboardEventLike, binding: ShortcutBinding): boolean`
    - `evaluateCaptureShortcut(event: KeyboardEventLike, options: CaptureShortcutCheckOptions): CaptureShortcutCheckResult`
    - `textCalloutFontSize(strokeWidth: number): number`
    - `stepBadgeRadius(strokeWidth: number): number`
    - `getContrastingTextColor(hexColor: string): '#0f172a' | '#ffffff'`
    - `computeStepNumbers(annotations: ReadonlyArray<AnnotationOperation>): Map<string, number>`
    - `formatHexRgb(r: number, g: number, b: number): string`
    - `computeLoupeLayout(cursorX: number, cursorY: number, viewportW: number, viewportH: number, loupeW = 176, loupeH = 176, offsetPx = 20): LoupeLayout`
    - `computeBeautifiedDimensions(imageWidth: number, imageHeight: number, cfg: BeautifyConfig): { width: number; height: number }`
- **`src/utils/ocrRedact.ts` (`8` non-throwing pure functions)**:
  - `parseOcrTsv(tsv: string): OcrWordBox[]`
  - `joinOcrWords(words: ReadonlyArray<OcrWordBox>): string`
  - `isSensitiveEmail(s: string): boolean`
  - `isSensitiveIpv4(s: string): boolean`
  - `isSensitivePhone(s: string): boolean`
  - `isSensitiveApiToken(s: string): boolean`
  - `findSensitiveOcrRegions(words: ReadonlyArray<OcrWordBox>, maxWidth: number, maxHeight: number): SensitiveOcrMatch[]`
  - `parseQrPayload(rawOutput: string): QrScanResult`
- **`src/utils/canvasEffects.ts` (`1` type + `6` functions)**:
  - `RecordFormat` (`'mp4' | 'webm' | 'gif'`)
  - `drawTextAnnotation(ctx: CanvasRenderingContext2D, op: AnnotationOperation): void`
  - `drawStepBadgeAnnotation(ctx: CanvasRenderingContext2D, op: AnnotationOperation, stepNumber: number): void`
  - `renderBeautifiedCanvas(source: HTMLCanvasElement, cfg: BeautifyConfig): HTMLCanvasElement`
  - `sampleCanvasPixelHex(canvas: HTMLCanvasElement, x: number, y: number): string`
  - `drawLoupeMagnifierPatch(targetCanvas: HTMLCanvasElement, sourceCanvas: HTMLCanvasElement, pxX: number, pxY: number, zoomFactor = 8): void`
  - `createSimulatedRecordingBlob(canvas: HTMLCanvasElement | null, format: RecordFormat): Promise<{ blob: Blob; filenameExt: string; mimeType: string }>`
- **`src/utils/desktopScene.ts` (`3` constants + `4` functions)**:
  - `DESKTOP_WIDTH = 1120`, `DESKTOP_HEIGHT = 620`, `SIMULATED_WINDOWS: SimulatedWindow[]`
  - `getSimulatedDesktopQrRegions(version: string): DesktopQrRegion[]`
  - `getSimulatedDesktopTextRegions(version: string, protocol: DisplayProtocol, desktopName: string, captureDriver: string): DesktopTextRegion[]`
  - `renderSimulatedDebianDesktop(version: string, protocol: DisplayProtocol, desktopName: string, captureDriver: string): HTMLCanvasElement`
  - `extractSubCanvas(source: HTMLCanvasElement, x: number, y: number, width: number, height: number): HTMLCanvasElement`
- **`src/utils/debDownload.ts` (`4` functions, with `.deb` integrity exceptions)**:
  - `decodeBase64ToBytes(base64: string): Uint8Array`
  - `isValidDebianArchiveBytes(bytes: Uint8Array): boolean`
  - `downloadVerifiedDebPackage(release: DebReleasePayload): Promise<void>` — throws `Error` if fallback HTTP `fetch(release.downloadPath)` returns `!res.ok` or if both decoded `debBase64` and fetched bytes fail `isValidDebianArchiveBytes()`
  - `downloadVerifiedSha256Sums(release: DebReleasePayload): void`
- **`src/App.tsx` & `src/components/*.tsx` (Components & Constants)**:
  - `App(): JSX.Element` (default & named export)
  - `Header: React.FC<{ version: string; onDownloadDeb: () => void }>`
  - `CaptureOverlay: React.FC<CaptureOverlayProps>`
  - `PinnedSnipCard: React.FC<PinnedSnipCardProps>`
  - `MIN_EDITOR_ZOOM = 0.25`, `MAX_EDITOR_ZOOM = 4`, `ExportFormat`, `SnipStudio: React.FC<{ version: string; debFilename: string; sessionInfo: DetectedSessionResult }>`
  - `SESSION_PRESETS: SessionPreset[]`, `DisplayDetectionPanel: React.FC<{ activePresetId: string; env: LinuxEnvInput; bins: LinuxBinarySet; detected: DetectedSessionResult; onSelectPreset: (preset: SessionPreset) => void; onChangeEnv: (next: LinuxEnvInput) => void; onChangeBins: (next: LinuxBinarySet) => void }>`
  - `GITHUB_REPO_URL = 'https://github.com/ddastoor/SnipClip'`, `GITHUB_RELEASES_URL = 'https://github.com/ddastoor/SnipClip/releases'`, `DebReleaseSection: React.FC<{ release: DebReleasePayload }>`.

---

## 7. Core Domain Logic, Algorithms & Workflows

### 7.1 Display Detection Cascade, Capture Plan & Reconciliation (`display_detect.c` & `snipEngine.ts`)
- `sc_desktop_is_wlroots()` matches `sway`, `hyprland`, `river`, and `wayfire` case-insensitively.
- `sc_wayland_capture_plan()` produces the exact step sequence (`wlroots+grim -> GRIM first`, otherwise `PORTAL -> GRIM -> SPECTACLE -> GNOME_SCREENSHOT -> GDK_ROOT` when D-Bus is present, or CLI tools first without D-Bus), executed 1:1 by `capture_backend.c`.
- Clipboard reporting excludes `xsel` (`wl-copy` on Wayland, `xclip` / `GtkClipboard` on X11); `sc_copy_text_to_clipboard()` detects live `GdkDisplay` (`GdkWaylandDisplay` vs `GdkX11Display`) when `session == NULL` (e.g., overlay `C` hex copy) so Wayland routes to `wl-copy` and X11 routes to `xclip`.

### 7.2 Geometric Normalization, HiDPI Scaling, Text/Step Badges, Loupe & Beautify (`geometry.c`, `snipEngine.ts`, `editor_canvas.c`)
- **`sc_normalize_rect` / `normalizeRect`**: Sorts inverted endpoints, clamps to `[0, max_w] × [0, max_h]`, rounds with `llround`, and clamps `width <= max_w - x` and `height <= max_h - y`.
- **`sc_scale_rect_to_pixbuf`**: Expands logical widget rectangles outward (`floor`/`ceil`) into physical `GdkPixbuf` pixels.
- **`SC_TOOL_TEXT` & `SC_TOOL_STEP`**: Font size scales with stroke width via `sc_text_font_size` / `textCalloutFontSize`; Step badges use `sc_step_badge_radius` / `stepBadgeRadius`, select black (`#0f172a`) or white (`#ffffff`) numeral contrast via `sc_color_is_light` / `getContrastingTextColor`, and derive numbers dynamically from active step entries (`sc_step_number_at_index` / `computeStepNumbers`) so Undo, Eraser, and Clear Ink keep sequence numbering gap-free.
- **`8x` Pixel Loupe & `#HEX` Picker (`overlay.c`, `geometry.c`, `CaptureOverlay.tsx`)**: `sc_compute_loupe_layout` places the `8x` nearest-neighbor loupe HUD offset from the cursor and automatically flips left/up near viewport edges; `launch_overlay_internal` seeds initial pointer coordinates from `GdkSeat` (or screen center) so pressing unmodified `C` copies `#RRGGBB` immediately.
- **Non-Destructive Beautify (`editor_canvas.c`, `canvasEffects.ts`)**: `sc_compute_beautify_dimensions` clamps padding `[8, 160]` and corner radius `[0, 36]`, rendering backdrop gradient + soft shadow + rounded snip clip in preview, `Copy`, `Save`, and `Pin` while `sc_editor_render_unframed_pixbuf` and `sc_editor_apply_crop` operate on the unframed image.

### 7.3 Offline OCR Text Actions, Sensitive Pattern Detection & QR Parsing (`ocr_redact.c`, `ocrRedact.ts`)
- `sc_ocr_parse_tsv` / `parseOcrTsv` parses Tesseract level-`5` TSV rows (`page`, `block`, `par`, `line`, `word`, `left`, `top`, `width`, `height`, `conf`, `text`), `sc_ocr_join_text` / `joinOcrWords` reconstructs line-aware plain text, and `sc_ocr_find_sensitive_matches` / `findSensitiveOcrRegions` detects emails, phone numbers (ignoring pure version strings like `2.1.0`), IPv4 addresses, and API/Bearer/JWT tokens (`ghp_*`, `sk_*`, `AKIA*`, `"Bearer <token>"` across adjacent line words), pushing a single undoable group of `SC_TOOL_REDACT` rectangles.
- `sc_qr_parse_raw_output` / `parseQrPayload` cleans `zbarimg --quiet --raw` output and detects `http://` / `https://` URLs.

### 7.4 X11 Windows, Hotkeys, Tray SNI, Autostart, Recording & Icons
- **X11 Enumeration & Hotkeys**: `_NET_CLIENT_LIST_STACKING` (`SC_MAX_WINDOWS = 128`, `>= 24×24` px); `XGrabKey` across 4 lock-mask combinations behind `x11_grab_err_handler`.
- **XDG Autostart (`autostart.c`)**: Writes/removes `[Desktop Entry]` with `Exec=snipclip --background` atomically (`0700`/`0600`) under `$XDG_CONFIG_HOME/autostart/snipclip.desktop`, honoring `Hidden=true` and `X-GNOME-Autostart-enabled=false`.
- **Screen Recorder (`recorder.c`, `main.c`)**: `sc_recorder_select_backend` picks `wf-recorder` on Wayland or `ffmpeg` on X11; `on_record_region_selected` clamps non-negative offsets and aligns width/height to even pixels for `yuv420p`; `sc_recorder_build_argv` builds `argv[]` arrays for `.mp4`, `.webm`, and `.gif` without shell interpolation; `Stop & Save` sends `SIGINT` and moves the completed file via `GtkFileChooserDialog`.
- **Icons & `.deb` Verification**: `scripts/generate_icons.py` renders 2×2-supersampled SDF PNGs; `debDownload.ts` enforces `!<arch>\n` + `"debian-binary"` headers.

---

## 8. Authentication, Authorization & Security Controls

- **User Authentication / Session Tokens / RBAC**: **Not Applicable** — local desktop utility and static browser workbench with zero accounts or auth endpoints.
- **OS & Compositor Permission Boundaries**: Wayland screen capture and global shortcuts use user-consented XDG Desktop Portal calls; X11 grabs run under the user's `XAUTHORITY` session.
- **Security & Sanitization Controls**:
  - `probe_loginctl_type()` whitelists `XDG_SESSION_ID` to `[A-Za-z0-9_-]`; all capture, clipboard, OCR (`tesseract`), QR (`zbarimg`), and recording (`wf-recorder`, `ffmpeg`) subprocesses spawn via `g_spawn_sync` / `g_spawn_async_with_pipes` `argv[]` arrays (`never` `sh -c`).
  - `app_show_message_dialog()` uses `"%s"` format guards; `sc_format_display_session_json()` escapes quotes, backslashes, and `< 0x20` bytes (`\u00XX`).
  - `config_store.c` and `autostart.c` create directories at `0700` and commit temp files at `0600` (`fflush` + `fsync` + `rename`).
  - Compiled with `-std=c11 -O2 -Wall -Wextra -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2`; `pipe_png_to_daemon()` ignores `SIGPIPE`; `isValidDebianArchiveBytes()` validates `.deb` `ar` magic bytes; `.gitignore` excludes `.env` and `.env.*`.

---

## 9. External Integrations & Third-Party Services

1. **XDG Desktop Portal & KDE StatusNotifierItem via Session GDBus**: `org.freedesktop.portal.Screenshot`, `org.freedesktop.portal.GlobalShortcuts`, and `org.kde.StatusNotifierWatcher` / `org.kde.StatusNotifierItem` / `com.canonical.dbusmenu`.
2. **X11 Server via `libX11` & GDK**: `_NET_CLIENT_LIST_STACKING`, `XGrabKey`, and `x11grab` recording input.
3. **Optional Linux CLI Helpers**: `grim`, `spectacle`, `gnome-screenshot`, `wl-copy`, `xclip`, `gdbus`, `loginctl`, `tesseract` (`tesseract-ocr`), `zbarimg` (`zbar-tools`), `wf-recorder`, and `ffmpeg`.
4. **Google Fonts CDN (`index.html`)**: `Plus Jakarta Sans` and `JetBrains Mono` with system font fallbacks.
5. **GitHub Actions & GitHub Releases**: CI and `debian:bookworm` `.deb` publishing to `https://github.com/ddastoor/SnipClip`. Zero telemetry or AI cloud APIs exist.

---

## 10. Configuration, Environment Variables & Feature Flags

There are **no feature flags** in SnipClip. Every environment variable, build variable, and persistent configuration key observed in the repository is cataloged below:

| Name | Source / File | Type | Required? | Default Value | Exact Effect |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `XDG_SESSION_TYPE` | `display_detect.c`, `test_native.c`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | Set by display manager | Drives Tier 1 (`wayland`) and Tier 2 (`x11`) protocol detection. |
| `WAYLAND_DISPLAY` | `display_detect.c`, `test_native.c`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | Auto-backfilled from `$XDG_RUNTIME_DIR/wayland-*` | Identifies Wayland socket; Tier 3 detection when `XDG_SESSION_TYPE` is unset. |
| `DISPLAY` | `display_detect.c`, `test_native.c`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | Auto-backfilled from `/tmp/.X11-unix/X*` | Identifies X11/XWayland display (`:0`, `:99`); Tier 4 detection. |
| `XDG_CURRENT_DESKTOP` | `display_detect.c`, `test_native.c`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | `"Generic Linux Desktop"` | Desktop identifier + `wlroots` (`sway`, `hyprland`, `river`, `wayfire`) plan selection. |
| `DESKTOP_SESSION` | `display_detect.c:353` | OS Env (`string`) | Optional | Empty -> `"Generic Linux Desktop"` | Secondary DE fallback in native C when `XDG_CURRENT_DESKTOP` is unset. |
| `XDG_RUNTIME_DIR` | `display_detect.c`, `test_native_elf_and_deb.py` | OS Env (`path`) | Optional | `/run/user/<uid>` fallback on Wayland | Directory scanned via `stat()`/`S_ISSOCK()` for `wayland-[0-9]*` sockets. |
| `XDG_SESSION_ID` | `display_detect.c:213` | OS Env (`string`) | Optional | Falls back to `loginctl show-user <uid>` | Whitelisted to `[A-Za-z0-9_-]` for `loginctl show-session`. |
| `XDG_CONFIG_HOME` | `config_store.c:47`, `autostart.c`, `test_native.c`, `test_native_elf_and_deb.py` | OS Env (`abs path`) | Optional | `$HOME/.config` | Base directory for `snipclip/config.ini` and `autostart/snipclip.desktop`. |
| `HOME` | `config_store.c`, `autostart.c`, `test_native_elf_and_deb.py`, GLib | OS Env (`abs path`) | Optional | Standard Linux `$HOME` | Fallback base for `~/.config/snipclip/config.ini` and `~/.config/autostart/snipclip.desktop`. |
| `XDG_PICTURES_DIR` | `main.c:1318` (via `g_get_user_special_dir(G_USER_DIRECTORY_PICTURES)`) | XDG User Dir | Optional | Unset if `user-dirs.dirs` missing | Initial folder for Save Snip image dialog. |
| `XDG_VIDEOS_DIR` | `main.c:887` (via `g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS)`) | XDG User Dir | Optional | Unset if `user-dirs.dirs` missing | Initial folder for Save Screen Recording dialog. |
| `TMPDIR` | `test_native.c`, `capture_backend.c`, `main.c` (`g_file_open_tmp` / `g_get_tmp_dir`) | OS Env (`abs path`) | Optional | `"/tmp"` | Temp directory for screenshots, OCR/QR scan PNGs, and in-progress recordings. |
| `DBUS_SESSION_BUS_ADDRESS` | `capture_backend.c`, `global_hotkey.c`, `tray_sni.c`, `test_native_elf_and_deb.py` | OS Env (`URI`) | Optional | Standard user session bus | Locates session D-Bus for Portal Screenshot, GlobalShortcuts, and StatusNotifierItem. |
| `GDK_BACKEND` | `display_detect.c`, `test_native_elf_and_deb.py` | GTK Env (`string`) | Optional | Auto-set (`"wayland,x11"`, `"x11"`) when unset | Controls GTK 3 backend initialization before `gtk_init_check()`. |
| `PATH` | `display_detect.c`, `capture_backend.c`, `main.c`, `test_native_elf_and_deb.py` | OS Env (`colon list`) | Optional | `"/usr/local/bin:/usr/bin:/bin"` | Executable lookup for `grim`, `spectacle`, `gnome-screenshot`, `wl-copy`, `xclip`, `gdbus`, `loginctl`, `tesseract`, `zbarimg`, `wf-recorder`, `ffmpeg`. |
| `CC` / `PKG_CONFIG` | `native/Makefile` | Make Vars | Optional | `gcc` / `pkg-config` | Compiler and pkg-config overrides. |
| `DEB_ARCH` | `scripts/build-deb.sh:23` | Build Env (`string`) | Optional | `$(dpkg --print-architecture)` or `amd64` | Overrides Debian package architecture. |
| `GITHUB_REF_NAME` / `GITHUB_REF` / `GITHUB_OUTPUT` | `scripts/build-deb.sh` (`GITHUB_REF_NAME`), `.github/workflows/release-deb.yml` | CI Env (`string`) | Optional | Unset locally | GitHub Actions tag/branch version resolution and workflow outputs. |
| `DEBIAN_FRONTEND` | `.github/workflows/release-deb.yml:40` | CI Env (`string`) | Optional | `noninteractive` (in CI) | Suppresses `apt-get` prompts inside `debian:bookworm`. |
| `XDG_CACHE_HOME` / `NO_AT_BRIDGE` | `linux/tests/test_native_elf_and_deb.py` | Test Env | Optional | `<temp_home>/.cache` / `"1"` | Isolates caches and silences AT-SPI bus warnings under `Xvfb`. |
| `DISABLE_HMR` | `vite.config.ts:18`, `.env.example:30` | Web Env (`string`) | Optional | `"false"` | Disables Vite HMR WebSocket when `'true'`. |
| `snip_mode` / `delay_seconds` / `custom_shortcut` | `$XDG_CONFIG_HOME/snipclip/config.ini` (`[snipclip]`) | INI Keys | Optional | `rectangle` / `0` / `Ctrl+Shift+S` | Persisted native launcher preferences. |
| `snipclip.printScreenEnabled` / `snipclip.customShortcut` | Browser `localStorage` (`SnipStudio.tsx:323,330,583,591`) | Web Storage | Optional | `"true"` / `"Ctrl+Shift+S"` | Persisted Web Workbench capture shortcut preferences. |

---

## 11. Error Handling, Resilience & Observability

- **Native Exit Codes**: `/usr/bin/snipclip` exits **`1`** solely when `gtk_init_check` fails (`main.c:2381–2387`); all other CLI modes, missing optional helpers (`tesseract`, `zbarimg`, `wf-recorder`, `ffmpeg`), absent D-Bus `StatusNotifierWatcher`, and normal runs exit **`0`**.
- **`stderr` Logging & GLib Filter (`main.c`)**: `3` `fprintf(stderr, <fmt>, <args>)` sites in `main.c` (`2219–2224`, `2382–2385`, `2417–2421`); `quiet_monitorless_gdk_log` suppresses benign `gdk_monitor_get_scale_factor` messages when `n_monitors == 0`. All optional helper & GDBus failures degrade cleanly with zero `stderr` spam.
- **Modal `GtkMessageDialog` Sites (`main.c`)**: `app_show_message_dialog` (`"%s"` format-safe) surfaces missing `tesseract`, missing `zbarimg`, empty QR scan, missing `wf-recorder`/`ffmpeg`, recorder spawn/save `GError`, Wayland/desktop capture failure, and image open/save `GError`, plus `GTK_MESSAGE_QUESTION` overwrite confirmation and About/Diagnostics dialog.
- **X11 & Web Resilience**: Scoped `XSetErrorHandler` traps around `_NET_CLIENT_LIST_STACKING` and `XGrabKey`; `try/catch` around `localStorage` and `navigator.clipboard`; honest Web clipboard fallback statuses (`copy-fallback-status`, `ocr-fallback-status`, `qr-copy-fallback`, `capture-loupe-status`); deterministic `jsdom`-safe `createSimulatedRecordingBlob` fallback; and `debDownload.ts` base64-to-`fetch` fallback.

---

## 12. Build, Tooling, Testing & CI/CD Pipeline

- **`native/Makefile`**: `CFLAGS_BASE := -std=c11 -O2 -Wall -Wextra -Iinclude -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2`; `APP_SRCS` compiles all 13 `native/src/*.c` modules and strips `build/snipclip`; `TEST_SRCS` compiles `test_native.c`, `display_detect.c`, `geometry.c`, `config_store.c`, `ocr_redact.c`, `autostart.c`, `recorder.c` with `-lm` ONLY; `GTK_TEST_SRCS` compiles `test_editor_gtk.c`, `editor_canvas.c`, `geometry.c`, `pin_window.c`, `capture_backend.c`, `display_detect.c` under `Xvfb`.
- **6-Stage Test Suite (`scripts/run-tests.sh` / `npm test`)**:
  1. **Stage 1 (`make -C native test`)**: `12` pure-C11 test functions in `native/tests/test_native.c`, **`326` static `assert()` statements** (`4` root-skipped permission checks when `geteuid() == 0`), `-lm` only.
  2. **Stage 2 (`xvfb-run -a -s "-screen 0 1920x1080x24" make -C native test-gtk`)**: `10` GTK 3 / Cairo / `ScPinWindow` test functions in `native/tests/test_editor_gtk.c`, **`397` runtime `CHECK()` verifications** (skips cleanly if `xvfb-run` or `test-gtk:` absent).
  3. **Stage 3 (`python3 -m unittest discover -s linux/tests -p "test_*.py" -v`)**: `NativeElfAndDebPackageTests`, **`12` test methods** (verifies ELF64, `ldd`/GLIBC, CLI, sockets, `Xvfb` `460×200` metrics, `xz`, `t64` `Depends`, optional `Recommends` without new `Depends`/`ldd`, `md5sums`/AppStream/`ddastoor/SnipClip` metadata, X11 `XGrabKey` collision, and `--background` `StatusNotifierItem` over `dbus-run-session` + no-D-Bus `Xvfb`; `2` `Xvfb` tests + `SNI` test skip if `xvfb-run` is missing in minimal containers).
  4. **Stage 4 (`npx --yes tsx --test src/utils/snipEngine.test.ts`)**: **`25 / 25` tests** (display detection, geometry, shortcuts, Text/Step/Loupe/Beautify math, OCR TSV/sensitive/QR helpers, and 5-way `.deb` / `SHA256SUMS` / `releaseInfo.json` parity).
  5. **Stage 5 (`npm run test:ui`)**: **`31 / 31` Vitest + Testing Library tests** in `tests/web-workbench.test.tsx` (`jsdom` + `tests/setup.ts` strict zero-`console.error` guard).
  6. **Stage 6 (`npm run lint` + `npm run build`)**: `tsc --noEmit` (`0` errors across `src/`) and `vite build` (`1,642` modules bundled in `1.43s`).
- **CI/CD Workflows**:
  - `.github/workflows/ci.yml`: `push` (`main`, `master`) + `pull_request` on `ubuntu-latest`, installs `apt` build/Xvfb deps + Node 22, runs `build-deb.sh`, `run-tests.sh` (all 6 stages active), and `npm run build`.
  - `.github/workflows/release-deb.yml`: `push` (`main`/`master` filtered by 6 `paths:` including `VERSION`, `native/**`, `packaging/**`, `scripts/build-deb.sh`, `scripts/generate_icons.py`, `.github/workflows/release-deb.yml`; plus `v*.*.*` tags) + `workflow_dispatch` (`release_version` default `"2.2.0"`), runs inside `debian:bookworm` (`permissions: contents: write`), verifies `make -C native test`, Python `unittest` (`<= GLIBC_2.36`), `dpkg-deb --info`/`--contents`, uploads workflow artifacts (`actions/upload-artifact@v4`), and publishes GitHub Releases (`softprops/action-gh-release@v2`).

---

## 13. Known Constraints, Quirk Behaviors & Technical Debt

- **Active In-Code Comment Markers**: **None observed in source tree** (zero `FIXME`, `HACK`, `XXX`, `BUG`, `WARN`, `DEPRECATED`, or pending task markers across all 70 tracked files).
- **Hardcoded Limits & Geometry Thresholds**:
  - `SC_MAX_WINDOWS = 128`, `1024` X11 `XA_WINDOW` cap, `< 24×24` px ignored, `44`-char overlay badge title truncation; `SC_MAX_HISTORY = 40` in C vs `30` in Web; `SC_CONFIG_LINE_MAX = 512`, `SC_CONFIG_SHORTCUT_MAX = 64`; selection minimums `6×6` logical / `8×8` physical in C vs `12×12` rect/crop in Web.
- **Platform & Implementation Quirks**:
  1. **Local `GLIBC_2.38` vs. Release `GLIBC_2.36` `.deb`**: In-repo `.deb` built on `GLIBC 2.39` references `GLIBC_2.38`; Debian 12 / Ubuntu 22.04 compatibility (`<= GLIBC_2.36`) is produced by `.github/workflows/release-deb.yml` inside `debian:bookworm`.
  2. **Non-Reproducible Build Timestamps**: `scripts/build-deb.sh` embeds fresh UTC timestamps into `metainfo.xml`, `changelog.Debian.gz`, `.deb`, `SHA256SUMS`, and `releaseInfo.json` on each run.
  3. **Bound-Without-`listen()` Wayland Socket Test Constraint**: `display_detect.c` probes sockets strictly via `stat()` + `S_ISSOCK()` without `connect()`.
  4. **Global `SIGPIPE` & Clipboard Return Value**: `pipe_png_to_daemon()` (`capture_backend.c`) ignores `SIGPIPE` globally, and `sc_copy_pixbuf_to_clipboard()` / `sc_copy_text_to_clipboard()` return `true` once PNG/UTF-8 encoding succeeds.
  5. **Recording Offset Normalization**: `on_record_region_selected()` clamps negative multi-monitor coordinates to `>= 0` and aligns width/height to even dimensions for `ffmpeg` `x11grab` (`yuv420p`), while Web recording falls back deterministically to a metadata payload Blob when `MediaRecorder` / `canvas.captureStream` is unavailable (`jsdom`).
  6. **Web `npm run lint` Scope & Parity Notes**: `tsconfig.json` includes `["src"]` only (excluding `tests/`); standalone `snipEngine.test.ts` Test 18 expects `native/build/snipclip` to be compiled first; Web `validateRecordedShortcut()` permits `Ctrl+C`/`Ctrl+S` (blocking `Ctrl+P`, `Ctrl+Z`, `Ctrl+Shift+Z`, `Ctrl+Y`, `Tab`, `Enter`).
