import hashlib
import json
import os
import re
import shutil
import stat
import subprocess
from pathlib import Path

MODEL_HIGH = "pro"
MODEL_CODER = "flash"
MODEL_LOW = "flash_lite"

RESULT_SCHEMA = {
    "type": "object",
    "properties": {
        "status": {"type": "string"},
        "summary": {"type": "string"},
    },
    "required": ["status", "summary"],
}

REPO_ROOT = Path(WORKSPACES[0]) if WORKSPACES else Path("/home/dastoor/Projects/SnipClip")
WORKFLOW_DIR = REPO_ROOT / ".workflow"
FAILURES_DIR = WORKFLOW_DIR / "failures"
PLAN_FILE = WORKFLOW_DIR / "change-code-plan.md"
SPEC_FILE = WORKFLOW_DIR / "target-spec.md"
LOCKED_TESTS_FILE = WORKFLOW_DIR / "locked-tests.json"
BLOCKED_REPORT_FILE = WORKFLOW_DIR / "blocked-report.md"

SCRATCH_STATE = Path(
    "/home/dastoor/.gemini/antigravity/brain/f33f287b-5682-4aa9-a9a6-ee6c4306ed5e/scratch/wf_state"
)
LOCKED_SNAPSHOT_DIR = SCRATCH_STATE / "locked_tests_snapshot"
INITIAL_CKPT_DIR = SCRATCH_STATE / "checkpoints" / "initial"
BEST_CKPT_DIR = SCRATCH_STATE / "checkpoints" / "best"

BASELINE_LOCKED_TESTS = [
    "native/tests/test_native.c",
    "native/tests/test_editor_gtk.c",
    "linux/tests/test_native_elf_and_deb.py",
    "src/utils/snipEngine.test.ts",
    "tests/setup.ts",
    "tests/web-workbench.test.tsx",
]

TARGET_FEATURE_SPEC = """# Target Feature Specification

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
"""


def _git_workspace_files() -> list[str]:
    proc = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard"],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
        check=True,
    )
    files = []
    for raw in proc.stdout.splitlines():
        rel = raw.strip()
        if not rel or rel == ".workflow" or rel.startswith(".workflow/"):
            continue
        files.append(rel)
    return sorted(set(files))


def capture_checkpoint(ckpt_dir: Path) -> None:
    if ckpt_dir.exists():
        shutil.rmtree(ckpt_dir)
    files_dir = ckpt_dir / "files"
    files_dir.mkdir(parents=True, exist_ok=True)
    present: dict[str, int] = {}
    deleted: list[str] = []
    for rel in _git_workspace_files():
        src = REPO_ROOT / rel
        if src.is_file() or src.is_symlink():
            dst = files_dir / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
            present[rel] = stat.S_IMODE(src.stat().st_mode)
        else:
            deleted.append(rel)
    (ckpt_dir / "manifest.json").write_text(
        json.dumps({"present": present, "deleted": deleted}, indent=2),
        encoding="utf-8",
    )


def restore_checkpoint(ckpt_dir: Path) -> None:
    manifest = json.loads((ckpt_dir / "manifest.json").read_text(encoding="utf-8"))
    present: dict[str, int] = manifest["present"]
    deleted: list[str] = manifest["deleted"]
    files_dir = ckpt_dir / "files"

    for rel in _git_workspace_files():
        if rel not in present:
            target = REPO_ROOT / rel
            if target.is_file() or target.is_symlink():
                target.unlink()

    for rel, mode in present.items():
        src = files_dir / rel
        dst = REPO_ROOT / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        os.chmod(dst, mode)

    for rel in deleted:
        target = REPO_ROOT / rel
        if target.is_file() or target.is_symlink():
            target.unlink()


