import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {
  AnnotationTool,
  computeBeautifiedDimensions,
  computeLoupeLayout,
  computePolygonBounds,
  computeSnipWindowDimensions,
  computeStepNumbers,
  DEFAULT_BEAUTIFY_CONFIG,
  DEFAULT_CUSTOM_SHORTCUT,
  detectLinuxDisplaySession,
  DisplayProtocol,
  EDITOR_CHROME_HEIGHT,
  EDITOR_CHROME_WIDTH,
  EDITOR_MIN_HEIGHT,
  EDITOR_MIN_WIDTH,
  evaluateCaptureShortcut,
  fitRulerToCanvas,
  formatHexRgb,
  formatShortcutBinding,
  getContrastingTextColor,
  hitTestAnnotation,
  isEditableElement,
  LAUNCHER_WINDOW_HEIGHT,
  LAUNCHER_WINDOW_WIDTH,
  matchesShortcutBinding,
  normalizeRect,
  normalizeShortcutKey,
  parseShortcutString,
  resolveVersionReleaseMetadata,
  snapPointToRuler,
  stepBadgeRadius,
  textCalloutFontSize,
  validateRecordedShortcut,
} from './snipEngine';
import {
  findSensitiveOcrRegions,
  isSensitiveApiToken,
  isSensitiveEmail,
  isSensitiveIpv4,
  isSensitivePhone,
  joinOcrWords,
  parseOcrTsv,
  parseQrPayload,
} from './ocrRedact';
import { decodeBase64ToBytes, isValidDebianArchiveBytes } from './debDownload';

const defaultBins = {
  gdbus: true,
  grim: false,
  gnomeScreenshot: false,
  spectacle: false,
  wlCopy: true,
  xclip: true,
  xsel: false,
};

test('detects Wayland session via XDG_SESSION_TYPE and selects portal + wl-copy', () => {
  const res = detectLinuxDisplaySession(
    {
      XDG_SESSION_TYPE: 'wayland',
      WAYLAND_DISPLAY: 'wayland-0',
      DISPLAY: ':0',
      XDG_CURRENT_DESKTOP: 'GNOME',
    },
    defaultBins
  );
  assert.equal(res.protocol, DisplayProtocol.Wayland);
  assert.equal(res.detectionSource, 'XDG_SESSION_TYPE=wayland');
  assert.equal(res.gdkBackend, 'wayland,x11');
  assert.equal(res.clipboardDriver, 'wl-copy + GtkClipboard');
  assert.match(res.captureDriver, /xdg-desktop-portal/);
  assert.equal(res.supportsX11WindowEnumeration, false);
});

test('detects X11 session and enables native libX11 _NET_CLIENT_LIST_STACKING window enumeration', () => {
  const res = detectLinuxDisplaySession(
    {
      XDG_SESSION_TYPE: 'x11',
      WAYLAND_DISPLAY: '',
      DISPLAY: ':0.0',
      XDG_CURRENT_DESKTOP: 'XFCE',
    },
    defaultBins
  );
  assert.equal(res.protocol, DisplayProtocol.X11);
  assert.equal(res.detectionSource, 'XDG_SESSION_TYPE=x11');
  assert.equal(res.gdkBackend, 'x11');
  assert.equal(res.clipboardDriver, 'xclip + GtkClipboard');
  assert.equal(res.supportsX11WindowEnumeration, true);
});

test('prefers Wayland socket over XWayland DISPLAY when XDG_SESSION_TYPE is unset', () => {
  const res = detectLinuxDisplaySession(
    {
      XDG_SESSION_TYPE: '',
      WAYLAND_DISPLAY: 'wayland-1',
      DISPLAY: ':0',
      XDG_CURRENT_DESKTOP: 'sway',
    },
    { ...defaultBins, gdbus: false, grim: true }
  );
  assert.equal(res.protocol, DisplayProtocol.Wayland);
  assert.equal(res.detectionSource, 'WAYLAND_DISPLAY=wayland-1');
  assert.match(res.captureDriver, /grim/);
});

test('falls back through Wayland screenshot drivers (gnome-screenshot, spectacle, XWayland)', () => {
  const env = {
    XDG_SESSION_TYPE: 'wayland',
    WAYLAND_DISPLAY: 'wayland-0',
    DISPLAY: ':0',
    XDG_CURRENT_DESKTOP: 'KDE',
  };
  const kdeRes = detectLinuxDisplaySession(env, {
    ...defaultBins,
    gdbus: false,
    grim: false,
    spectacle: true,
    wlCopy: false,
  });
  assert.equal(kdeRes.captureDriver, 'spectacle (KDE)');
  assert.equal(kdeRes.clipboardDriver, 'GtkClipboard');

  const xwaylandRes = detectLinuxDisplaySession(env, {
    ...defaultBins,
    gdbus: false,
    grim: false,
    gnomeScreenshot: false,
    spectacle: false,
  });
  assert.equal(xwaylandRes.captureDriver, 'gdk_pixbuf_get_from_window (XWayland fallback)');
});

