<!-- spec-baseline-commit: 6ea10ee6011f3fa8409c5fceb5bb0336801c20f5 -->
# SnipClip — Exhaustive "As-Is" System Specification (`v2.1.0`)

> **Document Scope & Ground-Truth Guarantee**: This specification documents the exact, verified **as-is** implementation of the `ddastoor/SnipClip` repository (`main`, version `2.1.0`, baseline commit `6ea10ee6011f3fa8409c5fceb5bb0336801c20f5`). Every file path, C struct, GTK widget hierarchy, TypeScript symbol, CLI flag, GDBus call, Debian packaging rule, environment variable, CI workflow, and test assertion below has been verified directly against source files in the repository.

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

The repository implements a **dual-surface architecture** synchronized to a single semantic version (`VERSION` = `2.1.0`):

1. **Native Compiled Linux Desktop Application (`native/`, `packaging/`, `scripts/`)**:
   - Produces a stripped 64-bit C11 ELF executable (`/usr/bin/snipclip`, `129,240` bytes, compiled from 8 C11 modules in `native/src/*.c` with GTK 3, Cairo, GdkPixbuf, GIO/GDBus, and `libX11`) packaged inside an `xz`-compressed Debian binary archive (`snipclip_2.1.0_amd64.deb`, `59,992` bytes).
   - **Zero interpreted runtime dependencies**: `/usr/bin/snipclip` contains no Python, Node.js, or Electron runtime; `python3` is used only at build time (`scripts/generate_icons.py`) and in the integration test suite (`linux/tests/test_native_elf_and_deb.py`).
   - **Automatic GUI Startup Display Detection & 1:1 Capture Plan**: Prior to calling `gtk_init_check()`, the binary executes a 7-tier cascade across `XDG_SESSION_TYPE`, `WAYLAND_DISPLAY`, `DISPLAY`, `loginctl`, `$XDG_RUNTIME_DIR/wayland-*` (or `/run/user/<uid>/wayland-*`), and `/tmp/.X11-unix/X*` sockets, bootstraps `GDK_BACKEND` / `WAYLAND_DISPLAY` / `XDG_RUNTIME_DIR` / `DISPLAY`, reconciles against the live `GdkDisplay` runtime type (`GdkWaylandDisplay` vs `GdkX11Display`), and executes `sc_wayland_capture_plan()` matching the reported `capture_driver` 1:1.
   - **Windows 11 Snipping Tool UX, Persistence, HiDPI & Global Hotkeys**: Opens in a compact **`460×200` px** launcher window (or starts resident and hidden via `--background`); persists user preferences (`snip_mode`, `delay_seconds`, `custom_shortcut`) atomically in `$XDG_CONFIG_HOME/snipclip/config.ini`; registers system-wide `PrintScreen` and custom capture hotkeys via X11 `XGrabKey` and async Wayland `org.freedesktop.portal.GlobalShortcuts`; supports **4 snip modes** (`Rectangle`, `Window`, `Fullscreen`, `Freeform` lasso) with HiDPI logical-to-physical coordinate scaling (`sc_scale_rect_to_pixbuf`) and multi-monitor fullscreen (`GDK_FULLSCREEN_ON_ALL_MONITORS`), **4 delay timers** (`0s`, `3s`, `5s`, `10s`), **10 canvas tools** (`Pen`, `Highlighter`, `Eraser`, `Rect`, `Ellipse`, `Line`, `Arrow`, `Redact`, `Pixelate`/`Blur`, `Crop`), a draggable/rotatable **graduated Ruler** (`0°–180°` in native C with straight-edge stroke snapping), **Zoom** (`25%–400%`), **40-step Undo/Redo**, dual-layer **Clipboard persistence** (`GtkClipboard` + `wl-copy` or `xclip`), and **PNG/JPEG file export**.