def _sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def snapshot_locked_tests() -> list[str]:
    paths: list[str] = []
    if LOCKED_TESTS_FILE.exists():
        try:
            data = json.loads(LOCKED_TESTS_FILE.read_text(encoding="utf-8"))
            raw_list = data.get("locked_tests", []) if isinstance(data, dict) else []
            for p in raw_list:
                if isinstance(p, str) and p.strip():
                    paths.append(p.strip())
        except Exception as exc:
            log(f"Warning reading locked-tests.json: {exc}")

    merged = sorted(set(BASELINE_LOCKED_TESTS + paths))
    LOCKED_TESTS_FILE.write_text(
        json.dumps({"locked_tests": merged}, indent=2) + "\n",
        encoding="utf-8",
    )

    if LOCKED_SNAPSHOT_DIR.exists():
        shutil.rmtree(LOCKED_SNAPSHOT_DIR)
    (LOCKED_SNAPSHOT_DIR / "files").mkdir(parents=True, exist_ok=True)
    hashes: dict[str, str | None] = {}
    modes: dict[str, int] = {}

    for rel in merged:
        src = REPO_ROOT / rel
        if src.is_file():
            raw = src.read_bytes()
            hashes[rel] = _sha256_bytes(raw)
            modes[rel] = stat.S_IMODE(src.stat().st_mode)
            dst = LOCKED_SNAPSHOT_DIR / "files" / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(raw)
        else:
            hashes[rel] = None

    (LOCKED_SNAPSHOT_DIR / "meta.json").write_text(
        json.dumps({"hashes": hashes, "modes": modes}, indent=2),
        encoding="utf-8",
    )
    return merged


def enforce_locked_tests() -> list[str]:
    meta_file = LOCKED_SNAPSHOT_DIR / "meta.json"
    if not meta_file.exists():
        return []
    meta = json.loads(meta_file.read_text(encoding="utf-8"))
    hashes: dict[str, str | None] = meta["hashes"]
    modes: dict[str, int] = meta.get("modes", {})
    reverted: list[str] = []

    for rel, expected_hash in hashes.items():
        target = REPO_ROOT / rel
        snap = LOCKED_SNAPSHOT_DIR / "files" / rel
        if expected_hash is None:
            if target.exists():
                target.unlink()
                reverted.append(rel)
            continue
        cur_hash = _sha256_bytes(target.read_bytes()) if target.is_file() else None
        if cur_hash != expected_hash and snap.is_file():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(snap, target)
            if rel in modes:
                os.chmod(target, modes[rel])
            reverted.append(rel)
    return reverted


def count_unchecked_checklist_items() -> list[str]:
    if not PLAN_FILE.exists():
        return ["Missing .workflow/change-code-plan.md"]
    text = PLAN_FILE.read_text(encoding="utf-8")
    m = re.search(r"^##\s+Acceptance Checklist\b", text, flags=re.MULTILINE)
    section = text[m.end():] if m else text
    stop = re.search(r"^##\s+(Pending Fixes|Notes)\b", section, flags=re.MULTILINE)
    if stop:
        section = section[: stop.start()]
    return [ln.strip() for ln in section.splitlines() if re.match(r"^\s*-\s+\[\s\]\s+", ln)]


def _run_suite(cmd: list[str], timeout_s: int = 600) -> tuple[int, str]:
    try:
        proc = subprocess.run(
            cmd,
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
            timeout=timeout_s,
        )
        combined = (
            f"$ {' '.join(cmd)}\n"
            f"exit_code={proc.returncode}\n"
            f"--- STDOUT ---\n{proc.stdout}\n"
            f"--- STDERR ---\n{proc.stderr}\n"
        )
        return proc.returncode, combined
    except subprocess.TimeoutExpired as exc:
        out = exc.stdout.decode("utf-8", errors="replace") if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        err = exc.stderr.decode("utf-8", errors="replace") if isinstance(exc.stderr, bytes) else (exc.stderr or "")
        combined = (
            f"$ {' '.join(cmd)}\n"
            f"TIMEOUT after {timeout_s}s\n"
            f"--- STDOUT ---\n{out}\n"
            f"--- STDERR ---\n{err}\n"
        )
        return 124, combined


def _count_failures_in_output(suite_key: str, output: str) -> int:
    if suite_key == "00_build_deb":
        errs = len(re.findall(r":\s*error:", output))
        return 50 + max(1, errs)
    if suite_key == "01_lint":
        errs = len(re.findall(r"error TS\d+:", output))
        return 20 + max(1, errs)
    if suite_key == "02_vite_build":
        return 20
    if suite_key == "04_gtk_canvas":
        fails = len(re.findall(r"FAIL:", output))
        return max(1, fails)
    if suite_key == "05_python_elf_deb":
        m = re.search(r"FAILED\s*\(([^)]+)\)", output)
        if m:
            parts = m.group(1)
            total = 0
            for num in re.findall(r"(?:failures|errors)=(\d+)", parts):
                total += int(num)
            if total > 0:
                return total
        return 1
    if suite_key == "06_ts_engine":
        m = re.search(r"#\s*fail\s+(\d+)", output)
        if m and int(m.group(1)) > 0:
            return int(m.group(1))
        return 1
    if suite_key == "07_vitest_ui":
        m = re.search(r"Tests\s+(\d+)\s+failed", output)
        if m and int(m.group(1)) > 0:
            return int(m.group(1))
        fails = len(re.findall(r"^\s*FAIL\s+", output, flags=re.MULTILINE))
        return max(1, fails)
    return 1