test('falls back through X11 clipboard drivers (xclip -> GtkClipboard, xsel ignored)', () => {
  const env = {
    XDG_SESSION_TYPE: 'x11',
    WAYLAND_DISPLAY: '',
    DISPLAY: ':0',
    XDG_CURRENT_DESKTOP: 'i3',
  };
  const xclipRes = detectLinuxDisplaySession(env, { ...defaultBins, xclip: true, xsel: true });
  assert.equal(xclipRes.clipboardDriver, 'xclip + GtkClipboard');
  assert.equal(xclipRes.supportsX11WindowEnumeration, true);

  // xsel has no PNG image-target support in the native backend, so it never claims the clipboard
  const xselOnlyRes = detectLinuxDisplaySession(env, { ...defaultBins, xclip: false, xsel: true });
  assert.equal(xselOnlyRes.clipboardDriver, 'GtkClipboard');

  const gtkRes = detectLinuxDisplaySession(env, {
    ...defaultBins,
    xclip: false,
    xsel: false,
  });
  assert.equal(gtkRes.clipboardDriver, 'GtkClipboard');
});

test('Wayland capture priority mirrors native backend (wlroots grim -> portal -> grim -> spectacle -> gnome-screenshot)', () => {
  const waylandEnv = (desktop: string) => ({
    XDG_SESSION_TYPE: 'wayland',
    WAYLAND_DISPLAY: 'wayland-0',
    DISPLAY: ':0',
    XDG_CURRENT_DESKTOP: desktop,
  });

  // wlroots compositors (sway/Hyprland/river/Wayfire) prefer grim even when the portal exists
  for (const desktop of ['sway', 'Hyprland', 'river', 'wayfire:wlroots']) {
    const res = detectLinuxDisplaySession(waylandEnv(desktop), {
      ...defaultBins,
      gdbus: true,
      grim: true,
    });
    assert.equal(res.captureDriver, 'grim (wlroots Screencopy)', desktop);
  }

  // wlroots without grim falls back to the portal
  assert.equal(
    detectLinuxDisplaySession(waylandEnv('sway'), { ...defaultBins, gdbus: true, grim: false })
      .captureDriver,
    'xdg-desktop-portal (GDBus Screenshot)'
  );

  // GNOME with gdbus (and even grim installed) selects the portal
  assert.equal(
    detectLinuxDisplaySession(waylandEnv('GNOME'), { ...defaultBins, gdbus: true, grim: true })
      .captureDriver,
    'xdg-desktop-portal (GDBus Screenshot)'
  );

  // Non-wlroots desktop without gdbus but with grim uses grim
  assert.equal(
    detectLinuxDisplaySession(waylandEnv('GNOME'), { ...defaultBins, gdbus: false, grim: true })
      .captureDriver,
    'grim (wlroots Screencopy)'
  );

  // spectacle beats gnome-screenshot when neither gdbus nor grim are available
  assert.equal(
    detectLinuxDisplaySession(waylandEnv('KDE'), {
      ...defaultBins,
      gdbus: false,
      grim: false,
      spectacle: true,
      gnomeScreenshot: true,
    }).captureDriver,
    'spectacle (KDE)'
  );

  assert.equal(
    detectLinuxDisplaySession(waylandEnv('GNOME'), {
      ...defaultBins,
      gdbus: false,
      grim: false,
      spectacle: false,
      gnomeScreenshot: true,
    }).captureDriver,
    'gnome-screenshot'
  );
});

test('returns Headless protocol when neither Wayland nor X11 variables exist', () => {
  const res = detectLinuxDisplaySession(
    {
      XDG_SESSION_TYPE: '',
      WAYLAND_DISPLAY: '',
      DISPLAY: '',
      XDG_CURRENT_DESKTOP: '',
    },
    defaultBins
  );
  assert.equal(res.protocol, DisplayProtocol.Headless);
  assert.equal(res.gdkBackend, 'broadway');
  assert.equal(res.desktopEnvironment, 'Generic Linux Desktop');
});

test('normalizes inverted drag coordinates and clamps to desktop bounds', () => {
  const rect = normalizeRect({ x: 350, y: 280 }, { x: 100, y: -20 }, 1120, 640);
  assert.deepEqual(rect, { x: 100, y: 0, width: 250, height: 280 });

  const clamped = normalizeRect({ x: 1000, y: 500 }, { x: 1400, y: 900 }, 1120, 640);
  assert.deepEqual(clamped, { x: 1000, y: 500, width: 120, height: 140 });

  // Boundary rounding: Math.round(99.5) = 100 and Math.round(0.5) = 1 would overflow to 101
  const edge = normalizeRect({ x: 99.5, y: 99.5 }, { x: 100, y: 100 }, 100, 100);
  assert.ok(edge.x + edge.width <= 100, `x + width = ${edge.x + edge.width}`);
  assert.ok(edge.y + edge.height <= 100, `y + height = ${edge.y + edge.height}`);
  assert.deepEqual(edge, { x: 100, y: 100, width: 0, height: 0 });

  const nearEdge = normalizeRect({ x: 10.5, y: 20.5 }, { x: 200, y: 200 }, 100, 100);
  assert.ok(nearEdge.x + nearEdge.width <= 100);
  assert.ok(nearEdge.y + nearEdge.height <= 100);
});