2. **Interactive React 19 + TypeScript Web Workbench (`src/`, `tests/`, `index.html`, `public/`)**:
   - A client-side Vite 6 Single-Page Application (SPA) styled with Tailwind CSS v4 that runs completely in the browser with **zero backend server**.
   - Provides three interactive sections verified by an automated 18-test Vitest + React Testing Library suite (`tests/web-workbench.test.tsx`):
     1. **Snipping Studio (`src/components/SnipStudio.tsx`)**: A live HTML5 `<canvas>` simulation of the `460×200` launcher, simulated `1120×620` Debian 12 desktop (`src/utils/desktopScene.ts`), fullscreen capture overlay, all 4 snip modes, delay countdowns, all 10 annotation tools + ruler (angle slider `0°–179°` and wheel `±5°` rotation) + crop + `25%–400%` zoom (`Ctrl/Cmd+Wheel` + toolbar buttons) + 30-step undo/redo, `localStorage`-backed `PrintScreen` / custom shortcut recorder, honest clipboard export feedback, and PNG/JPEG download toggle.
     2. **Display Detection Explorer (`src/components/DisplayDetectionPanel.tsx`)**: Interactive simulator for testing how session environment variables (`XDG_SESSION_TYPE`, `WAYLAND_DISPLAY`, `DISPLAY`, `XDG_CURRENT_DESKTOP`) and 6 optional helper toggles (`xdg-desktop-portal`, `grim`, `wl-copy`, `xclip`, `spectacle`, `gnome-screenshot`) resolve SnipClip's startup capture and clipboard pipeline, coupled live to the Snipping Studio's simulated desktop.
     3. **Debian Package & GitHub Release Showcase (`src/components/DebReleaseSection.tsx`)**: Displays canonical `ddastoor/SnipClip` `src/data/releaseInfo.json` metadata, outbound links to [`github.com/ddastoor/SnipClip/releases`](https://github.com/ddastoor/SnipClip/releases), interactive GitHub tag-to-`.deb` version sync preview, inspectable `DEBIAN/control` / verbatim `?raw` `release-deb.yml` / 16-file `.deb` file tree tabs, and a magic-byte verified (`!<arch>\n` + `debian-binary`) `.deb` and `SHA256SUMS` downloader (`src/utils/debDownload.ts`) backed by embedded base64 (`debBase64`) with static `/releases/snipclip_2.1.0_amd64.deb` fallback.

---

## 2. Tech Stack, Runtime & Dependencies

### 2.1 Toolchain & Library Versions: Local / CI Host vs. Official Release Container

| Layer / Component | Local / Ubuntu 24.04-Base Host (Verified As-Is) | Official Release Container (`.github/workflows/release-deb.yml`) | Role in SnipClip |
| :--- | :--- | :--- | :--- |
| **Operating System** | Ubuntu `24.04` / Zorin OS (`amd64`) | `debian:bookworm` (Debian 12, `amd64`) | Build & test host OS |
| **C Compiler** | `gcc` `13.3.0` (`-std=c11 -O2 -Wall -Wextra -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2`) | `gcc` `12.2.0` (Debian Bookworm `build-essential`) | Compiles `native/build/snipclip`, `test_snipclip_native`, and `test_editor_gtk` |
| **Build Automation** | GNU Make `4.3`, `pkg-config`, `binutils` (`strip`, `ar`, `objdump`) | GNU Make `4.3`, `pkg-config`, `binutils` | Native C compilation, symbol stripping, ELF/ar inspection |
| **GNU C Library (`libc6`)** | `GLIBC 2.39` (emits `GLIBC_2.38` symbol ceiling in local `.deb`) | `GLIBC 2.36` (enforces `<= GLIBC_2.36` ceiling for multi-distro `.deb` portability) | Standard C / POSIX runtime (`libc.so.6`, `libm.so.6`) |
| **GTK 3 (`gtk+-3.0`)** | `3.24.41` (`libgtk-3-dev` / `libgtk-3-0t64`) | `3.24.38` (`libgtk-3-dev` / `libgtk-3-0`) | Native windowing, widgets, CSS provider, clipboard, dialogs |
| **GLib / GIO / GDBus (`gio-2.0`)** | `2.80.0` (`libglib2.0-0t64`) | `2.74.6` (`libglib2.0-0`) | Main loop, process spawning, D-Bus Screenshot & GlobalShortcuts Portal clients |
| **Cairo (`cairo`)** | `1.18.0` (`libcairo2`) | `1.16.0` (`libcairo2`) | 2D vector rendering for overlay cutouts, ink strokes, shapes, ruler, mosaic |
| **GdkPixbuf (`gdk-pixbuf-2.0`)** | `2.42.10` | `2.42.10` | Raster pixel buffers, cropping, PNG/JPEG encoding/decoding |
| **X11 Client Library (`x11`)** | `1.8.7` (`libx11-dev` / `libx11-6`) | `1.8.4` (`libx11-dev` / `libx11-6`) | Direct `_NET_CLIENT_LIST_STACKING` window snapping & root `XGrabKey` hotkeys |
| **Debian Packager** | `dpkg-deb` `1.22.x` (forced `-Zxz --uniform-compression`) | `dpkg-deb` `1.21.22` (`-Zxz --uniform-compression`) | Builds `snipclip_2.1.0_amd64.deb` without Ubuntu's default `zstd` compression |
| **Headless X Server** | `Xvfb` + `xauth` | Installed in `.github/workflows/ci.yml` (`ubuntu-latest`); omitted in `debian:bookworm` release container | Executes `make -C native test-gtk`, `--print-ui-metrics`, and X11 `XGrabKey` collision tests |
| **Python** | `Python 3.12` (stdlib only: `zlib`, `struct`, `unittest`, `ctypes`, `xml.etree`) | `Python 3.11.x` (Debian Bookworm `python3`) | Build-time PNG icon generator & 10-test ELF/`.deb` integration runner |
| **Node.js & npm** | Node.js `v22.x LTS`, `npm` | Node.js `22` (`actions/setup-node@v4` in `ci.yml`; omitted in `release-deb.yml`) | Web Workbench dev server, production bundle, `node:test`, and `vitest` UI runner |

> [!IMPORTANT]
> **ABI Portability Distinction (`GLIBC_2.38` vs `GLIBC_2.36`)**: Because `public/releases/snipclip_2.1.0_amd64.deb` currently committed in Git (`sha256: 87b2b61881d43014bc293e64d20b1a5fd43aad6836a507b9cd8b1bb424592eb4`, `59,992` bytes, built `2026-11-25T11:40:18Z`) was built on a `GLIBC 2.39` host with `-D_FORTIFY_SOURCE=2`, `objdump -T` shows its embedded `/usr/bin/snipclip` (`129,240` bytes) references `GLIBC_2.38`. Consequently, the in-repo `.deb` binary executes natively on Ubuntu 24.04+, Zorin OS, Mint 22, and Debian 13+, whereas official GitHub Release `.deb` assets built by `.github/workflows/release-deb.yml` inside `debian:bookworm` cap symbols at `<= GLIBC_2.36` so they also run on Debian 12 and Ubuntu 22.04.

### 2.2 Web Workbench `package.json` Dependencies

Manifest metadata (`package.json` lines 1–5): `"name": "snipclip"`, `"private": true`, `"version": "2.1.0"`, `"type": "module"`. No lockfile (`package-lock.json`, `pnpm-lock.yaml`, or `yarn.lock`) is committed to the repository; CI installs via `npm install --no-package-lock --no-audit --no-fund` when `package-lock.json` is absent.

| Category | Package | Version Constraint | Concrete Role in Codebase |
| :--- | :--- | :--- | :--- |
| **Runtime (`dependencies`, L15–19)** | `lucide-react` | `^0.511.0` | Vector toolbar and UI icons across `Header.tsx`, `SnipStudio.tsx`, `DisplayDetectionPanel.tsx`, and `DebReleaseSection.tsx` |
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
  `xdg-desktop-portal, xdg-desktop-portal-gtk | xdg-desktop-portal-kde | xdg-desktop-portal-gnome, wl-clipboard, xclip, grim, desktop-file-utils, shared-mime-info`

---

## 3. Repository Structure & Module Inventory

Git tracks **56** files in `HEAD` (`git ls-files`): `scripts/build-deb.sh`, `scripts/generate_icons.py`, and `scripts/run-tests.sh` carry executable file mode **`100755`**, while the remaining `53` source, packaging, test, artifact, and documentation files carry **`100644`**.

```text
SnipClip/
├── .github/
│   └── workflows/
│       ├── ci.yml                          # Push/PR CI on ubuntu-latest: apt deps, Node 22, build-deb.sh, 6-stage run-tests.sh, npm run build
│       └── release-deb.yml                 # Release pipeline in debian:bookworm container: builds ABI-portable .deb + publishes GitHub Release
├── linux/
│   └── tests/
│       ├── __pycache__/                    # [GITIGNORED] Python bytecode cache from unittest runs
│       └── test_native_elf_and_deb.py      # 10-method Python unittest suite verifying ELF64, ldd/GLIBC, CLI, Xvfb 460x200 UI, xz .deb, t64 deps, canonical ddastoor/SnipClip metadata, and X11 XGrabKey collision handling
├── native/
│   ├── build/                              # [GITIGNORED] Compiled C artifacts: stripped `snipclip` ELF + `test_snipclip_native` + `test_editor_gtk`
│   ├── include/
│   │   ├── capture_backend.h               # Screen capture, Wayland interactive window portal, libX11 window enumeration (SC_MAX_WINDOWS=128), and clipboard daemon declarations
│   │   ├── config_store.h                  # Pure-C11/POSIX preference store ($XDG_CONFIG_HOME/snipclip/config.ini) for snip_mode, delay_seconds, custom_shortcut
│   │   ├── display_detect.h                # ScDisplayProtocol, ScDisplaySession, 7-tier detector, env bootstrap, GdkDisplay reconciler, 1:1 sc_wayland_capture_plan, JSON serializer, path normalizer
│   │   ├── editor_canvas.h                 # Opaque ScEditorCanvas widget API: tools, ink color/width, ruler, zoom, 40-step undo/redo (SC_MAX_HISTORY), crop, flattened pixbuf export
│   │   ├── geometry.h                      # Pure math types, sc_normalize_rect, sc_scale_rect_to_pixbuf (HiDPI), window-sizing constants (460x200), hit-testing & ruler snapping APIs
│   │   ├── global_hotkey.h                 # System-wide hotkey API (X11 XGrabKey + async Wayland org.freedesktop.portal.GlobalShortcuts)
│   │   ├── overlay.h                       # Fullscreen HiDPI-aware capture overlay API (sc_launch_capture_overlay) & completion/cancel/Wayland-window-recapture callbacks
│   │   └── snipclip_version.h              # Auto-generated C macros (SNIPCLIP_VERSION="2.1.0", SNIPCLIP_DEB_FILENAME, SNIPCLIP_RELEASE_TAG) synced by scripts/build-deb.sh
│   ├── src/
│   │   ├── capture_backend.c               # GDBus XDG Portal Screenshot client, sc_wayland_capture_plan executor, multi-monitor GDK root grab, libX11 stacking query, SIGPIPE-safe wl-copy/xclip pipe
│   │   ├── config_store.c                  # GTK/GLib-free INI parser & atomic writer (0700 parent dirs + 0600 temp file + fsync + rename)
│   │   ├── display_detect.c                # Environment/socket/loginctl cascade, GDK_BACKEND bootstrap, wlroots+grim capture plan, \u00XX-escaped JSON formatter, %f / file:// URI decoder
│   │   ├── editor_canvas.c                 # Cairo custom GtkDrawingArea annotation engine, alpha-preserving 10x10 pixelate mosaic, graduated ruler, crop overlay, 40-slot undo/redo stacks
│   │   ├── geometry.c                      # Pure C11 math implementation (clamped rect normalization, HiDPI rect scaling, polygon bbox/raycast, arrow wings, ruler fit/snap, window sizing)
│   │   ├── global_hotkey.c                 # Root XGrabKey across NumLock/CapsLock masks behind X11 error trap + async GDBus GlobalShortcuts session with atomic ref-counted HkBox
│   │   ├── main.c                          # CLI parser (--background, --mode, --delay, --shortcut, --capture-now, --detect-display, --print-ui-metrics), config.ini load/save, GTK startup, CSS, 460x200 launcher & editor UI, shortcut recorder, GError file dialogs
│   │   └── overlay.c                       # Undecorated all-monitors fullscreen Cairo overlay, HiDPI logical-to-physical scaling, mode switcher pill, even-odd dim cutout, Wayland window recapture
│   ├── tests/
│   │   ├── test_editor_gtk.c               # Headless GTK 3 / Cairo canvas test binary (7 suites, 309 runtime CHECK() verifications across all 10 tools, alpha pixelate, 40-step undo eviction, ruler snap, crop)
│   │   └── test_native.c                   # Headless pure-C11 unit test binary (7 suites, 139 static assert() statements) linked with -lm only (zero GTK/X11 dependencies)
│   └── Makefile                            # Builds build/snipclip (stripped), build/test_snipclip_native (-lm), and build/test_editor_gtk (test-gtk target)
├── packaging/
│   ├── snipclip.desktop                    # Freedesktop launcher (`Exec=snipclip %f`) + 3 desktop context actions (RectSnip, WindowSnip, FullSnip)
│   ├── snipclip.menu                       # Legacy Debian Menu entry (`Applications/Graphics`, `/usr/bin/snipclip`)
│   └── snipclip.svg                        # Scalable 128x128 vector app icon (dark slate badge #0F172A, dashed cyan frame #38BDF8, white scissors #F8FAFC)
├── public/
│   └── releases/
│       ├── SHA256SUMS                      # Standard sha256sum manifest for snipclip_2.1.0_amd64.deb
│       └── snipclip_2.1.0_amd64.deb        # Built xz-compressed Debian binary package (59,992 bytes) served statically at /releases/snipclip_2.1.0_amd64.deb
├── scripts/
│   ├── build-deb.sh                        # [Mode 100755 in Git] Master release script: syncs VERSION + snipclip_version.h, compiles C, stages .deb, writes SHA256SUMS & releaseInfo.json
│   ├── generate_icons.py                   # [Mode 100755 in Git] Deterministic pure-Python 2x2-supersampled SDF rasterizer generating 16..256px hicolor/pixmap/app PNG icons
│   └── run-tests.sh                        # [Mode 100755 in Git] 6-stage unified test runner: C unit -> Xvfb GTK canvas -> Python ELF/.deb -> TS node:test -> Vitest UI -> tsc --noEmit
├── src/
│   ├── components/
│   │   ├── DebReleaseSection.tsx           # Web section #debian-package & #github-release: metrics, install commands, tag->version simulator, ?raw release-deb.yml & 16-file tree tabs, .deb download, GitHub Releases link
│   │   ├── DisplayDetectionPanel.tsx       # Web section #display-detection: 5 Linux desktop presets, live env/binary controls, resolved 7-row startup telemetry table
│   │   ├── Header.tsx                      # Sticky top navigation bar (#studio, #display-detection, #debian-package, #github-release), GitHub Releases link + primary Download .deb CTA
│   │   └── SnipStudio.tsx                  # Web section #studio: interactive 460x200 launcher, 1120x620 capture overlay, dynamic annotation editor (400% zoom, PNG/JPEG export), shortcut recorder
│   ├── data/
│   │   └── releaseInfo.json                # Auto-generated 14-key JSON artifact manifest including full base64-encoded .deb payload (`debBase64`, 79,992 chars)
│   ├── utils/
│   │   ├── debDownload.ts                  # Base64 decoder, Debian `!<arch>\n` + `debian-binary` magic-byte validator, and Blob download triggers
│   │   ├── desktopScene.ts                 # Procedural 1120x620 Debian 12 desktop wallpaper & 3 simulated application windows rendered to offscreen HTMLCanvasElement
│   │   ├── snipEngine.test.ts              # 18-test Node `node:test` suite testing TS geometry/detection/shortcuts + 5-way parity across VERSION, C header, ELF, and .deb
│   │   └── snipEngine.ts                   # Pure TypeScript domain engine (3 enums, 14 interfaces, 8 constants, 17 exported functions) mirroring native C logic
│   ├── App.tsx                             # Top-level React state coordinator linking session presets/custom env inputs across SnipStudio, DisplayDetectionPanel, DebReleaseSection, and footer links
│   ├── index.css                           # Tailwind CSS v4 import and custom `@theme` typography tokens (`Plus Jakarta Sans`, `JetBrains Mono`)
│   ├── main.tsx                            # Browser React 19 entry point mounting `<StrictMode><App /></StrictMode>` into `#root`
│   └── vite-env.d.ts                       # Vite client ambient types (`/// <reference types="vite/client" />`) enabling `?raw` asset imports
├── tests/
│   ├── setup.ts                            # Vitest jsdom setup: deterministic CanvasRenderingContext2D & pointer-capture polyfills + strict zero-console.error enforcement
│   └── web-workbench.test.tsx              # 18-test Vitest + React Testing Library UI suite covering all 14 data-testid hooks, 400% zoom, ruler wheel, PNG/JPEG export, clipboard fallbacks, and .deb tabs
├── dist/                                   # [GITIGNORED] Vite production build output (`dist/index.html`, `dist/assets/*`, copied `public/*`)
├── node_modules/                           # [GITIGNORED] Installed npm packages
├── .env.example                            # Sanitized environment variable reference template (documents runtime/build/CI/Vite variables)
├── .gitignore                              # Ignores node_modules/, dist/, native/build/, __pycache__/, *.py[cod], .DS_Store, *.swp, .env, .env.* (except !.env.example)
├── index.html                              # Vite HTML entry shell loading Google Fonts (`Plus Jakarta Sans`, `JetBrains Mono`) and `/src/main.tsx`
├── metadata.json                           # Sanitized project metadata file (`requestFramePermissions: []`, `majorCapabilities: []`)
├── package.json                            # Web Workbench manifest (`version: "2.1.0"`, `"type": "module"`, 7 npm scripts including `test` and `test:ui`)
├── README.md                               # Public-facing overview, graphical `.deb` install instructions, and build/test quickstart
├── SPEC.md                                 # Exhaustive "As-Is" System Specification
├── todo.md                                 # Actionable continuation tracker, completed roadmap ledger, and guardrails log
├── tsconfig.json                           # TypeScript ~5.8.2 compiler config (`strict: true`, `noEmit: true`, `moduleResolution: "bundler"`, `include: ["src"]`, `@/*` path alias)
├── VERSION                                 # Single-line canonical semantic version source of truth (`2.1.0\n`)
└── vite.config.ts                          # Vite 6 + Vitest config (`react()`, `tailwindcss()`, `@` alias, `port: 3000`, `host: '0.0.0.0'`, `jsdom` test runner)
```

---

## 4. System Architecture & Execution Lifecycle

### 4.1 Component Architecture Diagram

```mermaid
flowchart TD
    subgraph Shared_Truth["Version, Packaging & CI Synchronization"]
        VER["VERSION (2.1.0)"]
        BLD["scripts/build-deb.sh"]
        ICONS["scripts/generate_icons.py"]
        VHDR["native/include/snipclip_version.h"]
        DEB["public/releases/snipclip_2.1.0_amd64.deb"]
        SUMS["public/releases/SHA256SUMS"]
        RJSON["src/data/releaseInfo.json (includes debBase64)"]
        CIYML[".github/workflows/ci.yml"]
        RELYML[".github/workflows/release-deb.yml"]
        TESTSH["scripts/run-tests.sh"]
    end

    subgraph Native_GTK_App["Native Linux Desktop App (/usr/bin/snipclip)"]
        MAIN["native/src/main.c (CLI + GtkWindow + File/Shortcut Dialogs)"]
        CFG["native/src/config_store.c (config.ini)"]
        DDET["native/src/display_detect.c (7-Tier Cascade + Capture Plan)"]
        GEOM["native/src/geometry.c (Pure C11 Math, Sizing & HiDPI Scale)"]
        CAP["native/src/capture_backend.c (Capture + Window Tree + Clipboard)"]
        OVL["native/src/overlay.c (HiDPI Multi-Monitor Cairo Overlay)"]
        ED["native/src/editor_canvas.c (Cairo Annotation & Crop Engine)"]
        HK["native/src/global_hotkey.c (System-Wide Capture Hotkeys)"]
    end

    subgraph Linux_OS_Interfaces["Linux Desktop & Session Services"]
        PORTAL["GDBus org.freedesktop.portal (Screenshot & GlobalShortcuts)"]
        WL_CLI["Wayland Helpers (grim / spectacle / gnome-screenshot / wl-copy)"]
        X11_LIB["libX11 (_NET_CLIENT_LIST_STACKING + XGrabKey) + GDK Root + xclip"]
        LOGINCTL["systemd loginctl + Wayland/X11 UNIX Sockets"]
    end

    subgraph Web_Workbench["React 19 + Vite 6 Web Workbench (src/)"]
        APP["src/App.tsx"]
        HDR["src/components/Header.tsx"]
        STUDIO["src/components/SnipStudio.tsx"]
        DPANEL["src/components/DisplayDetectionPanel.tsx"]
        DEBSEC["src/components/DebReleaseSection.tsx"]
        SENG["src/utils/snipEngine.ts (17 Pure Functions)"]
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
    MAIN --> DDET
    MAIN --> GEOM
    MAIN --> CAP
    MAIN --> OVL
    MAIN --> ED
    MAIN --> HK
    OVL --> GEOM
    ED --> GEOM
    CAP --> DDET
    DDET --> LOGINCTL
    CAP --> PORTAL
    CAP --> WL_CLI
    CAP --> X11_LIB
    HK --> PORTAL
    HK --> X11_LIB

    RJSON --> APP
    RELYML -. "?raw import" .-> DEBSEC
    DEB -. "Fallback fetch" .-> DDOWN
    APP --> HDR
    APP --> STUDIO
    APP --> DPANEL
    APP --> DEBSEC
    STUDIO --> SENG
    STUDIO --> DSCENE
    DPANEL --> SENG
    DEBSEC --> SENG
    DEBSEC --> DDOWN
    APP --> DDOWN
```

### 4.2 End-to-End Flow A: Native `/usr/bin/snipclip` Startup, Capture, Overlay, Annotation & Export

```mermaid
sequenceDiagram
    actor User
    participant Main as "main.c (ScApp)"
    participant Cfg as "config_store.c"
    participant Detect as "display_detect.c"
    participant GTK as "GTK 3 / GdkDisplay"
    participant Hk as "global_hotkey.c"
    participant Cap as "capture_backend.c"
    participant Ovl as "overlay.c (ScOverlayCtx)"
    participant Ed as "editor_canvas.c (ScEditorCanvas)"

    User->>Main: Launch /usr/bin/snipclip (App Menu snipclip %f, CLI, or --background)
    Main->>Cfg: sc_config_default_path() + sc_config_load() ($XDG_CONFIG_HOME/snipclip/config.ini)
    Main->>Main: Parse CLI overrides (--mode, --delay, --shortcut, --background) & sc_normalize_launcher_path()
    Main->>Detect: sc_detect_display_session() (env -> loginctl -> UNIX sockets)
    Detect-->>Main: ScDisplaySession (protocol, gdk_backend, capture_driver, clipboard_driver)
    Main->>Detect: sc_bootstrap_display_env(session)
    Main->>GTK: gtk_init_check(argc, argv) + sc_reconcile_with_gdk_backend_name()
    Main->>Ed: sc_editor_canvas_new(on_editor_state_changed, app)
    Main->>Main: build_main_window() -> 460x200 Launcher (hidden when --background)
    Main->>Hk: sc_global_hotkey_new() + sc_global_hotkey_bind(PrintScreen + custom_shortcut)

    User->>Main: Click + New or press global/window PrintScreen / custom shortcut
    alt Delay > 0s (3s / 5s / 10s; Esc cancels)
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
    else Full-Desktop Grab + Interactive Overlay
        Main->>Cap: sc_capture_desktop_pixbuf(session, false, ox, oy) via sc_wayland_capture_plan() / GDK root union
        opt X11 Session (regardless of initial snip_mode)
            Main->>Cap: sc_enumerate_x11_windows(wins, 128) via _NET_CLIENT_LIST_STACKING
        end
        Main->>Ovl: sc_launch_capture_overlay(desktop, ox, oy, mode, wins, win_count, on_window_recapture)
        Ovl->>User: All-monitors fullscreen Cairo scrim + HiDPI logical-to-physical mapping
        User->>Ovl: Drag Rectangle / Click X11 Window (or Wayland Portal recapture) / Freeform Lasso / Fullscreen
        Ovl->>Main: on_snip_completed(cropped_pixbuf, mode, app)
    end

    Main->>Ed: sc_editor_set_pixbuf(editor, captured)
    Main->>Cap: sc_copy_pixbuf_to_clipboard(captured, session) (GtkClipboard + SIGPIPE-safe wl-copy/xclip)
    Main->>Main: app_sync_window_mode(app, true) + app_present_window() expands window (560x380..80% workarea)
    User->>Ed: Draw strokes/shapes, snap to Ruler, Crop, Undo/Redo
    User->>Main: Click Copy (Ctrl+C) or Save (Ctrl+S, auto-appends .png & surfaces GError dialogs)
    Main->>Ed: sc_editor_render_pixbuf(editor) -> Clipboard or PNG/JPEG file on disk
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
    Script->>Repo: 1. Write VERSION (2.1.0)
    Script->>Repo: 2. Generate native/include/snipclip_version.h (SNIPCLIP_VERSION, SNIPCLIP_DEB_FILENAME)
    Script->>Make: make -C native clean all && make -C native test
    Make-->>Script: Stripped native/build/snipclip ELF64 + passing 139-assertion C unit test run
    Script->>Script: Create STAGE_DIR (mktemp -d), stage /usr/bin/snipclip (0755), .desktop, .menu, .svg
    Script->>Icons: python3 scripts/generate_icons.py STAGE_DIR
    Icons-->>Script: Render 16,24,32,48,64,128,256px RGBA PNGs into hicolor, pixmaps (64px), usr/share/snipclip (128px)
    Script->>Script: Generate canonical ddastoor/SnipClip metainfo.xml, copyright, changelog.Debian.gz, DEBIAN/{control,postinst,postrm,md5sums}
    Script->>Dpkg: 3. dpkg-deb -Zxz --uniform-compression --root-owner-group --build
    Dpkg-->>Repo: public/releases/snipclip_2.1.0_amd64.deb
    Script->>Repo: 4. sha256sum -> public/releases/SHA256SUMS
    Script->>Repo: 5. Base64-encode .deb + metadata -> src/data/releaseInfo.json
```

### 4.4 Detailed Application Lifecycle & Concurrency Model

#### Native GTK 3 Binary (`native/src/main.c`)
1. **Process Identity, `config.ini` Load & Resilient CLI Parsing (`main.c:1511–1586`)**:
   - Sets `g_set_prgname("snipclip")` and `g_set_application_name("SnipClip")` so Wayland compositors and X11 window managers match `StartupWMClass=snipclip` in `snipclip.desktop`.
   - Initializes `ScConfig` defaults (`rectangle`, `0s`, `Ctrl+Shift+S`), resolves `$XDG_CONFIG_HOME/snipclip/config.ini` (fallback `~/.config/snipclip/config.ini`) via `sc_config_default_path()`, and silently loads saved preferences via `sc_config_load()` **before** parsing `argv` so explicit CLI flags override disk settings for that run without overwriting `config.ini`.
   - Iterates `argv[1..argc-1]` handling `-h`/`--help`, `-v`/`--version`, `--detect-display`, `--print-ui-metrics`, `--capture-now`, `--background`, `-m`/`--mode[=]` (`rectangle|window|fullscreen|freeform`), `-d`/`--delay[=]` (`0|3|5|10`), and `--shortcut[=]` (supporting human specs including `Ctrl++`, `Ctrl+Plus`, `Ctrl+-`, `PrtSc`, and GTK `<Control><Shift>s` syntax, while rejecting reserved editor chords `Ctrl+Z`, `Ctrl+Shift+Z`, `Ctrl+Y`, `Ctrl+C`, `Ctrl+S`, `Ctrl+N`, and `Ctrl+O`).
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
3. **Environment Bootstrap, `gtk_init_check` Reconciliation & Global Hotkeys (`main.c:1597–1695`)**:
   - `sc_bootstrap_display_env()` sets `GDK_BACKEND` (`"wayland,x11"` or `"x11"`) only when unset/empty and backfills blank `WAYLAND_DISPLAY`, `XDG_RUNTIME_DIR`, or `DISPLAY`.
   - Calls `gtk_init_check(&argc, &argv)` (prints error to `stderr` and exits `1` if unreachable), reconciles session state against `G_OBJECT_TYPE_NAME(gdk_display_get_default())` via `sc_reconcile_with_gdk_backend_name()`, and installs `quiet_monitorless_gdk_log` on `"Gdk"` `G_LOG_LEVEL_CRITICAL` when `gdk_display_get_n_monitors(disp) == 0` to silence benign `gdk_monitor_get_scale_factor` messages on headless/nested Wayland compositors.
   - Registers system-wide capture hotkeys via `sc_global_hotkey_new()` + `sc_global_hotkey_bind()` (skipped during `--print-ui-metrics` so metrics remain instant and side-effect-free).
4. **Dual-Mode Window Construction (`build_main_window`, `main.c`)**:
   - Loads `APP_CSS` at `GTK_STYLE_PROVIDER_PRIORITY_APPLICATION` and builds the 5-row vertical `GtkBox`:
     - **Row 1 (`cmd_bar`)**: `+ New` button, Mode `GtkComboBoxText`, Delay `GtkComboBoxText`, expanding spacer, `editor_actions_box` (`Undo`, `Redo`, `Copy`, `Save` — hidden in launcher mode via `hide_with_no_show_all`), `Open` button (visible in both launcher and editor modes), and `⋯` `GtkMenuButton` popover containing **5** buttons (`Open Image (Ctrl+O)` with trailing three-dot ellipsis, `Shortcut: <label>` with trailing three-dot ellipsis, `Close Current Snip`, a horizontal separator, `Display & Version (<PROTO> · v<VER>)`, and `Quit SnipClip`, which provides the GUI exit path when running in `--background` mode).
     - **Row 2 (`annot_scroll`)**: Horizontally scrollable (`GTK_POLICY_AUTOMATIC`, `GTK_POLICY_NEVER`) strip with 10 tool buttons (`Pen`, `Highlight`, `Eraser`, `Rect`, `Ellipse`, `Line`, `Arrow`, `Redact`, `Blur`, `Crop`), `Ruler` toggle, `GtkColorButton` (`#ef4444` default), `GtkScale` stroke width (`1..16`, default `3`), and `Clear Ink` — hidden in launcher mode.
     - **Row 3 (`crop_banner`)**: Contextual blue banner (`Apply Crop`, `Cancel`) — shown only when `has_img && sc_editor_is_crop_active()`.
     - **Row 4 (`scroll`)**: `GtkScrolledWindow` wrapping `ScEditorCanvas`'s `GtkDrawingArea`.
     - **Row 5 (`status_bar`)**: Session summary, status message, dimensions (`"W x H px"`), and zoom percentage (`"100%"`) — hidden in launcher mode.
   - Computes initial window size via `sc_compute_window_size()`: `460×200` when empty; `clamp(image_w + 48, 560, 0.80 * workarea_w) × clamp(image_h + 136, 380, 0.80 * workarea_h)` when an image is loaded. When `--background` is passed, keeps `app->window` hidden until a snip completes or is cancelled from a previously visible window, and `on_window_delete` hides instead of destroying the window.
5. **Teardown (`on_window_destroy` at `main.c:1075–1098` & Post-`gtk_main()` at `main.c:1698–1703`)**:
   - On window destruction, `on_window_destroy()` (`main.c:1075–1098`) removes any active `countdown_timer_id` and `grab_timer_id` via `g_source_remove()`, frees `app->hotkey` via `sc_global_hotkey_free()`, nulls `app->window`, and calls `gtk_main_quit()`.
   - After `gtk_main()` returns (`main.c:1698–1703`), `main()` guards against un-freed `app.hotkey` (e.g., if `window` was never destroyed), frees `app.editor` via `sc_editor_canvas_free()`, and returns `0`.

#### Concurrency & Event-Loop Architecture
- **Native GTK**: Single-threaded GLib/GTK main loop (`gtk_main()`). Periodic countdown ticks (`g_timeout_add(1000, on_countdown_tick, app)`), window hide settle delays (`200` ms when window was visible, `40` ms when hidden), Wayland window recapture delay (`150` ms), and X11/Wayland hotkey activation callbacks (`g_idle_add`) all execute on the GTK main thread. Synchronous Wayland Screenshot Portal capture (`capture_via_xdg_portal_gdbus`) runs a temporary nested `GMainLoop` bounded by `g_timeout_add`. Wayland `GlobalShortcuts` (`global_hotkey.c`) uses non-blocking async GDBus calls guarded by `GCancellable` and an atomic reference-counted `HkBox` (`g_atomic_int_inc` / `g_atomic_int_dec_and_test`) so late callbacks after `sc_global_hotkey_free()` never dereference freed state. Clipboard helper daemons (`wl-copy`, `xclip`) spawn asynchronously via `g_spawn_async_with_pipes` without `G_SPAWN_DO_NOT_REAP_CHILD`, allowing GLib to reap child processes automatically.
- **Web Workbench**: Single-threaded browser event loop driven by React 19 state/refs, `useEffect` timers (`1000` ms countdown interval), `requestAnimationFrame`-free synchronous HTML5 `<canvas>` rendering, capture-phase `window` keyboard listeners, and a native `{ passive: false }` canvas `wheel` listener.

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
| `native/include/geometry.h` | `ScToolKind` | `enum` | `SC_TOOL_PEN = 0`, `SC_TOOL_HIGHLIGHTER = 1`, `SC_TOOL_ERASER = 2`, `SC_TOOL_RECT = 3`, `SC_TOOL_ELLIPSE = 4`, `SC_TOOL_LINE = 5`, `SC_TOOL_ARROW = 6`, `SC_TOOL_REDACT = 7`, `SC_TOOL_PIXELATE = 8`, `SC_TOOL_CROP = 9` |
| `native/include/geometry.h` | `ScPoint`, `ScRect`, `ScRuler` | `struct` | `ScPoint { double x, y; }`; `ScRect { int x, y, width, height; }`; `ScRuler { bool visible; double cx, cy, angle_deg, length, half_thickness; }` |
| `native/include/display_detect.h` | `ScDisplayProtocol` | `enum` | `SC_PROTO_HEADLESS = 0`, `SC_PROTO_WAYLAND = 1`, `SC_PROTO_X11 = 2` |
| `native/include/display_detect.h` | `ScWaylandCaptureStep` | `enum` | `SC_WL_CAPTURE_GRIM = 0`, `SC_WL_CAPTURE_PORTAL = 1`, `SC_WL_CAPTURE_SPECTACLE = 2`, `SC_WL_CAPTURE_GNOME_SCREENSHOT = 3`, `SC_WL_CAPTURE_GDK_ROOT = 4` |
| `native/include/display_detect.h` | `ScDisplaySession` | `struct` | `protocol`, `protocol_name[16]`, `detection_source[128]`, `gdk_backend[32]`, `desktop_environment[64]`, `wayland_display[64]`, `x11_display[64]`, `capture_driver[96]`, `clipboard_driver[64]`, `supports_window_enumeration` |
| `native/include/config_store.h` | `ScConfig` | `struct` | `ScSnipMode snip_mode; int delay_seconds; char custom_shortcut[SC_CONFIG_SHORTCUT_MAX];` (`SC_CONFIG_SHORTCUT_MAX = 64`) |
| `native/include/global_hotkey.h` / `global_hotkey.c` | `ScGlobalHotkey` & `HkBox` | `struct` (opaque) | `session`, `on_activated`, `user_data`, `is_x11`, `custom_keyval`, `custom_mods`, X11 `ScX11Grab grabs[2]` (`4` lock-mask variants each) + `x11_conflicts` + `filter_installed`, Wayland `bus`, `cancellable`, `session_handle`, `custom_trigger[64]`, `request_sub_id`, `activated_sub_id`, `HkBox { volatile gint refs; ScGlobalHotkey *hk; }` |
| `native/include/capture_backend.h` | `ScWindowInfo` | `struct` | `unsigned long window_id; char title[128]; ScRect bounds;` |
| `native/src/overlay.c` | `ScOverlayCtx` | `struct` (private) | `window`, `area`, `desktop_pixbuf`, `origin_x`, `origin_y`, `mode`, `windows[SC_MAX_WINDOWS]`, `window_count`, `hovered_window_idx`, `dragging`, `start_x`, `start_y`, `curr_x`, `curr_y`, `lasso_pts`, `lasso_count`, `lasso_cap`, `btn_rect`, `btn_win`, `btn_full`, `btn_free`, `on_completed`, `on_cancelled`, `on_window_recapture`, `user_data` |
| `native/src/editor_canvas.c` | `ScStrokeItem`, `ScSnapshot`, `ScEditorCanvas` | `struct` (private) | `ScStrokeItem` (`kind`, `color`, `width`, `pts`, `count`, `cap`); `ScSnapshot` (`pixbuf`, `strokes`, `stroke_count`); `ScEditorCanvas` (`area`, `base_pixbuf`, `strokes`, `undo_stack[40]`, `redo_stack[40]`, `tool`, `color`, `stroke_width`, `zoom`, `ruler`, `crop_active`, `crop_rect`, drag state, `on_state_changed`) |
| `native/src/main.c` | `ScApp` | `struct` (private) | `window`, `main_box`, `cmd_bar`, `new_btn`, `mode_combo`, `delay_combo`, `open_btn`, `menu_btn`, `menu_popover`, `shortcut_btn`, `clear_snip_btn`, `editor_actions_box`, `undo_btn`, `redo_btn`, `copy_btn`, `save_btn`, `annot_scroll`, `annot_bar`, `tool_btns[10]`, `ruler_btn`, `color_btn`, `width_scale`, `clear_ink_btn`, `crop_banner`, `status_bar`, `session_lbl`, `status_lbl`, `dim_lbl`, `zoom_lbl`, `editor`, `session`, `snip_mode`, `delay_seconds`, `countdown_remaining`, `countdown_timer_id`, `grab_timer_id`, `capture_in_progress`, `window_was_visible`, `background_mode`, `syncing_ui`, `custom_keyval`, `custom_mods`, `custom_shortcut_label[64]`, `config`, `config_path[4096]`, `have_config_path`, `hotkey` |

### 5.3 Core TypeScript Enums, Interfaces & State Types (`src/`)

- **Exported Enums (`src/utils/snipEngine.ts`)**: `SnipMode` (`Rectangle`, `Window`, `Fullscreen`, `Freeform`), `AnnotationTool` (`Pen`, `Highlighter`, `Eraser`, `Rect`, `Ellipse`, `Line`, `Arrow`, `Redact`, `Pixelate`, `Crop`), `DisplayProtocol` (`Wayland`, `X11`, `Headless`).
- **Exported Interfaces (`src/utils/snipEngine.ts`)**: `Point2D`, `RectBounds`, `RulerState`, `AnnotationOperation`, `LinuxEnvInput`, `LinuxBinarySet` (`7` booleans: `gdbus`, `grim`, `gnomeScreenshot`, `spectacle`, `wlCopy`, `xclip`, `xsel`), `DetectedSessionResult`, `ReleaseVersionSync`, `SnipWindowDimensions`, `ShortcutBinding`, `KeyboardEventLike`, `ShortcutValidationResult`, `CaptureShortcutCheckOptions`, `CaptureShortcutCheckResult`.
- **Additional Exported & Internal Types (`src/`)**: `SimulatedWindow` (exported, `desktopScene.ts`), `DebReleasePayload` (exported, `debDownload.ts`), `SessionPreset` (exported, `DisplayDetectionPanel.tsx`), `ExportFormat` (`'png' | 'jpeg'`, exported, `SnipStudio.tsx`), plus internal types `EditorSnapshot` (`SnipStudio.tsx:71`), `CodeTab` (`'control' | 'workflow' | 'files'`, `DebReleaseSection.tsx:18`), and prop interfaces `HeaderProps`, `SnipStudioProps`, `DisplayDetectionPanelProps`, `DebReleaseSectionProps`.

### 5.4 `src/data/releaseInfo.json` 14-Key Schema

Generated automatically by `scripts/build-deb.sh` (lines 263–280) and verified by `linux/tests/test_native_elf_and_deb.py` and `src/utils/snipEngine.test.ts`:

| JSON Key | Type | Current `v2.1.0` Value / Format |
| :--- | :--- | :--- |
| `packageName` | `string` | `"snipclip"` |
| `version` | `string` | `"2.1.0"` |
| `releaseTag` | `string` | `"v2.1.0"` |
| `architecture` | `string` | `"amd64"` |
| `debFilename` | `string` | `"snipclip_2.1.0_amd64.deb"` |
| `downloadPath` | `string` | `"/releases/snipclip_2.1.0_amd64.deb"` |
| `sha256` | `string` | `"87b2b61881d43014bc293e64d20b1a5fd43aad6836a507b9cd8b1bb424592eb4"` |
| `sha256sumLine` | `string` | `"87b2b61881d43014bc293e64d20b1a5fd43aad6836a507b9cd8b1bb424592eb4  snipclip_2.1.0_amd64.deb"` |
| `sizeBytes` | `number` | `59992` |
| `installedSizeKb` | `number` | `304` |
| `builtAtIso` | `string` | `"2026-11-25T11:40:18Z"` (ISO-8601 UTC) |
| `depends` | `string` | `"libc6 (>= 2.35), libgtk-3-0t64 \| libgtk-3-0, libglib2.0-0t64 \| libglib2.0-0, libcairo2, libx11-6"` |
| `recommends` | `string` | `"xdg-desktop-portal, xdg-desktop-portal-gtk \| xdg-desktop-portal-kde \| xdg-desktop-portal-gnome, wl-clipboard, xclip, grim, desktop-file-utils, shared-mime-info"` |
| `debBase64` | `string` | Single-line RFC 4648 base64 string (`79,992` chars) decoding to exact `59,992`-byte `snipclip_2.1.0_amd64.deb` |

### 5.5 Persistence, Temporary Files & Packaged `.deb` Layout

1. **Native User Preferences (`$XDG_CONFIG_HOME/snipclip/config.ini`)**:
   - Default path: `~/.config/snipclip/config.ini` when `XDG_CONFIG_HOME` is unset or relative (`native/src/config_store.c`).
   - Format: INI `[snipclip]` section storing `snip_mode` (`rectangle|window|fullscreen|freeform`), `delay_seconds` (`0|3|5|10`), and `custom_shortcut` (printable ASCII `0x20..0x7e`, `< 64` bytes). Parent directories are created with mode `0700` and updates are committed atomically (`0600` `<path>.tmp.<pid>` + `fflush` + `fsync` + `rename`).
2. **Browser `localStorage` (`src/components/SnipStudio.tsx`)**:
   - `snipclip.printScreenEnabled` (`SnipStudio.tsx:279, 469`): `"true"` or `"false"` (defaults to `true`).
   - `snipclip.customShortcut` (`SnipStudio.tsx:286, 477`): Formatted shortcut string such as `"Ctrl+Shift+S"` (defaults to `DEFAULT_CUSTOM_SHORTCUT`). Both read/write operations are guarded in `try/catch`.
3. **Temporary & Export Files (`native/src/capture_backend.c`, `native/src/main.c`)**:
   - Portal (`file://<local-path>`) and Wayland CLI screenshots (`g_file_open_tmp("snipclip_XXXXXX.png", &tmp_path, NULL)` respecting `TMPDIR`, defaulting to `/tmp`) are unlinked (`g_unlink`) immediately after loading into `GdkPixbuf`.
   - Save dialog defaults to `g_get_user_special_dir(G_USER_DIRECTORY_PICTURES)` (XDG `user-dirs.dirs` `XDG_PICTURES_DIR`, omitted if `NULL`) and filename `SnipClip-Capture.png`, automatically appending `.png` if an extensionless filename is entered (confirming overwrite via `GTK_MESSAGE_QUESTION` if the resulting `.png` path already exists).
4. **Packaged `.deb` Archive Layout (`snipclip_2.1.0_amd64.deb`, `59,992` B)**:
   - `ar` archive (`!<arch>\n`) containing `debian-binary` (`2.0`), `control.tar.xz` (`control`, `md5sums` with 16 entries, `postinst` `0755`, `postrm` `0755`), and `data.tar.xz` containing **16 regular files**:
     - `/usr/bin/snipclip` (`0755`, **`129,240` bytes** stripped ELF64)
     - `/usr/share/applications/snipclip.desktop` (`0644`)
     - `/usr/share/metainfo/snipclip.metainfo.xml` (`0644`, `io.github.ddastoor` / `https://github.com/ddastoor/SnipClip`)
     - `/usr/share/menu/snipclip` (`0644`)
     - `/usr/share/icons/hicolor/{16x16,24x24,32x32,48x48,64x64,128x128,256x256}/apps/snipclip.png` (`7` files, `0644`)
     - `/usr/share/icons/hicolor/scalable/apps/snipclip.svg` (`0644`)
     - `/usr/share/pixmaps/snipclip.png` (`0644`, `64×64`)
     - `/usr/share/snipclip/snipclip.png` (`0644`, `128×128`)
     - `/usr/share/doc/snipclip/copyright` (`0644`)
     - `/usr/share/doc/snipclip/changelog.Debian.gz` (`0644`)

---

## 6. Interfaces, APIs, Routes, CLI & UI Surface

### 6.1 Network / HTTP API & GDBus IPC Surface

- **HTTP / REST / GraphQL / WebSocket Servers**: **Not Applicable** — zero backend HTTP/RPC servers exist; Vite serves static SPA assets and static files under `public/` (`/releases/snipclip_2.1.0_amd64.deb`, `/releases/SHA256SUMS`).
- **GDBus XDG Desktop Portal Client Contracts (`capture_backend.c` & `global_hotkey.c`)**:
  - **Session Bus**: `G_BUS_TYPE_SESSION`, destination `"org.freedesktop.portal.Desktop"`, object path `"/org/freedesktop/portal/desktop"`.
  - **Screenshot Portal (`capture_backend.c:23–201`)**:
    - Pre-subscribes `org.freedesktop.portal.Request` signal `"Response"` `(ua{sv})` on predicted path `"/org/freedesktop/portal/desktop/request/<sender_sanitized>/snipclip_<pid>_<seq>"` with `G_DBUS_SIGNAL_FLAGS_NO_MATCH_RULE`.
    - Calls `"org.freedesktop.portal.Screenshot"` method `"Screenshot"` with signature `(sa{sv})` (`parent_window = ""`, `opts = {"handle_token": s, "interactive": b, "modal": b}`), reply type `(o)`, timeout **`5000` ms**. If the returned request object path differs from `expected_path`, subscribes an additional listener on `returned_path`.
    - Runs a nested `GMainLoop` bounded by `g_timeout_add(interactive ? 30000 : 8000, on_portal_timeout, &state)` (**`30,000` ms** interactive, **`8,000` ms** non-interactive). On `resp == 0`, reads `"uri"` (`&s`), loads file via `gdk_pixbuf_new_from_file`, and unlinks immediately.
  - **GlobalShortcuts Portal (`global_hotkey.c:206–539, 580–607`)**:
    - Connects asynchronously (`g_bus_get` with `GCancellable` and atomic `HkBox`).
    - Calls `"org.freedesktop.portal.GlobalShortcuts"` method `"CreateSession"` `(a{sv}) -> (o)` (`G_DBUS_CALL_FLAGS_NO_AUTO_START`, timeout `-1`) with `"handle_token"` and `"session_handle_token"`; awaits `Request::Response` `(ua{sv})` with `G_DBUS_SIGNAL_FLAGS_NONE` and extracts `"session_handle"` (accepting `s` or `o`).
    - Subscribes to `"org.freedesktop.portal.GlobalShortcuts"` signal `"Activated"` `(osta{sv})` on `"/org/freedesktop/portal/desktop"`.
    - Calls `"BindShortcuts"` `(oa(sa{sv})sa{sv}) -> (o)` (`G_DBUS_CALL_FLAGS_NO_AUTO_START`, timeout `-1`) binding `"snipclip-print"` (`"preferred_trigger": "Print"`) and, when non-empty and distinct from `"Print"`, `"snipclip-custom"` (`"preferred_trigger": "[CTRL+][ALT+][SHIFT+][LOGO+]<lower_keyval_name>"`).
    - On teardown (`sc_global_hotkey_free`), calls `"org.freedesktop.portal.Session"` method `"Close"` on `session_handle` (`parameters = NULL`, `reply_type = NULL`, `G_DBUS_CALL_FLAGS_NONE`, timeout `-1`), cancels `GCancellable`, and flushes D-Bus.

### 6.2 Native `/usr/bin/snipclip` CLI, Desktop Actions & Shell Scripts

**Synopsis**: `snipclip [options] [image_file]`

| Flag / Argument | Accepted Values | Behavior & Output | Exit Code |
| :--- | :--- | :--- | :--- |
| `-h`, `--help` | None | Prints usage banner (including `--background` and `config.ini` note) to `stdout` and exits immediately. | `0` |
| `-v`, `--version` | None | Prints `SnipClip 2.1.0 (snipclip_2.1.0_amd64.deb, release v2.1.0)\n` to `stdout` and exits immediately. | `0` |
| `--detect-display` | None | Runs `sc_detect_display_session()` and prints 9-key escaped JSON telemetry to `stdout` without requiring an active GUI window. | `0` |
| `--print-ui-metrics` | None | Initializes GTK, constructs hidden launcher window (without registering global hotkeys), measures launcher + `640×400` editor widths, prints 5-key JSON to `stdout`, and exits. | `0` (`1` if `gtk_init_check` fails) |
| `-m MODE`, `--mode MODE`, `--mode=MODE` | `rectangle`, `window`, `fullscreen`, `freeform` | Overrides `config.ini` `snip_mode` for this run without modifying `config.ini` on disk (invalid values silently ignored). | `0` (`1` if no display) |
| `-d SEC`, `--delay SEC`, `--delay=SEC` | `0`, `3`, `5`, `10` | Overrides `config.ini` `delay_seconds` for this run without modifying `config.ini` on disk (invalid values silently ignored). | `0` (`1` if no display) |
| `--capture-now` | None | Starts capture immediately upon GTK main loop idle (`g_idle_add`); hides initial launcher unless `delay > 0`. | `0` (`1` if no display) |
| `--shortcut KEYS`, `--shortcut=KEYS` | Human (`Ctrl+Shift+S`, `Ctrl++`) or GTK (`<Control><Shift>s`) | Overrides `config.ini` capture shortcut for this run (reserved editor chords emit a warning on `stderr` and fall back to `Ctrl+Shift+S`). | `0` (`1` if no display) |
| `--background` | None | Starts resident without presenting the launcher window; `PrintScreen` and custom global hotkeys trigger snips in the background; closing the window hides it. | `0` (`1` if no display) |
| `[image_file]` | File path or `file://` URI | Normalizes first positional argument (ignoring `%f`/`%F`/`%u`/`%U`/`%i`/`%c`/`%k`), loads image into editor (warning to `stderr` if unreadable), and opens in dynamic editor mode. | `0` (`1` if no display) |

**`--detect-display` JSON Output Schema**:
```json
{
  "protocol": "wayland | x11 | headless",
  "detection_source": "XDG_SESSION_TYPE=wayland | WAYLAND_DISPLAY=wayland-0 | DISPLAY=:0 | loginctl session Type=<type> | runtime socket <socket> | /tmp/.X11-unix socket (<display>) | GdkDisplay=<type_name> | no display environment variables or sockets found",
  "gdk_backend": "wayland,x11 | x11 | broadway",
  "desktop_environment": "string (e.g., ubuntu:GNOME, KDE, XFCE, sway, Generic Linux Desktop)",
  "wayland_display": "string (e.g., wayland-0 or empty)",
  "x11_display": "string (e.g., :0 or empty)",
  "capture_driver": "string",
  "clipboard_driver": "string",
  "supports_window_enumeration": true
}
```

**`--print-ui-metrics` JSON Output Schema** (verified under `xvfb-run -a -s "-screen 0 1920x1080x24"`):
```json
{"launcher_default_w":460,"launcher_default_h":200,"launcher_min_w":288,"launcher_nat_w":288,"editor_min_w":462}
```
*(Exact `launcher_min_w` and `editor_min_w` vary slightly with installed system fonts, e.g. `288..382` and `462..556`, always satisfying `launcher_min_w <= 460` and `editor_min_w <= 560 <= 600`.)*

**Freedesktop `.desktop` Quick Actions (`packaging/snipclip.desktop`)**:
- Default Launch: `Exec=snipclip %f` (`StartupWMClass=snipclip`, `MimeType=image/png;image/jpeg;image/webp;image/bmp;`, `Categories=Utility;Graphics;2DGraphics;RasterGraphics;GTK;`).
- Action `RectSnip` (*New Rectangular Snip*): `Exec=snipclip --mode rectangle --capture-now`
- Action `WindowSnip` (*New Window Snip*): `Exec=snipclip --mode window --capture-now`
- Action `FullSnip` (*New Fullscreen Snip*): `Exec=snipclip --mode fullscreen --capture-now`

**`package.json` & Standalone Shell/Python Script Interfaces**:

| Command / Script | Positional Args / Flags | Environment / Inputs | Behavior, Outputs & Exit Codes |
| :--- | :--- | :--- | :--- |
| `npm run dev` | None | `DISABLE_HMR` | Runs `vite --port=3000 --host=0.0.0.0`. |
| `npm run build` | None | None | Runs `vite build`, bundling SPA into `dist/` and copying `public/`. |
| `npm run preview` | None | None | Runs `vite preview --port=3000 --host=0.0.0.0`. |
| `npm run lint` | None | `tsconfig.json` (`"include": ["src"]`) | Runs `tsc --noEmit` across `src/` (including `src/utils/snipEngine.test.ts`; does **not** include `tests/`). |
| `npm run test:ui` | None | `vite.config.ts` (`jsdom`) | Runs `vitest run` across `tests/**/*.test.{ts,tsx}` (`18` UI tests). |
| `npm test` | None | `scripts/run-tests.sh` | Runs `bash ./scripts/run-tests.sh` (6-stage verification suite). |
| `npm run build:deb` | None | `scripts/build-deb.sh` | Runs `bash ./scripts/build-deb.sh`. |
| `./scripts/build-deb.sh [version]` | Optional `$1` semver | `GITHUB_REF_NAME` (semver fallback), `DEB_ARCH` (default `dpkg --print-architecture` / `amd64`), `VERSION` | Updates `VERSION` & `snipclip_version.h`, builds C & tests, builds `xz` `.deb`, writes `SHA256SUMS` & `releaseInfo.json`. Prints final summary to `stdout`; exits `1` on invalid semver or non-zero on step failure. |
| `python3 ./scripts/generate_icons.py <stage_dir>` | Required `<stage_dir>` | None | Writes 9 RGBA PNGs (`7` hicolor sizes `16..256`, `64px` pixmap, `128px` app icon) with mode `0644`. Exits `0` on success, `1` if `len(sys.argv) != 2`. |
| `./scripts/run-tests.sh` | None | `xvfb-run`, `package.json` | Executes Stages 1–6 sequentially (`SKIP` with exit `0` on Stage 2 if `xvfb-run` missing or `test-gtk:` absent, and on Stage 5 if `test:ui` absent); aborts immediately on first non-zero failure. |

### 6.3 Frontend SPA & Native UI Surface, Shortcuts & `data-testid` Contracts

- **Web Workbench Navigation (`Header.tsx`, `App.tsx`)**: Single-page layout with anchor sections `#studio`, `#display-detection`, `#debian-package`, `#github-release`, outbound GitHub Releases links (`https://github.com/ddastoor/SnipClip/releases`), and verified `.deb` / `SHA256SUMS` download buttons.
- **`SnipStudio.tsx` Controls**:
  - **Launcher (`snip-launcher-window`)**: `New` button, `#snip-mode-select`, `#snip-delay-select`, `Open Image` (`<input type="file" accept="image/*">`), `Capture shortcut settings` (`⋯`), `Load sample window snip`.
  - **Shortcut Popover (`role="dialog"`)**: `Close shortcut settings`, `#printscreen-shortcut-toggle`, `#custom-shortcut-select` (`SHORTCUT_PRESETS` + `(Custom)`), `Record Shortcut` / `Press keys (Esc)` toggle, conditional `Reset default`.
  - **Capture Overlay (`capture-overlay-canvas`)**: Mode switcher (`Rectangle`, `Window`, `Fullscreen`, `Freeform`, `Cancel (Esc)`) plus 3 `Capture Window` buttons in `Window` mode.
  - **Editor (`snip-editor-window`, `snip-editor-canvas`)**: `Close snip`, `New`, mode/delay selectors, 10 tools (`Pen`, `Highlighter`, `Eraser`, `Rectangle`, `Ellipse`, `Line`, `Arrow`, `Redact`, `Pixelate`, `Crop`), `Toggle Ruler`, `Undo`, `Redo`, `Copy`, `Export as PNG` / `Export as JPEG`, `Save PNG`/`Save JPEG`, `Open Image`, `⋯` popover, 6 ink swatches (`#ef4444` Crimson, `#f59e0b` Amber, `#10b981` Emerald, `#2563eb` Royal Blue, `#7c3aed` Violet, `#0f172a` Slate Ink), `#stroke-width-range` (`1..14`, default `3`; Native GTK uses `1..16` default `3` with `1..32` API clamp), `#ruler-angle-range` (`0..179`, `0°` reset; Native C uses `0..180`), `Clear ({n})`, Zoom buttons (`Zoom out`, `editor-zoom-level`, `Zoom in`, `Reset zoom to 100%`), and Crop bar (`Apply Crop`, `Cancel Crop`).
- **`DisplayDetectionPanel.tsx` Controls**: 5 `SESSION_PRESETS` (`debian-gnome-wayland`, `kde-wayland`, `sway-wlroots`, `xfce-x11`, `i3-x11`), 4 text inputs (`#env-xdg-session`, `#env-wayland-display`, `#env-x11-display`, `#env-desktop`), 6 binary checkboxes (`xdg-desktop-portal` -> `gdbus`, `grim`, `wl-copy` -> `wlCopy`, `xclip`, `spectacle`, `gnome-screenshot` -> `gnomeScreenshot`; `xsel` has no checkbox), and 7-row `<dl>` telemetry panel.
- **`DebReleaseSection.tsx` Controls**: `Download {debFilename}`, `SHA256SUMS`, `GitHub Releases` link, `Copy apt install command`, `Copy verification command`, `#release-tag-input` simulator, and 3 `role="tab"` tabs (`DEBIAN/control` [`control`], `release-deb.yml` [`workflow`], `.deb File Tree` [`files`]).

**Keyboard & Pointer Interaction Matrix (Native GTK vs. Web Workbench)**:

| Input / Gesture | Native GTK 3 (`main.c`, `overlay.c`, `editor_canvas.c`) | Web Workbench (`SnipStudio.tsx`) |
| :--- | :--- | :--- |
| `PrintScreen` / `SysRq` | System-wide (`XGrabKey` / `GlobalShortcuts`) + in-window capture | Capture-phase `keydown` + `500` ms debounced `keyup` fallback (fires even inside inputs when enabled) |
| Custom Capture Shortcut (`Ctrl+Shift+S` default) | System-wide + in-window capture; reserves `Ctrl+Z`, `Ctrl+Shift+Z`, `Ctrl+Y`, `Ctrl+C`, `Ctrl+S`, `Ctrl+N`, `Ctrl+O` | Capture-phase `keydown` (blocked inside inputs); reserves `Tab`, `Enter`, `Ctrl/Meta+Z`, `Ctrl/Meta+Shift+Z`, `Ctrl/Meta+Y` |
| `Ctrl+N` / `Ctrl+O` | Starts new snip / opens file chooser | Not bound (uses `+ New` and `Open Image` buttons) |
| `Ctrl+C` / `Ctrl+S` | Copies flattened PNG / opens Save dialog (`.png` / `.jpg` / `.jpeg`) | Copies PNG if no DOM text is selected / downloads PNG or JPEG |
| `Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z` | Undo / Redo / Redo (`40` steps) | Undo / Redo / Redo (`30` steps) |
| Canvas Zoom (`25%–400%`) | `Ctrl+Plus`/`Equal`, `Ctrl+Shift+Plus`, `Ctrl+Minus`, `Ctrl+0` (`±0.25`) + `Ctrl+Scroll` (`±0.10`) | Toolbar buttons (`±0.25`) + native `{ passive: false }` `Ctrl/Cmd+Wheel` (`±0.25`) — no keyboard zoom shortcuts |
| Ruler Rotation | Plain `Scroll` over ruler (`±5°`) + drag to move | Plain `Wheel` over ruler (`±5°`) + `#ruler-angle-range` (`0°–179°`) + drag to move |
| Cancel Gesture | `Escape` or Right-Click (`button == 3`) cancels overlay; `Escape` cancels countdown or Crop | `Escape` only (no Right-Click cancel) in 5-step priority: Shortcut Recorder -> Capture Overlay -> Delay Countdown -> Shortcut Popover -> Crop |

**Web Workbench `data-testid` Hooks (All 14 Verified in `src/` & `tests/web-workbench.test.tsx`)**:

| `data-testid` | Element & File Location | Purpose / Attributes |
| :--- | :--- | :--- |
| `capture-overlay-canvas` | `<canvas>` (`src/components/SnipStudio.tsx:1564`) | Active fullscreen capture overlay surface |
| `snip-launcher-window` | `<div>` (`src/components/SnipStudio.tsx:1593`) | Compact `460×200` launcher frame |
| `snip-editor-window` | `<div>` (`src/components/SnipStudio.tsx:1716`) | Dynamic workarea-clamped annotation editor frame |
| `copy-snip-button` | `<button>` (`src/components/SnipStudio.tsx:1884`) | Editor Copy button (`"Copy"` / `"Copied"`) |
| `save-snip-button` | `<button>` (`src/components/SnipStudio.tsx:1927`) | Editor Save button (`"Save PNG"` / `"Save JPEG"`) |
| `editor-zoom-level` | `<span>` (`src/components/SnipStudio.tsx:2059`) | Displayed zoom percentage (`"100%"`, `"400%"`) |
| `snip-editor-canvas` | `<canvas>` (`src/components/SnipStudio.tsx:2126`) | Editor canvas exposing `data-width`, `data-height`, `data-annotations`, `data-zoom` |
| `detected-protocol-value` | `<dd>` (`src/components/DisplayDetectionPanel.tsx:299`) | Uppercase resolved protocol (`WAYLAND`, `X11`, `HEADLESS`) |
| `detected-source-value` | `<dd>` (`src/components/DisplayDetectionPanel.tsx:308`) | Resolved startup detection source string |
| `detected-capture-driver` | `<dd>` (`src/components/DisplayDetectionPanel.tsx:329`) | Resolved screen capture driver label |
| `detected-clipboard-driver` | `<dd>` (`src/components/DisplayDetectionPanel.tsx:338`) | Resolved clipboard driver label |
| `github-releases-link` | `<a>` (`src/components/DebReleaseSection.tsx:124`) | Outbound link to `https://github.com/ddastoor/SnipClip/releases` |
| `copy-fallback-status` | `<p role="status">` (`src/components/DebReleaseSection.tsx:245`) | Conditional honest clipboard fallback message when browser denies `writeText` |
| `synced-deb-filename` | `<dd>` (`src/components/DebReleaseSection.tsx:283`) | Conditional simulated `.deb` filename in GitHub tag sync preview |

### 6.4 Public Internal Library & Module API Signatures

#### Native C Headers (`native/include/*.h` — All 63 Public Functions)
- **`geometry.h` (`13`)**:
  - `ScRect sc_normalize_rect(double x1, double y1, double x2, double y2, int max_w, int max_h);`
  - `ScRect sc_scale_rect_to_pixbuf(ScRect logical_rect, int logical_w, int logical_h, int pixbuf_w, int pixbuf_h);`
  - `bool sc_polygon_bbox(const ScPoint *pts, size_t count, int max_w, int max_h, ScRect *out_rect);`
  - `bool sc_point_in_polygon(double px, double py, const ScPoint *pts, size_t count);`
  - `void sc_compute_arrow_wings(double x1, double y1, double x2, double y2, double stroke_width, ScPoint *out_left, ScPoint *out_right);`
  - `ScRuler sc_fit_ruler_to_canvas(int canvas_w, int canvas_h, bool visible, double angle_deg);`
  - `bool sc_point_inside_ruler(double px, double py, const ScRuler *ruler);`
  - `ScPoint sc_snap_point_to_ruler(double px, double py, const ScRuler *ruler, double snap_threshold);`
  - `double sc_distance_to_segment(double px, double py, double ax, double ay, double bx, double by);`
  - `bool sc_hit_test_annotation(double px, double py, ScToolKind kind, const ScPoint *pts, size_t count, double threshold);`
  - `void sc_compute_window_size(int image_w, int image_h, int workarea_w, int workarea_h, int *out_w, int *out_h);`
  - `const char *sc_snip_mode_to_string(ScSnipMode mode);`
  - `bool sc_snip_mode_from_string(const char *str, ScSnipMode *out_mode);`
- **`display_detect.h` (`9`)**:
  - `ScDisplaySession sc_detect_display_session_custom(ScGetenvFn getenv_fn, ScHasBinaryFn has_bin_fn, const char *discovered_wayland_sock, const char *discovered_x11_sock, const char *loginctl_type, void *user_data);`
  - `ScDisplaySession sc_detect_display_session(void);`
  - `void sc_bootstrap_display_env(const ScDisplaySession *session);`
  - `void sc_reconcile_with_gdk_backend_name(ScDisplaySession *session, const char *gdk_type_name);`
  - `int sc_format_display_session_json(const ScDisplaySession *session, char *buf, size_t buf_size);`
  - `bool sc_normalize_launcher_path(const char *raw_arg, char *out_path, size_t out_size);`
  - `bool sc_has_binary_in_path(const char *bin_name, void *user_data);`
  - `bool sc_desktop_is_wlroots(const char *desktop_environment);`
  - `size_t sc_wayland_capture_plan(const char *desktop_environment, ScHasBinaryFn has_bin_fn, void *user_data, ScWaylandCaptureStep *out_steps, size_t max_steps);`
- **`capture_backend.h` (`4`)**:
  - `GdkPixbuf *sc_capture_desktop_pixbuf(const ScDisplaySession *session, bool interactive_window, int *out_origin_x, int *out_origin_y);`
  - `GdkPixbuf *sc_capture_wayland_window_interactive(void);`
  - `size_t sc_enumerate_x11_windows(ScWindowInfo *out_windows, size_t max_windows);`
  - `bool sc_copy_pixbuf_to_clipboard(GdkPixbuf *pixbuf, const ScDisplaySession *session);`
- **`config_store.h` (`6`)**:
  - `void sc_config_init_defaults(ScConfig *cfg);`
  - `bool sc_config_is_valid_delay(int delay_seconds);`
  - `bool sc_config_resolve_path_custom(const char *xdg_config_home, const char *home, char *out, size_t out_size);`
  - `bool sc_config_default_path(char *out, size_t out_size);`
  - `bool sc_config_load(const char *path, ScConfig *cfg);`
  - `bool sc_config_save(const char *path, const ScConfig *cfg);`
- **`editor_canvas.h` (`26`)**:
  - `ScEditorCanvas *sc_editor_canvas_new(ScEditorStateCb on_state_changed, void *user_data);`
  - `void sc_editor_canvas_free(ScEditorCanvas *ed);`
  - `GtkWidget *sc_editor_canvas_widget(ScEditorCanvas *ed);`
  - `void sc_editor_set_pixbuf(ScEditorCanvas *ed, GdkPixbuf *pixbuf);`
  - `void sc_editor_reset_to_empty(ScEditorCanvas *ed);`
  - `bool sc_editor_has_image(const ScEditorCanvas *ed);`
  - `void sc_editor_get_dimensions(const ScEditorCanvas *ed, int *out_w, int *out_h);`
  - `void sc_editor_set_tool(ScEditorCanvas *ed, ScToolKind tool);`
  - `ScToolKind sc_editor_get_tool(const ScEditorCanvas *ed);`
  - `void sc_editor_set_color_rgba(ScEditorCanvas *ed, const GdkRGBA *rgba);`
  - `void sc_editor_get_color_rgba(const ScEditorCanvas *ed, GdkRGBA *out_rgba);`
  - `void sc_editor_set_stroke_width(ScEditorCanvas *ed, double width);`
  - `double sc_editor_get_stroke_width(const ScEditorCanvas *ed);`
  - `void sc_editor_set_ruler_visible(ScEditorCanvas *ed, bool visible);`
  - `bool sc_editor_get_ruler_visible(const ScEditorCanvas *ed);`
  - `void sc_editor_set_zoom(ScEditorCanvas *ed, double zoom);`
  - `double sc_editor_get_zoom(const ScEditorCanvas *ed);`
  - `bool sc_editor_can_undo(const ScEditorCanvas *ed);`
  - `bool sc_editor_can_redo(const ScEditorCanvas *ed);`
  - `void sc_editor_undo(ScEditorCanvas *ed);`
  - `void sc_editor_redo(ScEditorCanvas *ed);`
  - `void sc_editor_clear_ink(ScEditorCanvas *ed);`
  - `bool sc_editor_is_crop_active(const ScEditorCanvas *ed);`
  - `void sc_editor_apply_crop(ScEditorCanvas *ed);`
  - `void sc_editor_cancel_crop(ScEditorCanvas *ed);`
  - `GdkPixbuf *sc_editor_render_pixbuf(const ScEditorCanvas *ed);`
- **`global_hotkey.h` (`4`)**:
  - `ScGlobalHotkey *sc_global_hotkey_new(const ScDisplaySession *session, ScHotkeyActivatedFn on_activated, void *user_data);`
  - `bool sc_global_hotkey_bind(ScGlobalHotkey *hk, guint custom_keyval, GdkModifierType custom_mods);`
  - `int sc_global_hotkey_x11_conflicts(const ScGlobalHotkey *hk);`
  - `void sc_global_hotkey_free(ScGlobalHotkey *hk);`
- **`overlay.h` (`1`)**:
  - `void sc_launch_capture_overlay(GdkPixbuf *desktop_pixbuf, int origin_x, int origin_y, ScSnipMode initial_mode, const ScWindowInfo *windows, size_t window_count, ScSnipCompletedFn on_completed, ScSnipCancelledFn on_cancelled, ScSnipWindowRecaptureFn on_window_recapture, void *user_data);`

#### TypeScript Module Exports (`src/`)
- **`src/utils/snipEngine.ts` (`8` constants, `17` pure non-throwing functions)**:
  - Constants: `LAUNCHER_WINDOW_WIDTH = 460`, `LAUNCHER_WINDOW_HEIGHT = 200`, `EDITOR_MIN_WIDTH = 560`, `EDITOR_MIN_HEIGHT = 380`, `EDITOR_CHROME_WIDTH = 48`, `EDITOR_CHROME_HEIGHT = 136`, `DEFAULT_CUSTOM_SHORTCUT`, `SHORTCUT_PRESETS` (`4` presets).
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
- **`src/utils/desktopScene.ts`**: `DESKTOP_WIDTH = 1120`, `DESKTOP_HEIGHT = 620`, `SIMULATED_WINDOWS` (`3` windows: `win-terminal`, `win-monitor`, `win-notes`), `renderSimulatedDebianDesktop(version: string, protocol: DisplayProtocol, desktopName: string, captureDriver: string): HTMLCanvasElement`, `extractSubCanvas(source: HTMLCanvasElement, x: number, y: number, width: number, height: number): HTMLCanvasElement`.
- **`src/utils/debDownload.ts`**: `decodeBase64ToBytes(base64: string): Uint8Array` (may throw `DOMException` in browser `atob` on invalid base64), `isValidDebianArchiveBytes(bytes: Uint8Array): boolean`, `downloadVerifiedDebPackage(release: DebReleasePayload): Promise<void>` (throws `Error` if fallback `fetch` returns `!response.ok` or if fetched bytes fail `isValidDebianArchiveBytes`), `downloadVerifiedSha256Sums(release: DebReleasePayload): void`.
- **`src/App.tsx` & `src/components/*.tsx`**: `App` (named + default export, `App.tsx`), `Header` (`Header.tsx`), `MIN_EDITOR_ZOOM = 0.25`, `MAX_EDITOR_ZOOM = 4`, `ExportFormat`, `SnipStudio` (`SnipStudio.tsx`), `SESSION_PRESETS`, `DisplayDetectionPanel` (`DisplayDetectionPanel.tsx`), `GITHUB_REPO_URL`, `GITHUB_RELEASES_URL`, `DebReleaseSection` (`DebReleaseSection.tsx`).

---

## 7. Core Domain Logic, Algorithms & Workflows

### 7.1 Display Detection Cascade, Capture Plan & Reconciliation (`display_detect.c` & `snipEngine.ts`)
- **`sc_desktop_is_wlroots()`**: Case-insensitive substring match against `sway`, `hyprland`, `river`, and `wayfire`.
- **`sc_wayland_capture_plan()`**: On `wlroots` desktops with `grim` available, selects `GRIM -> PORTAL -> SPECTACLE -> GNOME_SCREENSHOT -> GDK_ROOT`. Otherwise, if `dbus-daemon` or `gdbus` is available, selects `PORTAL -> GRIM -> SPECTACLE -> GNOME_SCREENSHOT -> GDK_ROOT`; without D-Bus, prioritizes available CLI tools (`GRIM`, `SPECTACLE`, `GNOME_SCREENSHOT`) before `PORTAL -> GDK_ROOT`. `capture_backend.c` iterates the exact array returned by `sc_wayland_capture_plan()` so reported `capture_driver` telemetry matches execution 1:1.
- **Clipboard Driver Reporting**: On Wayland, reports `wl-copy` + `GtkClipboard` (`wl-copy + GtkClipboard` in `snipEngine.ts`). On X11, reports `"GtkClipboard + xclip"` (`'xclip + GtkClipboard'` in `snipEngine.ts`) or `"GtkClipboard (X11)"` (`'GtkClipboard'` in `snipEngine.ts`). `xsel` is explicitly excluded because it cannot reliably persist binary `image/png` clipboard targets.
- **`sc_reconcile_with_gdk_backend_name()`**: Reconciles `ScDisplaySession` after `gtk_init_check()` against `GdkWaylandDisplay` vs `GdkX11Display` so Wayland-over-XWayland or X11 fallback updates `protocol`, `capture_driver`, `clipboard_driver`, and `supports_window_enumeration` accurately.

### 7.2 Geometric Normalization, HiDPI Scaling, Ruler Snapping & Window Sizing (`geometry.c` & `snipEngine.ts`)
- **`sc_normalize_rect` / `normalizeRect`**: Sorts inverted `(x1, y1)` / `(x2, y2)` endpoints, clamps to `[0, max_w] × [0, max_h]` when bounds `> 0`, rounds edges via `llround` (`Math.round`), and clamps `width <= max_w - x` / `height <= max_h - y` so independent half-pixel rounding (e.g., `x1 = 99.5`, `width = 1`) never overflows `GdkPixbuf` pixel boundaries.
- **`sc_scale_rect_to_pixbuf`**: Converts logical overlay coordinates (`logical_w × logical_h`) into physical `GdkPixbuf` pixel coordinates (`pixbuf_w × pixbuf_h`) by expanding outward (`floor` on top-left, `ceil` on bottom-right) and clamping within `[0, pixbuf_w] × [0, pixbuf_h]`.
- **`sc_polygon_bbox` / `sc_point_in_polygon`**: Requires `>= 3` lasso vertices and `width >= 8 && height >= 8` physical px; uses even-odd ray casting (`sc_point_in_polygon`) to clip freeform regions onto a transparent `RGBA` buffer (preserving per-pixel transparency outside the lasso).
- **`sc_fit_ruler_to_canvas` & `sc_snap_point_to_ruler`**: Centers the ruler across `canvas_w × canvas_h` preserving visibility and angle, projects pointer positions onto the ruler's unit normal/tangent axes, and snaps points orthogonally onto the nearer straight edge when `|perp ± half_thickness| <= 18` px and `|along| <= length / 2 + 16` px (`snapPointToRuler` in `snipEngine.ts:340`). Dragging and wheel-rotating the ruler in `SnipStudio.tsx:120` hit-tests `|perp| <= halfThickness - 2`.
- **`sc_hit_test_annotation` / `hitTestAnnotation`**: Evaluates point-to-segment distance (`14` px threshold) for `Pen`, `Highlighter`, `Line`, `Arrow` (segments), and rectangular/elliptical perimeter or interior for `Rect`, `Ellipse`, `Redact`, `Pixelate`.
- **`sc_compute_window_size` / `computeSnipWindowDimensions`**: Empty state returns `460×200`. Loaded state adds `48×136` chrome and clamps to `[560, max_w] × [380, max_h]` where `max_w = max(320, 0.80 * workarea_w)` and `max_h = max(240, 0.80 * workarea_h)` (`1100×760` fallback in `geometry.c:308–309` when monitor workarea `<= 0`; `1280×820` simulated workarea in `SnipStudio.tsx:1301`).

### 7.3 Annotation Rendering, Alpha-Preserving Pixelate, JPEG Export, Crop & Undo/Redo
- **10 Canvas Tools (`editor_canvas.c` & `SnipStudio.tsx`)**: `Pen`, `Highlighter` (`0.42` alpha, `4.5×` stroke width in `editor_canvas.c:466`), `Eraser` (stroke hit-test delete), `Rect`, `Ellipse`, `Line`, `Arrow` (`sc_compute_arrow_wings`), `Redact` (opaque black fill), `Pixelate`, and `Crop`.
- **Alpha-Preserving `10×10` Pixelate Mosaic**: `draw_pixelate_mosaic` in `editor_canvas.c` divides regions `>= 4×4` px (`>= 6×6` px in `SnipStudio.tsx:217`) into `10×10` grid blocks, skipping any block whose sampled center pixel has `alpha == 0` on 4-channel `GdkPixbuf` buffers so transparent areas outside a `Freeform` lasso snip remain transparent. In `SnipStudio.tsx`, `Pixelate` always samples from pristine `baseCanvas` rather than the accumulated ink layer.
- **White-Matte JPEG Alpha Compositing**: Both Native GTK (`main.c:705–731`, when saving `.jpg`/`.jpeg` with `gdk_pixbuf_get_has_alpha`) and Web Workbench (`SnipStudio.tsx:569–585`) composite transparent pixels onto opaque `#ffffff` before encoding JPEG at `92` (`0.92`) quality.
- **Crop & Undo/Redo Stacks**: Applying Crop flattens active strokes onto the cropped subimage (`sc_editor_apply_crop` guards `gdk_pixbuf_new_subpixbuf` `NULL` returns), resets Crop mode (`SnipStudio.tsx:378–382` also resets `Crop -> Pen` automatically on any `baseCanvas` replacement), pushes a deep-copied snapshot to the undo stack (`SC_MAX_HISTORY = 40` in C; `30` in Web), and refits the ruler.

### 7.4 X11 Window Stacking, Global Hotkeys, Icon SDF Rasterizer & `.deb` Validation
- **X11 Window Enumeration (`capture_backend.c`)**: Reads `_NET_CLIENT_LIST_STACKING` (fallback `_NET_CLIENT_LIST`, capped at `1024` `XA_WINDOW` entries) in reverse top-to-bottom order up to `SC_MAX_WINDOWS = 128`, ignoring windows `< 24×24` px, and capturing `_NET_WM_NAME`/`WM_NAME` (`128` longs max).
- **X11 & Wayland Global Hotkeys (`global_hotkey.c`)**: X11 calls `XGrabKey` on `DefaultRootWindow` across 4 lock-mask combinations (`0`, `Mod2Mask`, `LockMask`, `Mod2Mask | LockMask`) behind `x11_grab_err_handler`, incrementing `x11_conflicts` on `BadAccess` instead of aborting GTK.
- **Web Linux WM `PrintScreen` Fallback (`SnipStudio.tsx:706–724`)**: Because Linux window managers often swallow `PrintScreen` `keydown` and deliver only `keyup`, capture-phase `keyup` triggers capture if `Date.now() - lastPrintScreenKeyDownAtRef.current > 500` ms.
- **Icon Rasterizer (`scripts/generate_icons.py`)**: Pure-Python 2×2-supersampled SDF renderer drawing `#0F172A` rounded rect, `#38BDF8` dashed frame, and `#F8FAFC` scissors into 8-bit RGBA zlib level-9 PNGs (`16..256` px).
- **Debian Archive Magic-Byte Check (`src/utils/debDownload.ts`)**: `isValidDebianArchiveBytes` requires `bytes.byteLength >= 72`, exact `!<arch>\n` header (`0..7`), and `"debian-binary"` member name (`8..21`), rejecting HTML error pages or truncated responses.

---

## 8. Authentication, Authorization & Security Controls

- **User Authentication / Session Tokens / RBAC**: **Not Applicable** — SnipClip has no user accounts, login flows, JWTs, OAuth tokens, cookies, or multi-tenant authorization roles.
- **OS & Compositor Permission Boundaries**:
  - **Wayland**: Screen pixel access and global shortcuts are mediated by the user's compositor via `xdg-desktop-portal` (`org.freedesktop.portal.Screenshot` and `org.freedesktop.portal.GlobalShortcuts`), requiring user consent when `interactive=true`.
  - **X11**: Runs under the active user's X11 session authority (`XAUTHORITY`), grabbing `PrintScreen` and custom shortcut keys on the root window without elevated privileges.
- **Input Sanitization, Injection Prevention & File Hardening**:
  - **Shell-Injection Mitigation**: `probe_loginctl_type()` (`display_detect.c:213`) strictly whitelists `XDG_SESSION_ID` characters to `[A-Za-z0-9_-]` before `popen("loginctl show-session <id> -p Type --value", "r")`; all capture and clipboard helpers (`grim`, `spectacle`, `gnome-screenshot`, `wl-copy`, `xclip`) execute via `g_spawn_sync` / `g_spawn_async_with_pipes` `argv[]` arrays (`never` `sh -c`).
  - **Format-String & JSON Control-Byte Hardening**: `app_show_message_dialog()` (`main.c:98–112`) always passes untrusted filenames/`GError` text via `"%s"`, and `sc_format_display_session_json()` (`display_detect.c`) escapes `"`, `\`, and `< 0x20` control bytes as `\u00XX`.
  - **Atomic `0700`/`0600` Config Writes**: `sc_config_save()` (`config_store.c`) creates `$XDG_CONFIG_HOME/snipclip` with `0700` permissions, validates printable ASCII shortcuts (`0x20..0x7e`), and writes `0600` `<path>.tmp.<pid>` (`fflush` + `fsync` + `rename`).
  - **Fortified C Build & `SIGPIPE` Safety**: `native/Makefile` compiles with `-std=c11 -O2 -Wall -Wextra -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2`; `pipe_png_to_daemon()` (`capture_backend.c:506`) sets `signal(SIGPIPE, SIG_IGN)` so premature `wl-copy`/`xclip` exit never crashes SnipClip.
  - **Release Tag & Archive Verification**: `resolveVersionReleaseMetadata()` and `scripts/build-deb.sh` enforce Debian semver regex (`^[0-9]+\.[0-9]+\.[0-9]+([.-][0-9A-Za-z]+)*$`); `isValidDebianArchiveBytes()` verifies `ar` headers; `.gitignore` excludes `.env` and `.env.*` (`!.env.example`).

---

## 9. External Integrations & Third-Party Services

1. **XDG Desktop Portal via Session GDBus (`native/src/capture_backend.c`, `native/src/global_hotkey.c`)**: Invokes `org.freedesktop.portal.Screenshot.Screenshot`, `org.freedesktop.portal.GlobalShortcuts.{CreateSession,BindShortcuts,Activated}`, and `org.freedesktop.portal.Session.Close` over `G_BUS_TYPE_SESSION`.
2. **X11 Server via `libX11` & GDK (`native/src/capture_backend.c`, `native/src/global_hotkey.c`)**: Queries `_NET_CLIENT_LIST_STACKING`, `_NET_CLIENT_LIST`, `_NET_WM_NAME`, `WM_NAME`, and registers root `XGrabKey` bindings behind scoped `XSetErrorHandler` guards.
3. **Optional Linux Desktop CLI Helpers (`native/src/capture_backend.c`, `native/src/display_detect.c`)**: `grim`, `spectacle`, `gnome-screenshot` (screenshot fallback), `wl-copy`, `xclip` (clipboard persistence), `gdbus` (portal presence probe), and `loginctl` (session type lookup).
4. **Google Fonts CDN (`index.html`)**: Loads `Plus Jakarta Sans` (`400;500;600;700`) and `JetBrains Mono` (`400;500;600`) with local `ui-sans-serif` / `ui-monospace` fallbacks (`src/index.css`).
5. **GitHub Actions & GitHub Releases (`.github/workflows/ci.yml`, `.github/workflows/release-deb.yml`, `src/components/DebReleaseSection.tsx`)**: Automated CI verification on `ubuntu-latest`, ABI-portable `debian:bookworm` `.deb` release publishing via `softprops/action-gh-release@v2`, and static outbound links to `https://github.com/ddastoor/SnipClip`.
6. **Zero Telemetry / AI / Cloud APIs**: SnipClip makes zero runtime HTTP API calls, sends zero crash/usage telemetry, and has no AI/LLM runtime dependency (historical `GEMINI_API_KEY` was removed from the codebase).

---

## 10. Configuration, Environment Variables & Feature Flags

There are **no feature flags** in SnipClip. Every environment variable, build variable, and persistent configuration key observed in the repository is cataloged below:

| Name | Source / File | Type | Required? | Default Value | Exact Effect |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `XDG_SESSION_TYPE` | `display_detect.c:342,444`, `test_native.c:33`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | Set by display manager (empty if unset) | Trimmed/lowercased; drives Tier 1 (`wayland`) and Tier 2 (`x11`) display protocol detection. |
| `WAYLAND_DISPLAY` | `display_detect.c:349,448,474,476`, `test_native.c:34`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | Auto-backfilled from `$XDG_RUNTIME_DIR/wayland-*` on Wayland | Identifies Wayland compositor socket; Tier 3 detection when `XDG_SESSION_TYPE` is unset. |
| `DISPLAY` | `display_detect.c:350,488,490`, `test_native.c:35,243..255`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | Auto-backfilled from `/tmp/.X11-unix/X*` on X11 | Identifies X11/XWayland display (`:0`, `:99`); Tier 4 detection when `WAYLAND_DISPLAY` is empty. |
| `XDG_CURRENT_DESKTOP` | `display_detect.c:352`, `test_native.c:36`, `test_native_elf_and_deb.py`, `snipEngine.ts` | OS Env (`string`) | Optional | `"Generic Linux Desktop"` (via `DESKTOP_SESSION` in C; direct fallback in TS) | Identifies desktop environment and enables `wlroots` (`sway`, `hyprland`, `river`, `wayfire`) capture planning. |
| `DESKTOP_SESSION` | `display_detect.c:353` | OS Env (`string`) | Optional | Empty -> `"Generic Linux Desktop"` | Secondary desktop environment fallback in native C when `XDG_CURRENT_DESKTOP` is unset/empty (not present in TS `LinuxEnvInput`). |
| `XDG_RUNTIME_DIR` | `display_detect.c:431,478,484`, `test_native_elf_and_deb.py` | OS Env (`path`) | Optional | Backfilled to `/run/user/<uid>` on Wayland if directory exists | Directory scanned via `stat()`/`S_ISSOCK()` for live `wayland-[0-9]*` sockets. |
| `XDG_SESSION_ID` | `display_detect.c:213` | OS Env (`string`) | Optional | Falls back to `loginctl show-user <uid>` | Whitelisted to `[A-Za-z0-9_-]` and passed to `loginctl show-session <id> -p Type --value`. |
| `XDG_CONFIG_HOME` | `config_store.c:47`, `test_native.c`, `test_native_elf_and_deb.py` | OS Env (`abs path`) | Optional | `$HOME/.config` (if unset or not starting with `'/'`) | Base directory for `$XDG_CONFIG_HOME/snipclip/config.ini`. |
| `HOME` | `config_store.c:47`, `test_native_elf_and_deb.py`, GLib | OS Env (`abs path`) | Optional | Standard Linux `$HOME` | Fallback base for `~/.config/snipclip/config.ini` and user directories. |
| `XDG_PICTURES_DIR` | `main.c:657` (via `g_get_user_special_dir(G_USER_DIRECTORY_PICTURES)`) | XDG User Dir | Optional | Unset if `user-dirs.dirs` missing (dialog uses default folder) | Sets initial directory of GTK's Save Snip file chooser. |
| `TMPDIR` | `test_native.c:357`, `capture_backend.c:237` (via `g_file_open_tmp`) | OS Env (`abs path`) | Optional | `"/tmp"` (if unset or not starting with `'/'` in `test_native.c`) | Base directory for `snipclip_cfg_test_XXXXXX` and Wayland CLI temporary PNG files. |
| `DBUS_SESSION_BUS_ADDRESS` | `capture_backend.c:78`, `global_hotkey.c:535` (via GIO `g_bus_get*`) | OS Env (`URI`) | Optional | Standard user session bus | Locates session D-Bus for `org.freedesktop.portal.{Screenshot,GlobalShortcuts}`. |
| `GDK_BACKEND` | `display_detect.c:469,471`, `test_native_elf_and_deb.py` | GTK Env (`string`) | Optional | Auto-set (`"wayland,x11"`, `"x11"`) only when unset/empty | Controls GTK 3 backend initialization before `gtk_init_check()`. |
| `PATH` | `display_detect.c:46`, `capture_backend.c`, `test_native_elf_and_deb.py` | OS Env (`colon list`) | Optional | `"/usr/local/bin:/usr/bin:/bin"` | Executable lookup for `grim`, `spectacle`, `gnome-screenshot`, `wl-copy`, `xclip`, `gdbus`, `loginctl`. |
| `CC` | `native/Makefile` | Make Var (`string`) | Optional | `gcc` | Overrides C11 compiler binary. |
| `PKG_CONFIG` | `native/Makefile` | Make Var (`string`) | Optional | `pkg-config` | Overrides `pkg-config` binary for GTK/GIO/X11 flags. |
| `DEB_ARCH` | `scripts/build-deb.sh:23` | Build Env (`string`) | Optional | `$(dpkg --print-architecture)` or `amd64` | Overrides Debian package architecture in filename, header, and `DEBIAN/control`. |
| `GITHUB_REF_NAME` | `scripts/build-deb.sh:7–8`, `.github/workflows/release-deb.yml:62` | CI Env (`string`) | Optional | Unset locally (`build-deb.sh` falls back to `VERSION`) | Provides version/tag string when matching Debian semver regex (`^v?[0-9]+\.[0-9]+\.[0-9]+([.-][0-9A-Za-z]+)*$`). |
| `GITHUB_REF` | `.github/workflows/release-deb.yml:61` | CI Env (`string`) | Optional | Set by GitHub Actions | Checked against `refs/tags/v*` in `release-deb.yml` `meta` step. |
| `GITHUB_OUTPUT` | `.github/workflows/release-deb.yml:66–68` | CI Env (`path`) | Optional | Set by GitHub Actions | Receives `version`, `tag`, and `deb_file` step outputs. |
| `DEBIAN_FRONTEND` | `.github/workflows/release-deb.yml:40` | CI Env (`string`) | Optional | `noninteractive` (in `release-deb.yml`) | Suppresses interactive `apt-get` prompts inside `debian:bookworm`. |
| `XDG_CACHE_HOME` | `linux/tests/test_native_elf_and_deb.py:443` | Test Env (`path`) | Optional | `<temp_home>/.cache` during X11 hotkey test | Isolates GTK/fontconfig caches during `Xvfb` `XGrabKey` collision test. |
| `NO_AT_BRIDGE` | `linux/tests/test_native_elf_and_deb.py:444` | Test Env (`"1"`) | Optional | `"1"` during X11 hotkey test | Suppresses AT-SPI accessibility D-Bus warnings under headless `Xvfb`. |
| `DISABLE_HMR` | `vite.config.ts:18`, `.env.example:30` | Web Env (`string`) | Optional | `"false"` (HMR enabled) | Disables Vite HMR WebSocket when strictly equal to `'true'`. |
| `snip_mode` | `$XDG_CONFIG_HOME/snipclip/config.ini` (`[snipclip]`) | INI Key (`enum`) | Optional | `rectangle` | Persists default snip mode across launches. |
| `delay_seconds` | `$XDG_CONFIG_HOME/snipclip/config.ini` (`[snipclip]`) | INI Key (`int`) | Optional | `0` | Persists capture countdown delay (`0`, `3`, `5`, `10`). |
| `custom_shortcut` | `$XDG_CONFIG_HOME/snipclip/config.ini` (`[snipclip]`) | INI Key (`string`) | Optional | `Ctrl+Shift+S` | Persists custom capture shortcut (printable ASCII, `< 64` bytes). |
| `snipclip.printScreenEnabled` | Browser `localStorage` (`SnipStudio.tsx:279,469`) | Web Storage (`"true" \| "false"`) | Optional | `"true"` | Persists whether `PrintScreen` triggers capture in Web Workbench. |
| `snipclip.customShortcut` | Browser `localStorage` (`SnipStudio.tsx:286,477`) | Web Storage (`string`) | Optional | `"Ctrl+Shift+S"` | Persists recorded/selected custom shortcut in Web Workbench. |

---

## 11. Error Handling, Resilience & Observability

### 11.1 Native Exit Codes, `stderr` Logging & Modal Dialogs (`native/src/main.c`)
- **Process Exit Codes**: `/usr/bin/snipclip` returns **`1`** on only one path — when `gtk_init_check(&argc, &argv)` fails (`main.c:1599–1605`). All other CLI flags, invalid mode/delay options, missing files, and normal GUI sessions exit **`0`**.
- **Exact `fprintf(stderr, <fmt>, <args>)` Call Sites (`3` across all of `native/src/`, all in `main.c`)**:
  1. `main.c:1438`: `"SnipClip Warning: unable to open image '%s': %s\n"` when a CLI image path fails to load (falls back cleanly to the `460×200` launcher).
  2. `main.c:1600`: `"SnipClip Error: Unable to connect to an active Wayland or X11 display server.\n"` before returning `1`.
  3. `main.c:1635`: `"SnipClip Warning: shortcut '%s' is reserved for editor actions; using Ctrl+Shift+S.\n"` before falling back to `Ctrl+Shift+S`.
- **GLib Critical Log Filter (`main.c:1504–1509, 1610–1612`)**: When `gdk_display_get_n_monitors(disp) == 0`, `quiet_monitorless_gdk_log` intercepts `"Gdk"` `G_LOG_LEVEL_CRITICAL` messages containing `"gdk_monitor_get_scale_factor"` and passes all other messages to `g_log_default_handler`.
- **Modal `GtkMessageDialog` Surface (`6` call sites in `main.c`)**:
  - `app_show_message_dialog` (`main.c:98–112`, `"%s"` format guard): (1) Wayland interactive window capture failure (`GTK_MESSAGE_WARNING`, `main.c:399`); (2) Full-desktop capture failure (`GTK_MESSAGE_WARNING`, `main.c:440`); (3) File save `GError` (`GTK_MESSAGE_ERROR`, `main.c:743`); (4) File open `GError` (`GTK_MESSAGE_ERROR`, `main.c:795`).
  - Overwrite confirmation (`main.c:684`, `GTK_MESSAGE_QUESTION`, `GTK_BUTTONS_YES_NO`) when `.png` auto-append targets an existing file.
  - About & Display Diagnostics (`main.c:959`, `gtk_message_dialog_new_with_markup`, `GTK_MESSAGE_INFO`).

### 11.2 Resilience, Fallback Chains & Diagnostic Probes
- **X11 Error Traps**: `capture_backend.c` installs `ignore_x11_errors` around `_NET_CLIENT_LIST_STACKING` queries; `global_hotkey.c` installs `x11_grab_err_handler` around `XGrabKey` to count `BadAccess` hotkey collisions (`sc_global_hotkey_x11_conflicts`) without aborting GTK.
- **Wayland Capture & Portal Fallbacks**: `sc_capture_desktop_pixbuf` walks `sc_wayland_capture_plan()` until a step returns a non-`NULL` `GdkPixbuf`; initial Wayland `SC_MODE_WINDOW` falls back to `sc_capture_desktop_pixbuf` + overlay if `sc_capture_wayland_window_interactive()` returns `NULL`; `global_hotkey.c` frees D-Bus errors silently when `GlobalShortcuts` is unsupported.
- **INI Config Tolerance**: `sc_config_load()` silently skips malformed lines, unknown keys, invalid delays, non-ASCII shortcuts, and lines `>= 511` chars without `\n`, preserving defaults cleanly.
- **Web Workbench Honest Fallbacks**: `SnipStudio.tsx` shows `"Copy"` + error status rather than a false `"Copied"` badge when `navigator.clipboard.write` is unavailable or rejects; `DebReleaseSection.tsx` surfaces `copy-fallback-status` when `navigator.clipboard.writeText` rejects; `debDownload.ts` falls back from embedded `debBase64` to same-origin `fetch(release.downloadPath)` with magic-byte validation.
- **Diagnostics & Telemetry**: `--detect-display` and `--print-ui-metrics` expose machine-readable JSON diagnostics on `stdout`. Zero external metrics, tracing, or crash-reporting endpoints exist.

---

## 12. Build, Tooling, Testing & CI/CD Pipeline

### 12.1 `native/Makefile` & Debian Packaging Rules
- **Variables (`native/Makefile`)**: `CC ?= gcc`, `PKG_CONFIG ?= pkg-config`, `CFLAGS_BASE := -std=c11 -O2 -Wall -Wextra -Iinclude -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2`, `GTK_CFLAGS := $(shell $(PKG_CONFIG) --cflags gtk+-3.0 gio-2.0 x11)`, `GTK_LIBS := $(shell $(PKG_CONFIG) --libs gtk+-3.0 gio-2.0 x11) -lm`.
- **Targets**:
  - `all`: builds `build/snipclip` (links `8` `native/src/*.c` with `$(GTK_LIBS)` and runs `strip build/snipclip`) and `build/test_snipclip_native` (links `test_native.c`, `display_detect.c`, `geometry.c`, `config_store.c` with `-lm` only).
  - `test`: builds and runs `./build/test_snipclip_native`.
  - `test-gtk`: compiles `build/test_editor_gtk` (`test_editor_gtk.c`, `editor_canvas.c`, `geometry.c` with `$(GTK_LIBS)`, unstripped) and runs `./build/test_editor_gtk`.
  - `clean`: `rm -rf build`.
- **Debian Packaging (`scripts/build-deb.sh`)**:
  - Stages `/usr/bin/snipclip`, `.desktop`, `.menu`, `.svg`, `9` generated PNG icons, `snipclip.metainfo.xml` (`io.github.ddastoor`, `CC0-1.0` metadata / `MIT` project, categories `Utility`, `Graphics`, `2DGraphics`, `GTK`), `copyright` (Debian copyright-format 1.0, `MIT` 2-paragraph text), `changelog.Debian.gz` (`gzip -9 -n`), `DEBIAN/control`, `DEBIAN/postinst` (`0755`), `DEBIAN/postrm` (`0755`), and `DEBIAN/md5sums` (`16` entries).
  - Both `postinst` and `postrm` wrap `update-desktop-database`, `gtk-update-icon-cache`, `xdg-desktop-menu`, and `/usr/bin/update-menus` with `</dev/null >/dev/null 2>&1 || true` so PackageKit installers never hang waiting on stdin.
  - Builds with `dpkg-deb -Zxz --uniform-compression --root-owner-group --build`, writes `public/releases/SHA256SUMS`, and writes `src/data/releaseInfo.json`.

### 12.2 Complete 6-Stage Test Suite Architecture (`scripts/run-tests.sh`)

| Stage | Command | Suite & Scope | Verified Baseline & Conditional Behavior |
| :--- | :--- | :--- | :--- |
| **Stage 1** | `make -C native test` | `native/tests/test_native.c` (`7` functions: `test_display_detection_cascade`, `test_window_sizing_math`, `test_launcher_path_normalization`, `test_geometry_and_ruler_math`, `test_hidpi_scale_rect`, `test_wayland_driver_priority_and_json`, `test_config_persistence`) | **`139` static `assert()` statements** (`1` in `make_temp_dir` + `138` in tests; `4` permission checks gated on `geteuid() != 0`; `L126` executes inside JSON byte loop). Exit `0`. |
| **Stage 2** | `xvfb-run -a -s "-screen 0 1920x1080x24" make -C native test-gtk` | `native/tests/test_editor_gtk.c` (`7` functions: `test_empty_and_state`, `test_pen_highlighter_shapes`, `test_eraser`, `test_pixelate_opaque_and_alpha`, `test_crop`, `test_undo_history_eviction`, `test_ruler_snap`) | **`309` runtime `CHECK()` verifications** (`91` static `CHECK` sites). `run-tests.sh` skips Stage 2 if `xvfb-run` or `test-gtk:` is missing; `test_editor_gtk` exits `0` with `SKIP` if no X11/Wayland display exists. |
| **Stage 3** | `python3 -m unittest discover -s linux/tests -p "test_*.py" -v` | `linux/tests/test_native_elf_and_deb.py` (`NativeElfAndDebPackageTests`, `10` methods) | **`10` test methods**: ELF64/no-Python, `ldd`/GLIBC (`<= 2.36` asserted when `"2.36"` in `ldd --version`), CLI `--version`/`--help`, 4-env `--detect-display` JSON, `Xvfb` `460×200` `--print-ui-metrics`, `xz` `ar` structure, `t64` `control`, `md5sums`/`postinst`/AppStream/`releaseInfo.json`, canonical `ddastoor/SnipClip` metadata, and `Xvfb` `XGrabKey` collision safety. Auto-runs `build-deb.sh` if artifacts missing; the 2 `Xvfb` tests call `self.skipTest` if `xvfb-run` is absent. |
| **Stage 4** | `npx --yes tsx --test src/utils/snipEngine.test.ts` | `src/utils/snipEngine.test.ts` (`node:test`) | **`18 / 18` tests**: Display detection, capture/clipboard priority, `normalizeRect`, lasso, ruler, eraser, tag sync, shortcuts, `460×200` window sizing, and 5-way byte/SHA-256 parity across `VERSION`, `snipclip_version.h`, `native/build/snipclip`, `.deb`, and `releaseInfo.json`. |
| **Stage 5** | `npm run test:ui` (`vitest run`) | `tests/setup.ts` + `tests/web-workbench.test.tsx` (`5` `describe` blocks) | **`18 / 18` tests** in `jsdom` with Canvas 2D / pointer-capture polyfills and strict zero-`console.error` assertion (`setup.ts` fails any test calling `console.error`). `run-tests.sh` skips Stage 5 only if `package.json` lacks `test:ui`. |
| **Stage 6** | `npm run lint` (+ `npm run build` in CI) | `tsc --noEmit` (`tsconfig.json` `include: ["src"]`) + `vite build` | `0` TypeScript errors across `src/`; `vite build` outputs bundled SPA + `dist/releases/*`. |

### 12.3 GitHub Actions CI/CD Workflows (`.github/workflows/`)

1. **`.github/workflows/ci.yml` (`Continuous Integration Test Suite`)**:
   - **Triggers**: `push` on `branches: [main, master]` and all `pull_request` events.
   - **Job `test-and-package`** (`runs-on: ubuntu-latest`, default `GITHUB_TOKEN` permissions, zero explicit `secrets.*`):
     1. `actions/checkout@v4`.
     2. `apt-get install -y --no-install-recommends build-essential pkg-config libgtk-3-dev libx11-dev dpkg-dev binutils xvfb xauth`.
     3. `actions/setup-node@v4` (`node-version: "22"`).
     4. Install npm dependencies (`npm ci` if `package-lock.json` exists, else `npm install --no-package-lock --no-audit --no-fund`).
     5. `bash ./scripts/build-deb.sh`.
     6. `bash ./scripts/run-tests.sh` (all 6 stages execute actively because `xvfb`, `xauth`, and Node 22 are installed).
     7. `npm run build` (verifies production Vite bundle after tests pass).

2. **`.github/workflows/release-deb.yml` (`Build and Release Debian (.deb) Package`)**:
   - **Triggers**: `push` on `branches: [main, master]` filtered to `paths: ["VERSION", "native/**", "packaging/**", "scripts/build-deb.sh", "scripts/generate_icons.py", ".github/workflows/release-deb.yml"]`, `push` on `tags: ["v*.*.*"]`, and `workflow_dispatch` (`release_version` string input, `required: true`, `default: "2.1.0"`).
   - **Permissions**: `contents: write` (uses implicit `GITHUB_TOKEN`, zero explicit `secrets.*`).
   - **Job `build-deb-release`** (`runs-on: ubuntu-latest`, `container: { image: debian:bookworm }`):
     1. `DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends build-essential pkg-config libgtk-3-dev libx11-dev python3 dpkg-dev binutils ca-certificates git`.
     2. `actions/checkout@v4`.
     3. `id: meta` step resolves version (`inputs.release_version` -> tag `GITHUB_REF_NAME` -> `VERSION`), strips leading `v`, queries `dpkg --print-architecture`, and exports `version`, `tag`, `deb_file` to `$GITHUB_OUTPUT`.
     4. `chmod +x scripts/build-deb.sh && ./scripts/build-deb.sh "${{ steps.meta.outputs.version }}"`.
     5. Verification gate: `make -C native test`, `python3 -m unittest discover -s linux/tests -p "test_*.py" -v` (enforces `<= GLIBC_2.36` on Bookworm; skips the 2 `xvfb-run` tests because `xvfb` is not installed in the release container), `dpkg-deb --info`, and `dpkg-deb --contents`.
     6. `actions/upload-artifact@v4` uploads `public/releases/${{ steps.meta.outputs.deb_file }}` and `public/releases/SHA256SUMS`.
     7. `softprops/action-gh-release@v2` publishes `.deb` + `SHA256SUMS` to GitHub Releases (`target_commitish: ${{ github.sha }}`, `generate_release_notes: true`) without committing rebuilt Bookworm artifacts back to `main`.

### 12.4 Clean Local Bootstrap & Run Commands

```bash
git clone https://github.com/ddastoor/SnipClip.git && cd SnipClip
sudo apt-get update && sudo apt-get install -y \
  build-essential pkg-config libgtk-3-dev libx11-dev \
  dpkg-dev binutils python3 xvfb xauth
sudo apt-get install -y xdg-desktop-portal wl-clipboard xclip grim
npm install --no-package-lock
npm run build:deb
npm test
npm run build
```
- Native GUI launch: `./native/build/snipclip`, `./native/build/snipclip --background`, or `./native/build/snipclip --detect-display`.
- Web Workbench dev server: `npm run dev` (serves `http://localhost:3000`; pass `--host=127.0.0.1` on untrusted shared networks).

---

## 13. Known Constraints, Quirk Behaviors & Technical Debt

- **Active In-Code Comment Markers**: **None observed in source tree** (zero `FIXME`, `HACK`, `XXX`, `BUG`, `WARN`, `DEPRECATED`, or pending task markers across all 56 tracked files).
- **Hardcoded Limits & Geometry Thresholds**:
  - X11 window enumeration: `SC_MAX_WINDOWS = 128`, X11 property read capped at `1024` `XA_WINDOW` entries (`capture_backend.c:435`), windows smaller than `24×24` px ignored (`capture_backend.c:474`), `_NET_WM_NAME` capped at `128` longs (`capture_backend.c:387`), overlay badge title truncated at `44` chars (`overlay.c:399`).
  - Selection minimums: `6×6` logical px rectangle (`overlay.c:337`), `8×8` physical px X11 window (`overlay.c:228`) and freeform bbox (`geometry.c:114` / `snipEngine.ts:290`); Web Workbench requires `12×12` px for rectangle capture (`SnipStudio.tsx:1051`) and crop (`SnipStudio.tsx:1240`).
  - History & Config buffers: `SC_MAX_HISTORY = 40` deep-copied snapshots in C (`editor_canvas.h:10`) vs `30` in Web (`SnipStudio.tsx:418`); `SC_CONFIG_LINE_MAX = 512`, `SC_CONFIG_SHORTCUT_MAX = 64`, `config_path[4096]`, `initial_image[1024]`, `PATH` scratch `4096`.
- **Platform, Implementation & Documentation Quirks**:
  1. **Local `GLIBC_2.38` vs. Release `GLIBC_2.36` `.deb`**: The tracked `public/releases/snipclip_2.1.0_amd64.deb` was built on `GLIBC 2.39` and references `GLIBC_2.38`; Debian 12 / Ubuntu 22.04 compatibility (`<= GLIBC_2.36`) is guaranteed only when built inside `debian:bookworm` via `.github/workflows/release-deb.yml`.
  2. **Non-Reproducible Build Timestamps**: Every run of `scripts/build-deb.sh` embeds current `RELEASE_DATE_YMD`, `BUILD_DATE_RFC`, and `BUILT_AT_ISO` into `metainfo.xml`, `changelog.Debian.gz`, `.deb`, `SHA256SUMS`, and `releaseInfo.json`, dirtying tracked release artifacts on rebuild.
  3. **Bound-Without-`listen()` Wayland Socket Test Constraint**: `test_native_elf_and_deb.py:240–242` creates `AF_UNIX` `wayland-0` via `bind()` without `listen()`, requiring `display_detect.c` to check sockets solely via `stat()` + `S_ISSOCK()` without `connect()`.
  4. **`G_DBUS_SIGNAL_FLAGS_NO_MATCH_RULE` vs `G_DBUS_SIGNAL_FLAGS_NONE`**: `capture_backend.c:124,169` subscribes without D-Bus `AddMatch` (relying on unicast `Response` signals from `xdg-desktop-portal`), whereas `global_hotkey.c` uses `G_DBUS_SIGNAL_FLAGS_NONE`.
  5. **Process-Wide `SIGPIPE` & Clipboard Return Value**: `pipe_png_to_daemon()` (`capture_backend.c:506`) sets `signal(SIGPIPE, SIG_IGN)` globally on first clipboard copy, and `sc_copy_pixbuf_to_clipboard()` always returns `true` once PNG encoding succeeds even if `wl-copy`/`xclip` spawn or write fails.
  6. **Headless `"offscreen-cairo-surface"` Label & Live-`PATH` Reconciliation**: `"offscreen-cairo-surface"` (`display_detect.c:324`) is purely a telemetry label (`capture_backend.c` calls `capture_gdk_root_window()`); `sc_reconcile_with_gdk_backend_name()` reads live `PATH` via `os_has_binary_cb`.
  7. **Web vs. Native Parity Nuances**: Web capture overlay allows selecting `SIMULATED_WINDOWS` even when `protocol === 'wayland'`; `SnipStudio.tsx:1301` passes a `1280×820` simulated workarea; Web `validateRecordedShortcut()` permits recording `Ctrl+C`/`Ctrl+S` (preempting Copy/Save); Web `npm run lint` (`tsc --noEmit`) excludes `tests/`; standalone execution of `snipEngine.test.ts` Test 18 requires `native/build/snipclip` to be compiled first.
  8. **Minor Non-Code Documentation Drift**: `.env.example` lines 15–18 contain a stale note claiming `.gitignore` does not ignore `.env.*` (it already does at `.gitignore:17–19`) and line 26 cites `vite.config.ts:17` instead of `18`; `README.md` line 28 omits the 6-path filter on `release-deb.yml` and line 34 omits Stages 2 and 5 from its `run-tests.sh` comment; `todo.md` lines `18, 20, 26, 120, 163–164` retain historical references to deleted agent config files and line `229` attributes full 5-way byte/base64 verification to `test_native_elf_and_deb.py:393–399` (which checks `version`, `debFilename`, and `sha256` against `.deb` while `snipEngine.test.ts` performs the full 5-way check).