def run_phase4_suites() -> tuple[int, dict[str, str]]:
    if FAILURES_DIR.exists():
        shutil.rmtree(FAILURES_DIR)
    FAILURES_DIR.mkdir(parents=True, exist_ok=True)

    suites: list[tuple[str, list[str]]] = [
        ("00_build_deb", ["npm", "run", "build:deb"]),
        ("01_lint", ["npm", "run", "lint"]),
        ("02_vite_build", ["npm", "run", "build"]),
        ("03_c_unit", ["make", "-C", "native", "test"]),
        ("04_gtk_canvas", ["xvfb-run", "-a", "-s", "-screen 0 1920x1080x24", "make", "-C", "native", "test-gtk"]),
        ("05_python_elf_deb", ["python3", "-m", "unittest", "discover", "-s", "linux/tests", "-p", "test_*.py", "-v"]),
        ("06_ts_engine", ["npx", "--yes", "tsx", "--test", "src/utils/snipEngine.test.ts"]),
        ("07_vitest_ui", ["npm", "run", "test:ui"]),
    ]

    total_failures = 0
    failure_logs: dict[str, str] = {}

    for key, cmd in suites:
        rc, out = _run_suite(cmd)
        if rc != 0:
            count = _count_failures_in_output(key, out)
            total_failures += count
            log_path = FAILURES_DIR / f"{key}.log"
            log_path.write_text(out, encoding="utf-8")
            failure_logs[key] = str(log_path)
            log(f"  FAIL [{key}] rc={rc} counted_failures={count} -> {log_path.name}")
        else:
            log(f"  PASS [{key}]")

    if total_failures == 0:
        rc, out = _run_suite(["npm", "test"])
        if rc != 0:
            total_failures += 1
            log_path = FAILURES_DIR / "08_npm_test.log"
            log_path.write_text(out, encoding="utf-8")
            failure_logs["08_npm_test"] = str(log_path)
            log(f"  FAIL [08_npm_test] rc={rc} -> {log_path.name}")
        else:
            log("  PASS [08_npm_test]")

    unchecked = count_unchecked_checklist_items()
    if unchecked:
        total_failures += len(unchecked)
        chk_log = FAILURES_DIR / "09_unchecked_items.log"
        chk_log.write_text("\n".join(unchecked) + "\n", encoding="utf-8")
        failure_logs["09_unchecked_items"] = str(chk_log)
        log(f"  FAIL [09_unchecked_items] count={len(unchecked)}")

    return total_failures, failure_logs


def write_blocked_report(best_failures: float, fixes_tried: list[str], failure_logs: dict[str, str]) -> None:
    excerpts: list[str] = []
    for key, path_str in sorted(failure_logs.items()):
        p = Path(path_str)
        if p.is_file():
            content = p.read_text(encoding="utf-8", errors="replace")
            tail = "\n".join(content.splitlines()[-80:])
            excerpts.append(f"### `{key}` (`{p.name}`)\n```text\n{tail}\n```")

    report = [
        "# Workflow Blocked Report",
        "",
        f"- **Best failing test count achieved**: `{best_failures}`",
        f"- **Remaining failure suites**: {', '.join(sorted(failure_logs.keys())) or 'None'}",
        "",
        "## Fixes Attempted",
        *([f"- {item}" for item in fixes_tried] or ["- None recorded"]),
        "",
        "## Verbatim Stack Trace / Failure Excerpts",
        *excerpts,
        "",
        "## Recommended Manual Resolution",
        "- Inspect the failure logs in `.workflow/failures/` and `.workflow/change-code-plan.md`.",
        "- Verify optional CLI dependencies (`xvfb-run`, `gcc`, `pkg-config`, `gtk+-3.0`, `Node 22`) and run `npm test` after applying the targeted fix.",
    ]
    BLOCKED_REPORT_FILE.write_text("\n".join(report) + "\n", encoding="utf-8")