test('computes freeform lasso bounding box and rejects tiny degenerate paths', () => {
  assert.equal(computePolygonBounds([{ x: 10, y: 10 }, { x: 40, y: 40 }], 800, 600), null);

  const tiny = computePolygonBounds(
    [
      { x: 10, y: 10 },
      { x: 12, y: 11 },
      { x: 11, y: 13 },
    ],
    800,
    600
  );
  assert.equal(tiny, null);

  const valid = computePolygonBounds(
    [
      { x: 40, y: 50 },
      { x: 240, y: 65 },
      { x: 190, y: 210 },
    ],
    800,
    600
  );
  assert.deepEqual(valid, { x: 40, y: 50, width: 200, height: 160 });
});

test('fits ruler cleanly inside narrow and wide captured canvases while preserving visibility and angle', () => {
  const fitted = fitRulerToCanvas(260, 190, { visible: true, angleDeg: 35 });
  assert.equal(fitted.visible, true);
  assert.equal(fitted.angleDeg, 35);
  assert.equal(fitted.x, 130);
  assert.equal(fitted.y, 95);
  assert.ok(fitted.length <= 210);
});

test('snaps pen points cleanly onto horizontal and rotated ruler edges', () => {
  const horizontalRuler = {
    visible: true,
    x: 300,
    y: 200,
    angleDeg: 0,
    length: 420,
    halfThickness: 28,
  };
  const snappedBottom = snapPointToRuler({ x: 340, y: 235 }, horizontalRuler, 16);
  assert.equal(Math.round(snappedBottom.x), 340);
  assert.equal(Math.round(snappedBottom.y), 228);

  const snappedTop = snapPointToRuler({ x: 280, y: 166 }, horizontalRuler, 16);
  assert.equal(Math.round(snappedTop.x), 280);
  assert.equal(Math.round(snappedTop.y), 172);

  // Hidden ruler never alters coordinates
  const hidden = snapPointToRuler({ x: 340, y: 235 }, { ...horizontalRuler, visible: false }, 16);
  assert.deepEqual(hidden, { x: 340, y: 235 });

  // Vertical 90-degree ruler snaps X to 300 - 28 = 272
  const verticalRuler = { ...horizontalRuler, angleDeg: 90 };
  const snappedVert = snapPointToRuler({ x: 266, y: 220 }, verticalRuler, 16);
  assert.equal(Math.round(snappedVert.x), 272);
  assert.equal(Math.round(snappedVert.y), 220);
});

test('hit-tests annotations accurately for stroke eraser across shapes and polylines', () => {
  const arrowOp = {
    id: 'a1',
    tool: AnnotationTool.Arrow,
    color: '#ef4444',
    strokeWidth: 3,
    points: [
      { x: 50, y: 50 },
      { x: 250, y: 50 },
    ],
  };
  assert.equal(hitTestAnnotation({ x: 150, y: 56 }, arrowOp, 12), true);
  assert.equal(hitTestAnnotation({ x: 150, y: 95 }, arrowOp, 12), false);

  const penOp = {
    id: 'p1',
    tool: AnnotationTool.Pen,
    color: '#2563eb',
    strokeWidth: 4,
    points: [
      { x: 20, y: 20 },
      { x: 120, y: 20 },
      { x: 120, y: 120 },
    ],
  };
  assert.equal(hitTestAnnotation({ x: 124, y: 75 }, penOp, 10), true);
  assert.equal(hitTestAnnotation({ x: 60, y: 75 }, penOp, 10), false);

  const redactOp = {
    id: 'r1',
    tool: AnnotationTool.Redact,
    color: '#0f172a',
    strokeWidth: 3,
    points: [
      { x: 200, y: 100 },
      { x: 340, y: 160 },
    ],
  };
  assert.equal(hitTestAnnotation({ x: 270, y: 130 }, redactOp, 10), true);
});

test('synchronizes GitHub release tag to .deb filename and CLI version string', () => {
  const synced = resolveVersionReleaseMetadata('v2.0.0');
  assert.equal(synced.valid, true);
  assert.equal(synced.version, '2.0.0');
  assert.equal(synced.releaseTag, 'v2.0.0');
  assert.equal(synced.debFilename, 'snipclip_2.0.0_amd64.deb');
  assert.match(synced.cliBanner, /SnipClip 2\.0\.0 \(snipclip_2\.0\.0_amd64\.deb, release v2\.0\.0\)/);

  const prerelease = resolveVersionReleaseMetadata('2.1.0-rc1');
  assert.equal(prerelease.valid, true);
  assert.equal(prerelease.debFilename, 'snipclip_2.1.0-rc1_amd64.deb');

  assert.equal(resolveVersionReleaseMetadata('').valid, false);
  assert.equal(resolveVersionReleaseMetadata('not-a-semver').valid, false);
});