# ==============================================================================
# Workflow Initialization
# ==============================================================================
WORKFLOW_DIR.mkdir(parents=True, exist_ok=True)
FAILURES_DIR.mkdir(parents=True, exist_ok=True)
SCRATCH_STATE.mkdir(parents=True, exist_ok=True)
SPEC_FILE.write_text(TARGET_FEATURE_SPEC, encoding="utf-8")

# ==============================================================================
# Phase 1: Scoped Architecture Plan (MODEL_HIGH)
# ==============================================================================
phase("Phase 1: Scoped Architecture Plan")
p1_res = await agent(
    prompt="""You are the Phase 1 Scoped Architecture Planner for SnipClip.
Do NOT call `run_workflow` or `swarm`.

1. Read `.workflow/target-spec.md` in full.
2. Inspect ONLY the relevant project files in `native/`, `scripts/`, `packaging/`, `src/`, `tests/`, `linux/tests/`, and `package.json` needed to design all 8 features cleanly without breaking any existing functionality or guardrail.
3. Write `.workflow/change-code-plan.md` with:
   - **Section 1: Scoped Architecture Plan & Minimal File Change List** (separate Native C11/GTK3 changes from Web Workbench TS/React changes; keep pure-C11 modules such as OCR TSV/sensitive-pattern parsing and XDG autostart management completely free of GTK/GLib/X11 headers so `native/build/test_snipclip_native` still links with `-lm` only; keep `SnipStudio.tsx` modular by extracting focused helper utilities/components if helpful; keep all optional tools `tesseract-ocr`, `zbar-tools`, `ffmpeg`, `wf-recorder` strictly in `.deb` `Recommends` in `scripts/build-deb.sh` without touching `Depends` or breaking the 16-file `.deb` layout).
   - **Section 2: Exact File Paths, Module Exports & Function/Type/API Signatures** covering all 8 features across C headers/sources and TypeScript modules/components.
   - **Section 3: Exact UI `data-testid` Selectors** for all new interactive Web controls while preserving all 14 existing `data-testid` hooks (`capture-overlay-canvas`, `snip-launcher-window`, `snip-editor-window`, `copy-snip-button`, `save-snip-button`, `editor-zoom-level`, `snip-editor-canvas`, `detected-protocol-value`, `detected-source-value`, `detected-capture-driver`, `detected-clipboard-driver`, `github-releases-link`, `copy-fallback-status`, `synced-deb-filename`).
   - **Section 4: Verified Build & Test Commands**:
     - Fast build/typecheck: `npm run build:deb && npm run lint && npm run build`
     - Unit/integration/UI suites: `npm test` and `npm run test:ui`
   - **Section 5: `## Acceptance Checklist`** containing itemized `- [ ]` checkboxes mapped 1:1 to every requirement in Features 1–8 and every Mandatory Non-Regression Guardrail.
4. Do NOT edit application source files in Phase 1 — only create `.workflow/change-code-plan.md`.
5. Call your `finish` tool with JSON `{"status": "ok", "summary": "<short plan summary>"}`.""",
    schema=RESULT_SCHEMA,
    role="Phase 1: Scoped Architecture Planner",
    type_name="self",
    workspace="inherit",
    model=MODEL_HIGH,
)
log(f"Phase 1 finished: {p1_res}")