test('normalizes PrintScreen, SysRq, function keys, and layout-independent Key/Digit codes', () => {
  assert.equal(normalizeShortcutKey('PrintScreen'), 'PrintScreen');
  assert.equal(normalizeShortcutKey('SysRq', 'PrintScreen'), 'PrintScreen');
  assert.equal(normalizeShortcutKey('Unidentified', 'PrintScreen'), 'PrintScreen');
  assert.equal(normalizeShortcutKey('ß', 'KeyS'), 'S');
  assert.equal(normalizeShortcutKey('@', 'Digit2'), '2');
  assert.equal(normalizeShortcutKey('f9'), 'F9');
  assert.equal(normalizeShortcutKey(' ', 'Space'), 'Space');
});

test('formats, parses, and validates recorded custom keyboard shortcuts cleanly', () => {
  // Modifier-only press stays pending while user continues holding chord
  const modOnly = validateRecordedShortcut({ key: 'Control', ctrlKey: true });
  assert.equal(modOnly.valid, false);
  assert.equal(modOnly.pendingModifierOnly, true);

  // Bare single character without modifier is rejected with helpful guidance
  const bareChar = validateRecordedShortcut({ key: 's', code: 'KeyS' });
  assert.equal(bareChar.valid, false);
  assert.ok(bareChar.error && bareChar.error.includes('Ctrl, Alt, or Shift'));

  // Reserved Undo/Redo combinations cannot be overwritten
  const reservedUndo = validateRecordedShortcut({ key: 'z', code: 'KeyZ', ctrlKey: true });
  assert.equal(reservedUndo.valid, false);
  assert.match(reservedUndo.error ?? '', /reserved for Undo and Redo/);

  // Valid custom combination (Alt+Shift+K)
  const validChord = validateRecordedShortcut({
    key: 'K',
    code: 'KeyK',
    altKey: true,
    shiftKey: true,
  });
  assert.equal(validChord.valid, true);
  assert.deepEqual(validChord.binding, {
    ctrlOrMeta: false,
    alt: true,
    shift: true,
    key: 'K',
  });
  const formatted = formatShortcutBinding(validChord.binding!);
  assert.equal(formatted, 'Alt+Shift+K');
  assert.deepEqual(parseShortcutString(formatted), validChord.binding);

  // Standalone F-key and PrintScreen are allowed without modifiers
  const fKey = validateRecordedShortcut({ key: 'F9', code: 'F9' });
  assert.equal(fKey.valid, true);
  assert.equal(formatShortcutBinding(fKey.binding!), 'F9');
});

test('evaluates PrintScreen and custom capture shortcuts while protecting inputs and active captures', () => {
  const baseOptions = {
    printScreenEnabled: true,
    customShortcut: DEFAULT_CUSTOM_SHORTCUT, // Ctrl+Shift+S
    isEditableTarget: false,
    isRecordingShortcut: false,
    isCapturing: false,
    isCountingDown: false,
  };

  // 1. PrintScreen triggers capture immediately
  const prtSc = evaluateCaptureShortcut(
    { key: 'PrintScreen', code: 'PrintScreen' },
    baseOptions
  );
  assert.deepEqual(prtSc, { triggered: true, matchedTrigger: 'PrintScreen' });

  // 2. Disabled PrintScreen does not trigger
  const prtScDisabled = evaluateCaptureShortcut(
    { key: 'PrintScreen', code: 'PrintScreen' },
    { ...baseOptions, printScreenEnabled: false }
  );
  assert.equal(prtScDisabled.triggered, false);

  // 3. Custom shortcut (Ctrl+Shift+S) triggers capture
  const customHit = evaluateCaptureShortcut(
    { key: 'S', code: 'KeyS', ctrlKey: true, shiftKey: true },
    baseOptions
  );
  assert.deepEqual(customHit, { triggered: true, matchedTrigger: 'Ctrl+Shift+S' });

  // 4. Custom shortcut does NOT hijack typing inside <input>, <textarea>, or <select>
  assert.equal(isEditableElement({ tagName: 'INPUT' }), true);
  assert.equal(isEditableElement({ tagName: 'DIV' }), false);
  const blockedInInput = evaluateCaptureShortcut(
    { key: 'S', code: 'KeyS', ctrlKey: true, shiftKey: true },
    { ...baseOptions, isEditableTarget: true }
  );
  assert.equal(blockedInInput.triggered, false);

  // 5. Key auto-repeat, active capture overlay, countdown, and shortcut recording suppress re-triggers
  assert.equal(
    evaluateCaptureShortcut(
      { key: 'PrintScreen', repeat: true },
      baseOptions
    ).triggered,
    false
  );
  assert.equal(
    evaluateCaptureShortcut(
      { key: 'PrintScreen' },
      { ...baseOptions, isCapturing: true }
    ).triggered,
    false
  );
  assert.equal(
    evaluateCaptureShortcut(
      { key: 'PrintScreen' },
      { ...baseOptions, isRecordingShortcut: true }
    ).triggered,
    false
  );
  assert.equal(
    matchesShortcutBinding(
      { key: 's', code: 'KeyS', metaKey: true, shiftKey: true },
      DEFAULT_CUSTOM_SHORTCUT
    ),
    true
  );
});

test('computes compact Windows 11 launcher (460x200) and dynamic editor window dimensions', () => {
  assert.equal(LAUNCHER_WINDOW_WIDTH, 460);
  assert.equal(LAUNCHER_WINDOW_HEIGHT, 200);
  assert.equal(EDITOR_MIN_WIDTH, 560);
  assert.equal(EDITOR_MIN_HEIGHT, 380);
  assert.equal(EDITOR_CHROME_WIDTH, 48);
  assert.equal(EDITOR_CHROME_HEIGHT, 136);

  // 1. Empty launcher (0x0) defaults to compact 460x200 frame
  assert.deepEqual(computeSnipWindowDimensions(0, 0), {
    width: 460,
    height: 200,
    isLauncher: true,
  });

  // Launcher clamps cleanly on very narrow workareas (> 120px)
  assert.deepEqual(computeSnipWindowDimensions(0, 0, 380, 210), {
    width: 348,
    height: 178,
    isLauncher: true,
  });

  // 2. Small snip (240x140) expands to editor minimum bounds (560x380)
  assert.deepEqual(computeSnipWindowDimensions(240, 140, 1920, 1080), {
    width: 560,
    height: 380,
    isLauncher: false,
  });

  // 3. Medium snip (620x380) sizes naturally to image + editor chrome (668x516)
  assert.deepEqual(computeSnipWindowDimensions(620, 380, 1920, 1080), {
    width: 620 + EDITOR_CHROME_WIDTH,
    height: 380 + EDITOR_CHROME_HEIGHT,
    isLauncher: false,
  });

  // 4. Fullscreen snip (1920x1080) clamps cleanly to 80% of monitor workarea (1536x864)
  assert.deepEqual(computeSnipWindowDimensions(1920, 1080, 1920, 1080), {
    width: Math.floor(1920 * 0.8),
    height: Math.floor(1080 * 0.8),
    isLauncher: false,
  });
});

test('cross-stack parity: VERSION, releaseInfo.json, C snipclip_version.h, ELF binary, and built .deb match', () => {
  const rootDir = path.resolve(import.meta.dirname, '../..');
  const rootVersion = fs.readFileSync(path.join(rootDir, 'VERSION'), 'utf-8').trim();
  const releaseJson = JSON.parse(
    fs.readFileSync(path.join(rootDir, 'src/data/releaseInfo.json'), 'utf-8')
  );
  const cVersionHeader = fs.readFileSync(
    path.join(rootDir, 'native/include/snipclip_version.h'),
    'utf-8'
  );

  assert.equal(releaseJson.version, rootVersion);
  assert.equal(releaseJson.debFilename, `snipclip_${rootVersion}_${releaseJson.architecture}.deb`);
  assert.match(
    cVersionHeader,
    new RegExp(`#define SNIPCLIP_VERSION "${rootVersion.replace(/\./g, '\\.')}"`)
  );

  // Verify compiled native ELF-64 binary exists and starts with \x7fELF
  const elfPath = path.join(rootDir, 'native/build/snipclip');
  assert.equal(fs.existsSync(elfPath), true);
  const elfBytes = fs.readFileSync(elfPath);
  assert.equal(elfBytes[0], 0x7f);
  assert.equal(elfBytes[1], 0x45); // 'E'
  assert.equal(elfBytes[2], 0x4c); // 'L'
  assert.equal(elfBytes[3], 0x46); // 'F'

  const debFilePath = path.join(rootDir, 'public/releases', releaseJson.debFilename);
  assert.equal(fs.existsSync(debFilePath), true);
  const debBytes = fs.readFileSync(debFilePath);
  const sha256 = crypto.createHash('sha256').update(debBytes).digest('hex');
  assert.equal(sha256, releaseJson.sha256);
  assert.equal(debBytes.byteLength, releaseJson.sizeBytes);

  // Verify embedded debBase64 binary payload matches exact dpkg-deb output and !<arch>\n header
  assert.equal(typeof releaseJson.debBase64, 'string');
  const embeddedBytes = decodeBase64ToBytes(releaseJson.debBase64);
  assert.equal(embeddedBytes.byteLength, releaseJson.sizeBytes);
  assert.equal(isValidDebianArchiveBytes(embeddedBytes), true);
  const embeddedSha256 = crypto.createHash('sha256').update(embeddedBytes).digest('hex');
  assert.equal(embeddedSha256, releaseJson.sha256);

  // Verify HTML interstitial pages are rejected and can never masquerade as a .deb archive
  const fakeHtml = new TextEncoder().encode(
    '<!DOCTYPE html><html><head><title>Loading...</title></head><body>Auth proxy</body></html>'
  );
  assert.equal(isValidDebianArchiveBytes(fakeHtml), false);
});