# ==============================================================================
# Phase 2: Initial Implementation (MODEL_CODER in clean Native + Web passes)
# ==============================================================================
phase("Phase 2: Initial Implementation")
p2a_res = await agent(
    prompt="""You are Phase 2A (Native C11/GTK3 & Packaging Implementation).
Do NOT call `run_workflow` or `swarm`.

1. Read `.workflow/target-spec.md` and `.workflow/change-code-plan.md`.
2. Implement ONLY the Native C11 / GTK 3 / Cairo / GDBus / `native/Makefile` / `scripts/build-deb.sh` / `packaging/` portion of `.workflow/change-code-plan.md` across all 8 features while upholding every non-regression guardrail:
   - `native/build/test_snipclip_native` MUST compile and link with `-lm` ONLY (zero GTK/GLib/X11 headers in pure-C11 modules).
   - Keep `SC_LAUNCHER_WIDTH = 460`, `SC_LAUNCHER_HEIGHT = 200`, `launcher_min_w <= 460`, `editor_min_w <= 600`, and `annot_scroll` (`GtkScrolledWindow` with `GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER`).
   - Add `tesseract-ocr`, `zbar-tools`, `ffmpeg`, `wf-recorder` strictly to `.deb` `Recommends` in `scripts/build-deb.sh` — NEVER `Depends`. Keep `-Zxz --uniform-compression --root-owner-group` and `</dev/null >/dev/null 2>&1 || true`.
   - Zero `sh -c` calls (`g_spawn_sync` / `g_spawn_async` `argv[]` only), zero `connect()` on Wayland/X11 sockets pre-GTK, and zero `stderr` noise when optional D-Bus services (`StatusNotifierWatcher`) or CLI tools (`tesseract`, `zbarimg`, `wf-recorder`, `ffmpeg`) are missing.
3. Update `.workflow/change-code-plan.md` to mark implemented Native items `[x]`.
4. Run `make -C native clean all test && xvfb-run -a -s "-screen 0 1920x1080x24" make -C native test-gtk && bash ./scripts/build-deb.sh` and resolve any compile/build/C-test issues before finishing.
5. Call your `finish` tool with JSON `{"status": "ok", "summary": "<short native implementation summary>"}`.""",
    schema=RESULT_SCHEMA,
    role="Phase 2A: Native C11/GTK3 Implementer",
    type_name="self",
    workspace="inherit",
    model=MODEL_CODER,
)
log(f"Phase 2A finished: {p2a_res}")

p2b_res = await agent(
    prompt="""You are Phase 2B (Web Workbench TS/React Implementation & Full Build Sync).
Do NOT call `run_workflow` or `swarm`.

1. Read `.workflow/target-spec.md` and `.workflow/change-code-plan.md`.
2. Implement the Web Workbench TypeScript/React portion (`src/`) of `.workflow/change-code-plan.md` across all 8 features:
   - Extend `AnnotationTool` and `src/utils/snipEngine.ts` pure helpers (`Text`, `Step`, OCR text extraction/sensitive redaction helpers, QR payload helper, etc.).
   - Update `src/components/SnipStudio.tsx` (and any planned helper components) with all 8 interactive features + exact `data-testid` selectors from `.workflow/change-code-plan.md` while preserving all 14 existing `data-testid` hooks, `460x200` launcher geometry, 10 existing tools, ruler, crop, `25%–400%` zoom, PNG/JPEG export, and honest clipboard fallback behavior (zero `console.error` calls!).
   - Keep `DebReleaseSection.tsx` (`.deb` `Recommends` / file-tree tabs if updated) aligned with `scripts/build-deb.sh`.
3. Update `.workflow/change-code-plan.md` to mark all implemented checklist items `[x]`.
4. Run `npm run build:deb && npm run lint && npm run build` and fix any TypeScript or build issues before finishing.
5. Call your `finish` tool with JSON `{"status": "ok", "summary": "<short web implementation summary>"}`.""",
    schema=RESULT_SCHEMA,
    role="Phase 2B: Web Workbench Implementer",
    type_name="self",
    workspace="inherit",
    model=MODEL_CODER,
)
log(f"Phase 2B finished: {p2b_res}")