test('computes Text font sizing, Step badge numbering, contrast, and eraser hit-testing', () => {
  assert.equal(textCalloutFontSize(3), 17);
  assert.equal(stepBadgeRadius(3), 13);
  assert.equal(getContrastingTextColor('#ffffff'), '#0f172a');
  assert.equal(getContrastingTextColor('#0f172a'), '#ffffff');

  const ops = [
    { id: 's1', tool: AnnotationTool.Step, color: '#ef4444', strokeWidth: 3, points: [{ x: 40, y: 40 }] },
    { id: 'p1', tool: AnnotationTool.Pen, color: '#ef4444', strokeWidth: 3, points: [{ x: 10, y: 10 }] },
    { id: 's2', tool: AnnotationTool.Step, color: '#2563eb', strokeWidth: 4, points: [{ x: 100, y: 80 }] },
  ];
  const map = computeStepNumbers(ops);
  assert.equal(map.get('s1'), 1);
  assert.equal(map.get('s2'), 2);
  assert.equal(hitTestAnnotation({ x: 45, y: 45 }, ops[0], 10), true);
  assert.equal(hitTestAnnotation({ x: 200, y: 200 }, ops[0], 10), false);

  const textOp = {
    id: 't1',
    tool: AnnotationTool.Text,
    color: '#0f172a',
    strokeWidth: 3,
    text: 'Check here',
    points: [
      { x: 50, y: 50 },
      { x: 160, y: 74 },
    ],
  };
  assert.equal(hitTestAnnotation({ x: 100, y: 60 }, textOp, 8), true);
  assert.equal(hitTestAnnotation({ x: 300, y: 300 }, textOp, 8), false);
});

test('computes 8x loupe edge auto-flipping, hex formatting, beautify sizing, and Ctrl+P reservation', () => {
  assert.equal(formatHexRgb(15, 23, 42), '#0F172A');

  const normal = computeLoupeLayout(100, 100, 1120, 620, 176, 176, 20);
  assert.equal(normal.flippedLeft, false);
  assert.equal(normal.flippedUp, false);
  assert.equal(normal.boxX, 120);
  assert.equal(normal.boxY, 120);

  const edge = computeLoupeLayout(1100, 600, 1120, 620, 176, 176, 20);
  assert.equal(edge.flippedLeft, true);
  assert.equal(edge.flippedUp, true);
  assert.ok(edge.boxX + edge.boxW <= 1120);
  assert.ok(edge.boxY + edge.boxH <= 620);

  assert.deepEqual(computeBeautifiedDimensions(500, 300, DEFAULT_BEAUTIFY_CONFIG), {
    width: 500,
    height: 300,
  });
  assert.deepEqual(
    computeBeautifiedDimensions(500, 300, { ...DEFAULT_BEAUTIFY_CONFIG, enabled: true, padding: 40 }),
    { width: 580, height: 380 }
  );

  // Ctrl+P reserved for Pin Snip, Ctrl+Alt+P preset remains allowed
  const pinConflict = validateRecordedShortcut({ key: 'p', code: 'KeyP', ctrlKey: true });
  assert.equal(pinConflict.valid, false);
  assert.match(pinConflict.error ?? '', /Pin Snip/);

  const presetAltP = validateRecordedShortcut({
    key: 'p',
    code: 'KeyP',
    ctrlKey: true,
    altKey: true,
  });
  assert.equal(presetAltP.valid, true);
});

test('parses Tesseract TSV OCR words, detects sensitive tokens, and parses QR payloads', () => {
  const tsv = [
    'level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext',
    '5\t1\t1\t1\t1\t1\t10\t20\t50\t16\t95\tEmail:',
    '5\t1\t1\t1\t1\t2\t65\t20\t120\t16\t94\tsecops@snipclip.dev',
    '5\t1\t1\t1\t2\t1\t10\t45\t42\t16\t92\tBearer',
    '5\t1\t1\t1\t2\t2\t58\t45\t140\t16\t91\tsk_live_9876543210abcdef',
    '5\t1\t1\t1\t3\t1\t10\t70\t80\t16\t93\t10.24.8.14',
  ].join('\n');

  const words = parseOcrTsv(tsv);
  assert.equal(words.length, 5);
  assert.equal(
    joinOcrWords(words),
    'Email: secops@snipclip.dev\nBearer sk_live_9876543210abcdef\n10.24.8.14'
  );

  const matches = findSensitiveOcrRegions(words, 800, 600);
  assert.equal(matches.length, 3);
  assert.equal(matches[0].kind, 'email');
  assert.equal(matches[1].kind, 'token');
  assert.equal(matches[2].kind, 'ipv4');

  const qr = parseQrPayload('  https://github.com/ddastoor/SnipClip/releases/tag/v2.1.0  \n');
  assert.equal(qr.found, true);
  assert.equal(qr.isUrl, true);
  assert.equal(parseQrPayload('   \n').found, false);
});

test('5-way release parity includes SHA256SUMS and optional Recommends without altering Depends', () => {
  const rootDir = path.resolve(import.meta.dirname, '../..');
  const releaseJson = JSON.parse(
    fs.readFileSync(path.join(rootDir, 'src/data/releaseInfo.json'), 'utf-8')
  );
  const shaSumsText = fs.readFileSync(
    path.join(rootDir, 'public/releases/SHA256SUMS'),
    'utf-8'
  ).trim();
  const debBytes = fs.readFileSync(
    path.join(rootDir, 'public/releases', releaseJson.debFilename)
  );
  const actualSha = crypto.createHash('sha256').update(debBytes).digest('hex');

  assert.equal(shaSumsText, `${actualSha}  ${releaseJson.debFilename}`);
  assert.equal(releaseJson.sha256sumLine, shaSumsText);

  assert.equal(
    releaseJson.depends,
    'libc6 (>= 2.35), libgtk-3-0t64 | libgtk-3-0, libglib2.0-0t64 | libglib2.0-0, libcairo2, libx11-6'
  );
  for (const pkg of ['tesseract-ocr', 'zbar-tools', 'ffmpeg', 'wf-recorder']) {
    assert.ok(releaseJson.recommends.includes(pkg), `Missing Recommends: ${pkg}`);
    assert.ok(!releaseJson.depends.includes(pkg), `Optional pkg in Depends: ${pkg}`);
  }
});

test('Text, Step re-sequencing, contrast, and hit-testing edge cases', () => {
  assert.equal(textCalloutFontSize(0), 14);
  assert.equal(textCalloutFontSize(100), 44);
  assert.equal(stepBadgeRadius(0), 12);
  assert.equal(stepBadgeRadius(100), 26);

  assert.equal(getContrastingTextColor('not-a-hex'), '#ffffff');
  assert.equal(getContrastingTextColor('#facc15'), '#0f172a');
  assert.equal(getContrastingTextColor('#2563eb'), '#ffffff');

  assert.equal(computeStepNumbers([]).size, 0);
  const afterDeleteStep1 = [
    { id: 'p1', tool: AnnotationTool.Pen, color: '#ef4444', strokeWidth: 3, points: [{ x: 5, y: 5 }] },
    { id: 's2', tool: AnnotationTool.Step, color: '#2563eb', strokeWidth: 4, points: [{ x: 100, y: 80 }] },
    { id: 's3', tool: AnnotationTool.Step, color: '#2563eb', strokeWidth: 4, points: [{ x: 160, y: 80 }] },
  ];
  const reseq = computeStepNumbers(afterDeleteStep1);
  assert.equal(reseq.get('s2'), 1);
  assert.equal(reseq.get('s3'), 2);
  assert.equal(reseq.has('p1'), false);

  const emptyStep = {
    id: 'empty-step',
    tool: AnnotationTool.Step,
    color: '#ef4444',
    strokeWidth: 4,
    points: [],
  };
  assert.equal(hitTestAnnotation({ x: 0, y: 0 }, emptyStep, 10), false);

  const stepBoundary = {
    id: 'sb',
    tool: AnnotationTool.Step,
    color: '#ef4444',
    strokeWidth: 4,
    points: [{ x: 100, y: 100 }],
  };
  const expectedThresh = Math.max(10, stepBadgeRadius(4) + 4);
  assert.equal(hitTestAnnotation({ x: 100 + expectedThresh, y: 100 }, stepBoundary, 10), true);
  assert.equal(hitTestAnnotation({ x: 100 + expectedThresh + 1, y: 100 }, stepBoundary, 10), false);

  const invertedText = {
    id: 't-inv',
    tool: AnnotationTool.Text,
    color: '#0f172a',
    strokeWidth: 3,
    text: 'Inverted',
    points: [
      { x: 160, y: 74 },
      { x: 50, y: 50 },
    ],
  };
  assert.equal(hitTestAnnotation({ x: 105, y: 62 }, invertedText, 8), true);
  assert.equal(hitTestAnnotation({ x: 40, y: 62 }, invertedText, 8), false);
});

test('Loupe edge flips, Beautify padding bounds, and formatHexRgb clamping', () => {
  assert.equal(formatHexRgb(-5, 300, 10), '#00FF0A');

  const rightOnly = computeLoupeLayout(1100, 100, 1120, 620, 176, 176, 20);
  assert.equal(rightOnly.flippedLeft, true);
  assert.equal(rightOnly.flippedUp, false);
  assert.ok(rightOnly.boxX + rightOnly.boxW <= 1116);

  const bottomOnly = computeLoupeLayout(100, 600, 1120, 620, 176, 176, 20);
  assert.equal(bottomOnly.flippedLeft, false);
  assert.equal(bottomOnly.flippedUp, true);
  assert.ok(bottomOnly.boxY + bottomOnly.boxH <= 616);

  const topLeft = computeLoupeLayout(0, 0, 1120, 620, 176, 176, 20);
  assert.equal(topLeft.flippedLeft, false);
  assert.equal(topLeft.flippedUp, false);
  assert.equal(topLeft.boxX, 20);
  assert.equal(topLeft.boxY, 20);

  const tinyVp = computeLoupeLayout(40, 40, 80, 80, 176, 176, 20);
  assert.ok(tinyVp.boxX >= 0 && tinyVp.boxY >= 0);

  assert.deepEqual(
    computeBeautifiedDimensions(0, 0, { ...DEFAULT_BEAUTIFY_CONFIG, enabled: true }),
    { width: 0, height: 0 }
  );
  assert.deepEqual(
    computeBeautifiedDimensions(400, 300, { ...DEFAULT_BEAUTIFY_CONFIG, enabled: true, padding: 2 }),
    { width: 416, height: 316 }
  );
  assert.deepEqual(
    computeBeautifiedDimensions(400, 300, { ...DEFAULT_BEAUTIFY_CONFIG, enabled: true, padding: 400 }),
    { width: 720, height: 620 }
  );
});