# ==============================================================================
# Phase 3: Spec-Anchored Test Suite (MODEL_HIGH)
# ==============================================================================
phase("Phase 3: Spec-Anchored Test Suite")
p3_res = await agent(
    prompt="""You are Phase 3 (Spec-Anchored Test Suite Author).
Do NOT call `run_workflow` or `swarm`.

1. Read `.workflow/target-spec.md` and `.workflow/change-code-plan.md` carefully.
2. Preserve 100% of existing tests in `native/tests/test_native.c`, `native/tests/test_editor_gtk.c`, `linux/tests/test_native_elf_and_deb.py`, `src/utils/snipEngine.test.ts`, and `tests/web-workbench.test.tsx`.
3. Add comprehensive spec-anchored unit, functional, edge-case, integration, and UI tests across:
   - `native/tests/test_native.c`: pure-C11 tests for Text/Step `sc_hit_test_annotation`, OCR TSV parsing & sensitive-pattern detection (emails, phones, IPv4, bearer/API tokens), XDG autostart `.desktop` atomic write/read/remove, and pure geometry/launcher invariants.
   - `native/tests/test_editor_gtk.c`: GTK 3 / Cairo tests under `Xvfb` for `SC_TOOL_TEXT`, auto-incrementing `SC_TOOL_STEP` badges + Undo/Eraser sequence consistency, Beautify frame rendering & export sizing, and non-destructive Crop/Export parity.
   - `linux/tests/test_native_elf_and_deb.py`: verify `Recommends` contains optional tools while `Depends` has zero new library dependencies, `.deb` still has 0 `.py` files, `--print-ui-metrics` still satisfies `launcher_default_w == 460`, `launcher_default_h == 200`, `launcher_min_w <= 460`, `editor_min_w <= 600`, and `--background` + `StatusNotifierItem` startup exits cleanly without errors when no `StatusNotifierWatcher` is present.
   - `src/utils/snipEngine.test.ts`: pure TS tests for `Text`, `Step`, OCR text/redaction logic, QR payload parsing, and 5-way `.deb` parity.
   - `tests/web-workbench.test.tsx` (and `tests/setup.ts` only if additional deterministic jsdom Canvas/Text/MediaRecorder stubs are needed): test all 8 new UI features (`Text`, `Step` numbering/undo, `Text Actions` copy/auto-redact, overlay `8x` pixel loupe & `C` hex copy, `Pin` `Ctrl+P` floating window, `Beautify` frame toggle, `Scan QR`, background autostart/tray simulation, and compact launcher Snip/Record mode) plus all 14 existing `data-testid` non-regression assertions with zero `console.error` calls.
   (Do NOT add load/stress tests — none are in the target spec.)
4. Write `.workflow/locked-tests.json` as `{"locked_tests": [<all test file paths including the 6 baseline test files and any new test files>]}`.
5. Do NOT edit implementation source files unless a test helper export in a test file needs import adjustments — focus strictly on tests and `.workflow/locked-tests.json`.
6. Call your `finish` tool with JSON `{"status": "ok", "summary": "<short test suite summary>"}`.""",
    schema=RESULT_SCHEMA,
    role="Phase 3: Spec-Anchored Test Author",
    type_name="self",
    workspace="inherit",
    model=MODEL_HIGH,
)
log(f"Phase 3 finished: {p3_res}")

locked_files = snapshot_locked_tests()
capture_checkpoint(INITIAL_CKPT_DIR)
log(f"Locked {len(locked_files)} test files and captured initial checkpoint.")

# ==============================================================================
# Bounded Repair Loop (Phases 4–6 + Circuit Breaker)
# ==============================================================================
attempt = 1
max_retries = 4
best_failures = float("inf")
has_best_checkpoint = False
consecutive_stalls = 0
escalation_used = False
fixes_tried: list[str] = []