test('OCR TSV edge cases, multi-word phones, cross-line isolation, and QR parsing', () => {
  assert.deepEqual(parseOcrTsv(''), []);
  assert.equal(joinOcrWords([]), '');

  const crlfTsv = [
    'level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext',
    '4\t1\t1\t1\t1\t0\t0\t0\t400\t200\t-1\t',
    '5\t1\t1\t1\t1\t1\t10\t10\t0\t16\t95\tZeroW',
    '5\t1\t1\t1\t1\t2\t10\t10\t40\t16\t-1\tLowConf',
    '5\t1\t1\t1\t1\t3\t10\t10\t40\t16\t95\t   ',
    '5\t1\t1\t1\t1\t4\t10\t10\t40\t16\t95',
    '5\t1\t1\t1\t1\t5\t10\t10\t35\t16\t95\t(415)',
    '5\t1\t1\t1\t1\t6\t50\t10\t75\t16\t95\t555-0199',
    '5\t1\t1\t1\t2\t1\t10\t35\t50\t16\t94\tBearer',
    '5\t1\t1\t1\t3\t1\t10\t60\t180\t16\t94\tsk_live_9988776655443322',
    '5\t1\t2\t1\t1\t1\t10\t90\t20\t16\t92\t+1',
    '5\t1\t2\t1\t1\t2\t34\t90\t28\t16\t92\t415',
    '5\t1\t2\t1\t1\t3\t66\t90\t74\t16\t92\t555-0199',
    '5\t1\t2\t1\t2\t1\t380\t120\t50\t16\t93\t<ops@snipclip.dev>,',
    '5\t1\t2\t1\t3\t1\t10\t150\t110\t16\t91\t[192.168.1.55]',
    '5\t1\t2\t1\t4\t1\t10\t180\t190\t16\t91\tAPI_KEY=ghp_1234567890abcdef1234',
  ].join('\r\n');

  const words = parseOcrTsv(crlfTsv);
  assert.equal(words.length, 10);
  assert.ok(joinOcrWords(words).includes('(415) 555-0199\nBearer\nsk_live_9988776655443322\n+1 415 555-0199'));

  assert.equal(isSensitiveEmail('<ops@snipclip.dev>,'), true);
  assert.equal(isSensitiveEmail('@broken'), false);
  assert.equal(isSensitiveIpv4('[192.168.1.55]'), true);
  assert.equal(isSensitiveIpv4('256.0.0.1'), false);
  assert.equal(isSensitiveIpv4('1.2.3'), false);
  assert.equal(isSensitivePhone('2.1.0'), false);
  assert.equal(isSensitivePhone('1920x1080'), false);
  assert.equal(isSensitiveApiToken('API_KEY=ghp_1234567890abcdef1234'), true);
  assert.equal(isSensitiveApiToken('eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxMjM0In0.sig12345'), true);
  assert.equal(isSensitiveApiToken('AKIAIOSFODNN7EXAMPLE'), true);
  assert.equal(isSensitiveApiToken('AIzaSyDummyKey1234567890'), true);
  assert.equal(isSensitiveApiToken('short_tok'), false);

  const matches = findSensitiveOcrRegions(words, 400, 300);
  assert.equal(matches.length, 6);
  assert.equal(matches[0].kind, 'phone');
  assert.deepEqual(matches[0].bounds, { x: 10, y: 10, width: 115, height: 16 });
  /* Cross-line Bearer on line 2 and token on line 3 MUST NOT merge */
  assert.equal(matches[1].kind, 'token');
  assert.deepEqual(matches[1].bounds, { x: 10, y: 60, width: 180, height: 16 });
  assert.equal(matches[2].kind, 'phone');
  assert.deepEqual(matches[2].bounds, { x: 10, y: 90, width: 130, height: 16 });
  assert.equal(matches[3].kind, 'email');
  assert.deepEqual(matches[3].bounds, { x: 380, y: 120, width: 20, height: 16 });
  assert.equal(matches[4].kind, 'ipv4');
  assert.equal(matches[5].kind, 'token');

  const multiLineQr = parseQrPayload('  line1 \r\n\r\n  line2  \n');
  assert.deepEqual(multiLineQr, { found: true, payload: 'line1\nline2', isUrl: false });
  const upperHttpsQr = parseQrPayload('  HTTPS://github.com/ddastoor/SnipClip  ');
  assert.deepEqual(upperHttpsQr, {
    found: true,
    payload: 'HTTPS://github.com/ddastoor/SnipClip',
    isUrl: true,
  });
  const wifiQr = parseQrPayload('WIFI:T:WPA;S:Lab;;\n');
  assert.deepEqual(wifiQr, { found: true, payload: 'WIFI:T:WPA;S:Lab;;', isUrl: false });
});