while True:
    phase(f"Phase 4: Test Execution #{attempt}")
    failing_count, failure_logs = run_phase4_suites()
    log(f"Phase 4 #{attempt} total failing_count={failing_count}")

    if failing_count == 0 and not failure_logs:
        log("GREEN EXIT: All build gates, 6 test stages, and acceptance checklist items passed!")
        break

    if failing_count < best_failures:
        best_failures = failing_count
        capture_checkpoint(BEST_CKPT_DIR)
        has_best_checkpoint = True
        consecutive_stalls = 0
        if attempt >= max_retries and max_retries < 8:
            max_retries = min(8, attempt + 1)
            log(f"Circuit breaker: failures strictly decreased to {best_failures}; extending max_retries to {max_retries}.")
    else:
        if failing_count > best_failures and has_best_checkpoint:
            log(f"Circuit breaker rollback: {failing_count} > best {best_failures}; restoring best_checkpoint.")
            restore_checkpoint(BEST_CKPT_DIR)
            enforce_locked_tests()
        consecutive_stalls += 1
        log(f"Circuit breaker: consecutive_stalls={consecutive_stalls} (best={best_failures}, current={failing_count}).")

    if escalation_used and failing_count >= best_failures:
        log("Circuit breaker STOP: stall escalation pass did not resolve remaining failures.")
        if has_best_checkpoint and failing_count > best_failures:
            restore_checkpoint(BEST_CKPT_DIR)
            enforce_locked_tests()
        write_blocked_report(best_failures, fixes_tried, failure_logs)
        break

    if attempt > max_retries:
        log(f"Circuit breaker STOP: retry budget exhausted (attempt={attempt} > max_retries={max_retries}).")
        if has_best_checkpoint and failing_count > best_failures:
            restore_checkpoint(BEST_CKPT_DIR)
            enforce_locked_tests()
        write_blocked_report(best_failures, fixes_tried, failure_logs)
        break

    phase(f"Phase 5: Failure Triage #{attempt}")
    triage_res = await agent(
        prompt=f"""You are Phase 5 Failure Triage #{attempt}.
Do NOT call `run_workflow` or `swarm`.

1. Read `.workflow/target-spec.md`, `.workflow/change-code-plan.md`, and every log in `.workflow/failures/`.
2. Inspect ONLY the source and test lines implicated by those failures.
3. Update `.workflow/change-code-plan.md`:
   - Mark passing checklist items `[x]` and uncheck any failing item `[ ]`.
   - Write or replace a concise `## Pending Fixes` section at the end of `.workflow/change-code-plan.md` specifying the exact root causes, files, and surgical edits required.
4. Do NOT edit any locked test file in `.workflow/locked-tests.json` unless you are 100% certain a test assertion directly contradicts `.workflow/target-spec.md` (and note any such correction in `## Pending Fixes`).
5. Call your `finish` tool with JSON `{{"status": "ok", "summary": "<concise triage summary>"}}`.""",
        schema=RESULT_SCHEMA,
        role=f"Phase 5: Failure Triage #{attempt}",
        type_name="self",
        workspace="inherit",
        model=MODEL_HIGH,
    )
    log(f"Phase 5 #{attempt} finished: {triage_res}")
    snapshot_locked_tests()

    if consecutive_stalls >= 2 and not escalation_used:
        escalation_used = True
        phase(f"Phase 6 (Escalation): Direct High-Model Fix #{attempt}")
        esc_res = await agent(
            prompt=f"""You are the single allowed Phase 6 High-Model Escalation Fix #{attempt} after consecutive coder stalls.
Do NOT call `run_workflow` or `swarm`.

1. Read `.workflow/target-spec.md`, `.workflow/change-code-plan.md` (especially `## Pending Fixes`), and `.workflow/failures/*`.
2. Implement the fixes directly in the application/packaging files WITHOUT modifying any file listed in `.workflow/locked-tests.json`.
3. Update `.workflow/change-code-plan.md` checklist items `[x]` as appropriate.
4. Run `npm run build:deb && npm run lint && npm run build` and confirm exit code 0 before calling `finish`.
5. Call your `finish` tool with JSON `{{"status": "ok", "summary": "<concise escalation fix summary>"}}`.""",
            schema=RESULT_SCHEMA,
            role=f"Phase 6 (Escalation): High-Model Fix #{attempt}",
            type_name="self",
            workspace="inherit",
            model=MODEL_HIGH,
        )
        fixes_tried.append(f"Escalation #{attempt} (MODEL_HIGH): {esc_res.get('summary', '')}")
        reverted = enforce_locked_tests()
        if reverted:
            log(f"Reverted unauthorized locked test edits after escalation: {reverted}")
    else:
        phase(f"Phase 6: Targeted Fix #{attempt}")
        fix_res = await agent(
            prompt=f"""You are Phase 6 Targeted Fix #{attempt}.
Do NOT call `run_workflow` or `swarm`.

1. Read `.workflow/change-code-plan.md` (focusing on `## Pending Fixes`) and `.workflow/target-spec.md`.
2. Implement ONLY the fixes described in `## Pending Fixes`.
3. Do NOT touch any file listed in `.workflow/locked-tests.json` (unauthorized test edits will be reverted automatically).
4. Mark fixed checklist items `[x]` in `.workflow/change-code-plan.md`.
5. Run `npm run build:deb && npm run lint && npm run build` and resolve any build/type errors before calling `finish`.
6. Call your `finish` tool with JSON `{{"status": "ok", "summary": "<concise targeted fix summary>"}}`.""",
            schema=RESULT_SCHEMA,
            role=f"Phase 6: Targeted Fix #{attempt}",
            type_name="self",
            workspace="inherit",
            model=MODEL_CODER,
        )
        fixes_tried.append(f"Attempt #{attempt} (MODEL_CODER): {fix_res.get('summary', '')}")
        reverted = enforce_locked_tests()
        if reverted:
            log(f"Reverted unauthorized locked test edits after Phase 6 #{attempt}: {reverted}")

    attempt += 1
