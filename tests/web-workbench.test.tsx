import React from 'react';
import { act, fireEvent, render, screen, waitFor, within } from '@testing-library/react';
import { describe, expect, it, vi } from 'vitest';
import App from '../src/App';
import releaseData from '../src/data/releaseInfo.json';
import { DebReleaseSection } from '../src/components/DebReleaseSection';
import { MAX_EDITOR_ZOOM } from '../src/components/SnipStudio';
import { DESKTOP_WIDTH, DESKTOP_HEIGHT, SIMULATED_WINDOWS } from '../src/utils/desktopScene';
import { LAUNCHER_WINDOW_HEIGHT, LAUNCHER_WINDOW_WIDTH } from '../src/utils/snipEngine';

const RELEASES_URL = 'https://github.com/ddastoor/SnipClip/releases';
const REPO_URL = 'https://github.com/ddastoor/SnipClip';

/** jsdom lays nothing out, so give the editor canvas a 1:1 on-screen box matching the image. */
function stubCanvasBox(canvas: HTMLElement, width: number, height: number): void {
  vi.spyOn(canvas, 'getBoundingClientRect').mockReturnValue({
    x: 0,
    y: 0,
    left: 0,
    top: 0,
    right: width,
    bottom: height,
    width,
    height,
    toJSON: () => ({}),
  });
}

function openSampleEditor(): HTMLElement {
  render(<App />);
  fireEvent.click(screen.getByRole('button', { name: 'Load sample window snip' }));
  return screen.getByTestId('snip-editor-canvas');
}

function setClipboard(value: Partial<Clipboard> | undefined): void {
  Object.defineProperty(window.navigator, 'clipboard', {
    configurable: true,
    value,
  });
}

describe('SnipStudio compact launcher (snip-launcher-window)', () => {
  it('opens as the compact 460x200 Windows 11 launcher frame with no image loaded', () => {
    render(<App />);
    const launcher = screen.getByTestId('snip-launcher-window');
    expect(LAUNCHER_WINDOW_WIDTH).toBe(460);
    expect(LAUNCHER_WINDOW_HEIGHT).toBe(200);
    expect(launcher.style.maxWidth).toBe('460px');
    expect(launcher.style.minHeight).toBe('200px');
    expect(within(launcher).getByText('460×200')).toBeTruthy();
    expect(screen.queryByTestId('snip-editor-window')).toBeNull();
    expect(screen.queryByTestId('capture-overlay-canvas')).toBeNull();
  });
});

describe('Capture overlay (capture-overlay-canvas)', () => {
  it('clicking + New opens the fullscreen capture overlay and Escape returns to the launcher', () => {
    render(<App />);
    fireEvent.click(screen.getByRole('button', { name: 'New' }));

    const overlay = screen.getByTestId('capture-overlay-canvas') as HTMLCanvasElement;
    expect(overlay.width).toBe(DESKTOP_WIDTH);
    expect(overlay.height).toBe(DESKTOP_HEIGHT);
    expect(screen.queryByTestId('snip-launcher-window')).toBeNull();

    fireEvent.keyDown(window, { key: 'Escape' });
    expect(screen.queryByTestId('capture-overlay-canvas')).toBeNull();
    expect(screen.getByTestId('snip-launcher-window')).toBeTruthy();
  });

  it('captures a rectangular drag inside the overlay into the editor', () => {
    render(<App />);
    fireEvent.click(screen.getByRole('button', { name: 'New' }));
    const overlay = screen.getByTestId('capture-overlay-canvas');
    stubCanvasBox(overlay, DESKTOP_WIDTH, DESKTOP_HEIGHT);

    fireEvent.pointerDown(overlay, { clientX: 100, clientY: 80, pointerId: 1 });
    fireEvent.pointerMove(overlay, { clientX: 340, clientY: 260, pointerId: 1 });
    fireEvent.pointerUp(overlay, { clientX: 340, clientY: 260, pointerId: 1 });

    const canvas = screen.getByTestId('snip-editor-canvas');
    expect(canvas.getAttribute('data-width')).toBe('240');
    expect(canvas.getAttribute('data-height')).toBe('180');
  });
});

describe('Annotation editor (snip-editor-window / snip-editor-canvas)', () => {
  it('loads the sample window snip and transitions from launcher to editor', () => {
    const canvas = openSampleEditor();
    const win = SIMULATED_WINDOWS[0];
    expect(screen.getByTestId('snip-editor-window')).toBeTruthy();
    expect(screen.queryByTestId('snip-launcher-window')).toBeNull();
    expect(canvas.getAttribute('data-width')).toBe(String(win.width));
    expect(canvas.getAttribute('data-height')).toBe(String(win.height));
    expect(canvas.getAttribute('data-annotations')).toBe('0');

    fireEvent.click(screen.getByRole('button', { name: 'Close snip' }));
    expect(screen.getByTestId('snip-launcher-window')).toBeTruthy();
  });

  it('drawing a pen stroke increments data-annotations and Undo reverts it', () => {
    const canvas = openSampleEditor();
    const win = SIMULATED_WINDOWS[0];
    stubCanvasBox(canvas, win.width, win.height);

    fireEvent.pointerDown(canvas, { clientX: 40, clientY: 40, pointerId: 1 });
    fireEvent.pointerMove(canvas, { clientX: 120, clientY: 90, pointerId: 1 });
    fireEvent.pointerMove(canvas, { clientX: 200, clientY: 140, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 200, clientY: 140, pointerId: 1 });
    expect(canvas.getAttribute('data-annotations')).toBe('1');

    fireEvent.click(screen.getByRole('button', { name: 'Arrow' }));
    fireEvent.pointerDown(canvas, { clientX: 300, clientY: 60, pointerId: 1 });
    fireEvent.pointerMove(canvas, { clientX: 420, clientY: 200, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 420, clientY: 200, pointerId: 1 });
    expect(canvas.getAttribute('data-annotations')).toBe('2');

    fireEvent.click(screen.getByRole('button', { name: 'Undo' }));
    expect(canvas.getAttribute('data-annotations')).toBe('1');
  });

  it('zooms up to 400% via the toolbar and supports Ctrl + Wheel zoom', () => {
    const canvas = openSampleEditor();
    const zoomLabel = screen.getByTestId('editor-zoom-level');
    const zoomIn = screen.getByRole('button', { name: 'Zoom in' }) as HTMLButtonElement;
    expect(MAX_EDITOR_ZOOM).toBe(4);
    expect(zoomLabel.textContent).toBe('100%');

    for (let i = 0; i < 20; i++) {
      fireEvent.click(zoomIn);
    }
    expect(zoomLabel.textContent).toBe('400%');
    expect(canvas.getAttribute('data-zoom')).toBe('4');
    expect(zoomIn.disabled).toBe(true);

    fireEvent.click(screen.getByRole('button', { name: 'Reset zoom to 100%' }));
    expect(zoomLabel.textContent).toBe('100%');

    fireEvent.wheel(canvas, { deltaY: -120, ctrlKey: true });
    expect(zoomLabel.textContent).toBe('125%');
    fireEvent.wheel(canvas, { deltaY: 120, ctrlKey: true });
    fireEvent.wheel(canvas, { deltaY: 120, ctrlKey: true });
    expect(zoomLabel.textContent).toBe('75%');

    // Plain wheel without Ctrl (and away from the hidden ruler) leaves zoom untouched
    fireEvent.wheel(canvas, { deltaY: -120 });
    expect(zoomLabel.textContent).toBe('75%');
  });

  it('rotates the visible ruler by ±5° when the wheel is scrolled over it', () => {
    const canvas = openSampleEditor();
    const win = SIMULATED_WINDOWS[0];
    stubCanvasBox(canvas, win.width, win.height);

    fireEvent.click(screen.getByRole('button', { name: 'Toggle Ruler' }));
    const angle = screen.getByLabelText('Angle') as HTMLInputElement;
    expect(angle.value).toBe('0');

    const centerX = Math.round(win.width / 2);
    const centerY = Math.round(win.height / 2);
    fireEvent.wheel(canvas, { deltaY: -100, clientX: centerX, clientY: centerY });
    expect(angle.value).toBe('5');
    fireEvent.wheel(canvas, { deltaY: -100, clientX: centerX, clientY: centerY });
    expect(angle.value).toBe('10');
    fireEvent.wheel(canvas, { deltaY: 100, clientX: centerX, clientY: centerY });
    expect(angle.value).toBe('5');

    // Wheel far outside the ruler body does not rotate it
    fireEvent.wheel(canvas, { deltaY: -100, clientX: 2, clientY: 2 });
    expect(angle.value).toBe('5');
  });

  it('exports PNG by default and JPEG after toggling the export format', () => {
    openSampleEditor();
    const win = SIMULATED_WINDOWS[0];
    const downloads: Array<{ name: string; href: string }> = [];
    vi.spyOn(HTMLAnchorElement.prototype, 'click').mockImplementation(function (
      this: HTMLAnchorElement
    ) {
      downloads.push({ name: this.download, href: this.href });
    });

    const saveButton = screen.getByTestId('save-snip-button');
    expect(saveButton.textContent).toContain('Save PNG');
    fireEvent.click(saveButton);
    expect(downloads[0].name).toBe(`snipclip-${releaseData.version}-${win.width}x${win.height}.png`);
    expect(downloads[0].href.startsWith('data:image/png')).toBe(true);

    fireEvent.click(screen.getByRole('button', { name: 'Export as JPEG' }));
    expect(screen.getByRole('button', { name: 'Export as JPEG' }).getAttribute('aria-pressed')).toBe(
      'true'
    );
    expect(saveButton.textContent).toContain('Save JPEG');
    fireEvent.click(saveButton);
    expect(downloads[1].name).toBe(`snipclip-${releaseData.version}-${win.width}x${win.height}.jpg`);
    expect(downloads[1].href.startsWith('data:image/jpeg')).toBe(true);

    fireEvent.click(screen.getByRole('button', { name: 'Export as PNG' }));
    expect(saveButton.textContent).toContain('Save PNG');
  });

  it('never shows a false "Copied" state when the Clipboard API is unavailable', async () => {
    setClipboard(undefined);
    try {
      openSampleEditor();
      const copyButton = screen.getByTestId('copy-snip-button');
      await act(async () => {
        fireEvent.click(copyButton);
      });
      expect(await screen.findByText(/Clipboard image copy is blocked/)).toBeTruthy();
      expect(copyButton.textContent).toBe('Copy');
    } finally {
      setClipboard(undefined);
    }
  });

  it('shows "Copied" only after navigator.clipboard.write actually succeeds', async () => {
    const write = vi.fn<(items: ClipboardItem[]) => Promise<void>>().mockResolvedValue(undefined);
    class FakeClipboardItem {
      constructor(public readonly items: Record<string, Blob>) {}
    }
    vi.stubGlobal('ClipboardItem', FakeClipboardItem);
    setClipboard({ write });
    try {
      openSampleEditor();
      const copyButton = screen.getByTestId('copy-snip-button');
      await act(async () => {
        fireEvent.click(copyButton);
      });
      await waitFor(() => expect(copyButton.textContent).toBe('Copied'));
      expect(write).toHaveBeenCalledTimes(1);
      expect(screen.getByText(/^Copied PNG \(/)).toBeTruthy();
    } finally {
      setClipboard(undefined);
    }
  });

  it('leaves Crop mode when a new snip replaces the image', () => {
    openSampleEditor();
    fireEvent.click(screen.getByRole('button', { name: 'Crop' }));
    expect(screen.getByRole('button', { name: 'Apply Crop' })).toBeTruthy();
    expect(screen.getByRole('button', { name: 'Crop' }).getAttribute('aria-pressed')).toBe('true');

    // Start a new Window snip from the editor and capture a different window
    fireEvent.click(screen.getByRole('button', { name: 'New' }));
    fireEvent.click(screen.getByRole('button', { name: 'Window' }));
    const target = SIMULATED_WINDOWS[1];
    fireEvent.click(screen.getAllByRole('button', { name: /^Capture Window:/ })[1]);

    const canvas = screen.getByTestId('snip-editor-canvas');
    expect(canvas.getAttribute('data-width')).toBe(String(target.width));
    expect(screen.queryByRole('button', { name: 'Apply Crop' })).toBeNull();
    expect(screen.getByRole('button', { name: 'Crop' }).getAttribute('aria-pressed')).toBe('false');
    expect(screen.getByRole('button', { name: 'Pen' }).getAttribute('aria-pressed')).toBe('true');
  });
});

describe('Display detection telemetry (detected-* hooks)', () => {
  it('updates protocol, source, capture, and clipboard drivers live when switching presets', () => {
    render(<App />);
    const protocol = screen.getByTestId('detected-protocol-value');
    const source = screen.getByTestId('detected-source-value');
    const capture = screen.getByTestId('detected-capture-driver');
    const clipboard = screen.getByTestId('detected-clipboard-driver');

    // Default: Debian 12 GNOME (Wayland)
    expect(protocol.textContent).toBe('WAYLAND');
    expect(source.textContent).toBe('XDG_SESSION_TYPE=wayland');
    expect(capture.textContent).toBe('xdg-desktop-portal (GDBus Screenshot)');
    expect(clipboard.textContent).toBe('wl-copy + GtkClipboard');

    fireEvent.click(screen.getByRole('button', { name: 'KDE Plasma 6 (Wayland)' }));
    expect(capture.textContent).toBe('xdg-desktop-portal (GDBus Screenshot)');
    expect(
      screen.getByRole('button', { name: 'KDE Plasma 6 (Wayland)' }).getAttribute('aria-pressed')
    ).toBe('true');

    fireEvent.click(screen.getByRole('button', { name: 'Sway / Hyprland (Wayland)' }));
    expect(protocol.textContent).toBe('WAYLAND');
    expect(capture.textContent).toBe('grim (wlroots Screencopy)');
    expect(clipboard.textContent).toBe('wl-copy + GtkClipboard');

    fireEvent.click(screen.getByRole('button', { name: 'Debian XFCE / Cinnamon (X11)' }));
    expect(protocol.textContent).toBe('X11');
    expect(source.textContent).toBe('XDG_SESSION_TYPE=x11');
    expect(capture.textContent).toBe('GTK3 / GdkPixbuf Root Grab (gdk_pixbuf_get_from_window)');
    expect(clipboard.textContent).toBe('xclip + GtkClipboard');

    fireEvent.click(screen.getByRole('button', { name: 'i3wm Minimal Xorg (X11)' }));
    expect(protocol.textContent).toBe('X11');
    expect(source.textContent).toBe('DISPLAY=:0');
    expect(clipboard.textContent).toBe('xclip + GtkClipboard');

    // Unticking xclip falls back to GtkClipboard (xsel is never claimed for PNG images)
    fireEvent.click(screen.getByRole('checkbox', { name: 'xclip' }));
    expect(clipboard.textContent).toBe('GtkClipboard');
  });

  it('prefers spectacle over gnome-screenshot once portal and grim are unavailable', () => {
    render(<App />);
    const capture = screen.getByTestId('detected-capture-driver');
    fireEvent.click(screen.getByRole('button', { name: 'KDE Plasma 6 (Wayland)' }));
    fireEvent.click(screen.getByRole('checkbox', { name: 'gnome-screenshot' }));
    fireEvent.click(screen.getByRole('checkbox', { name: 'xdg-desktop-portal' }));
    expect(capture.textContent).toBe('spectacle (KDE)');

    fireEvent.click(screen.getByRole('checkbox', { name: 'spectacle' }));
    expect(capture.textContent).toBe('gnome-screenshot');

    fireEvent.click(screen.getByRole('checkbox', { name: 'gnome-screenshot' }));
    expect(capture.textContent).toBe('gdk_pixbuf_get_from_window (XWayland fallback)');
  });
});

describe('Debian release section (synced-deb-filename)', () => {
  it('updates the synced .deb filename preview when the release tag changes', () => {
    render(<DebReleaseSection release={releaseData} />);
    const filename = screen.getByTestId('synced-deb-filename');
    expect(filename.textContent).toBe(releaseData.debFilename);

    const tagInput = screen.getByLabelText('GitHub Release Tag');
    fireEvent.change(tagInput, { target: { value: 'v3.4.5' } });
    expect(screen.getByTestId('synced-deb-filename').textContent).toBe('snipclip_3.4.5_amd64.deb');

    fireEvent.change(tagInput, { target: { value: '2.2.0-rc1' } });
    expect(screen.getByTestId('synced-deb-filename').textContent).toBe(
      'snipclip_2.2.0-rc1_amd64.deb'
    );

    fireEvent.change(tagInput, { target: { value: 'not-a-version' } });
    expect(screen.queryByTestId('synced-deb-filename')).toBeNull();
    expect(screen.getByRole('alert').textContent).toMatch(/Debian semantic format/);
  });

  it('links outbound to the GitHub releases page in the section, header, and footer', () => {
    render(<App />);
    const sectionLink = screen.getByTestId('github-releases-link');
    expect(sectionLink.getAttribute('href')).toBe(RELEASES_URL);
    expect(sectionLink.getAttribute('target')).toBe('_blank');
    expect(sectionLink.getAttribute('rel')).toBe('noopener noreferrer');

    const links = screen.getAllByRole('link');
    const releaseLinks = links.filter((a) => a.getAttribute('href') === RELEASES_URL);
    expect(releaseLinks.length).toBeGreaterThanOrEqual(3);
    for (const a of releaseLinks) {
      expect(a.getAttribute('rel')).toBe('noopener noreferrer');
    }
    expect(screen.getByRole('link', { name: 'SnipClip GitHub releases' })).toBeTruthy();
    expect(links.some((a) => a.getAttribute('href') === REPO_URL)).toBe(true);
  });

  it('renders the real control metadata, workflow YAML, and all 16 packaged files', () => {
    render(<DebReleaseSection release={releaseData} />);
    const pre = () => document.querySelector('pre code')?.textContent ?? '';

    expect(pre()).toContain('Maintainer: Darayus Dastoor <ddastoor@users.noreply.github.com>');
    expect(pre()).toContain('Homepage: https://github.com/ddastoor/SnipClip');
    expect(pre()).not.toContain('snipclip.org');

    fireEvent.click(screen.getByRole('tab', { name: 'release-deb.yml' }));
    expect(pre()).toContain('name: Build and Release Debian (.deb) Package');
    expect(pre()).toContain('debian:bookworm');

    fireEvent.click(screen.getByRole('tab', { name: '.deb File Tree' }));
    const files = pre()
      .split('\n')
      .map((line) => line.trim().split(/\s+/)[0])
      .filter((p) => p.startsWith('/usr/'));
    expect(files).toHaveLength(16);
    expect(files).toContain('/usr/share/snipclip/snipclip.png');
    expect(files).toContain('/usr/bin/snipclip');
  });

  it('surfaces an honest fallback instead of "Copied" when clipboard writes are blocked', async () => {
    const writeText = vi
      .fn<(text: string) => Promise<void>>()
      .mockRejectedValue(new DOMException('denied', 'NotAllowedError'));
    setClipboard({ writeText });
    try {
      render(<DebReleaseSection release={releaseData} />);
      await act(async () => {
        fireEvent.click(screen.getByRole('button', { name: 'Copy apt install command' }));
      });
      expect(writeText).toHaveBeenCalledWith(`sudo apt install ./${releaseData.debFilename}`);
      const status = await screen.findByTestId('copy-fallback-status');
      expect(status.textContent).toMatch(/copy it manually/);
    } finally {
      setClipboard(undefined);
    }
  });

  it('clears the fallback message and confirms the copy when writeText succeeds', async () => {
    const writeText = vi.fn<(text: string) => Promise<void>>().mockResolvedValue(undefined);
    setClipboard({ writeText });
    try {
      render(<DebReleaseSection release={releaseData} />);
      await act(async () => {
        fireEvent.click(screen.getByRole('button', { name: 'Copy verification command' }));
      });
      expect(writeText).toHaveBeenCalledWith('snipclip --version && sha256sum -c SHA256SUMS');
      expect(screen.queryByTestId('copy-fallback-status')).toBeNull();
    } finally {
      setClipboard(undefined);
    }
  });
});

describe('Features 1-8 Web Workbench controls', () => {
  it('places Text callouts and auto-incrementing Step badges with Undo support', () => {
    const canvas = openSampleEditor();
    const win = SIMULATED_WINDOWS[0];
    stubCanvasBox(canvas, win.width, win.height);

    fireEvent.click(screen.getByTestId('tool-step-button'));
    fireEvent.pointerDown(canvas, { clientX: 60, clientY: 60, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 60, clientY: 60, pointerId: 1 });
    expect(canvas.getAttribute('data-annotations')).toBe('1');

    fireEvent.pointerDown(canvas, { clientX: 120, clientY: 90, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 120, clientY: 90, pointerId: 1 });
    expect(canvas.getAttribute('data-annotations')).toBe('2');

    fireEvent.click(screen.getByTestId('tool-text-button'));
    fireEvent.pointerDown(canvas, { clientX: 180, clientY: 140, pointerId: 1 });
    expect(screen.getByTestId('text-callout-popover')).toBeTruthy();

    fireEvent.change(screen.getByTestId('text-callout-input'), {
      target: { value: 'Verify package' },
    });
    fireEvent.click(screen.getByTestId('text-callout-submit'));
    expect(screen.queryByTestId('text-callout-popover')).toBeNull();
    expect(canvas.getAttribute('data-annotations')).toBe('3');

    fireEvent.click(screen.getByRole('button', { name: 'Undo' }));
    expect(canvas.getAttribute('data-annotations')).toBe('2');
  });

  it('extracts OCR text and auto-redacts sensitive items with honest clipboard fallback', async () => {
    setClipboard(undefined);
    const canvas = openSampleEditor();
    expect(canvas.getAttribute('data-annotations')).toBe('0');

    fireEvent.click(screen.getByTestId('text-actions-toggle'));
    expect(screen.getByTestId('text-actions-menu')).toBeTruthy();

    await act(async () => {
      fireEvent.click(screen.getByTestId('ocr-copy-all-button'));
    });
    expect(screen.getByTestId('ocr-fallback-status').textContent).toMatch(/Clipboard blocked/);

    fireEvent.click(screen.getByTestId('ocr-auto-redact-button'));
    expect(Number(canvas.getAttribute('data-annotations'))).toBeGreaterThanOrEqual(3);
    expect(screen.getByTestId('ocr-fallback-status').textContent).toMatch(/Redacted/);
  });

  it('shows 8x pixel loupe HUD in capture overlay and handles C hex copy and Escape', async () => {
    const writeText = vi.fn<(text: string) => Promise<void>>().mockResolvedValue(undefined);
    setClipboard({ writeText });
    try {
      render(<App />);
      fireEvent.click(screen.getByRole('button', { name: 'New' }));

      const overlay = screen.getByTestId('capture-overlay-canvas');
      stubCanvasBox(overlay, DESKTOP_WIDTH, DESKTOP_HEIGHT);
      expect(screen.getByTestId('capture-loupe-hud')).toBeTruthy();
      expect(screen.getByTestId('capture-loupe-canvas')).toBeTruthy();

      fireEvent.pointerMove(overlay, { clientX: 250, clientY: 180, pointerId: 1 });
      expect(screen.getByTestId('capture-loupe-coords').textContent).toBe('(250, 180)');
      expect(screen.getByTestId('capture-loupe-hex').textContent).toMatch(/#[0-9A-F]{6}/);

      await act(async () => {
        fireEvent.keyDown(window, { key: 'c' });
      });
      expect(writeText).toHaveBeenCalledTimes(1);
      expect(screen.getByTestId('capture-loupe-status').textContent).toMatch(/Copied #/);

      fireEvent.keyDown(window, { key: 'Escape' });
      expect(screen.queryByTestId('capture-overlay-canvas')).toBeNull();
    } finally {
      setClipboard(undefined);
    }
  });

  it('pins floating reference card via button or Ctrl+P and adjusts zoom and opacity', () => {
    openSampleEditor();
    fireEvent.click(screen.getByTestId('pin-snip-button'));
    const card = screen.getByTestId('pinned-reference-card');
    expect(card).toBeTruthy();
    expect(screen.getByTestId('pinned-card-drag-handle')).toBeTruthy();

    const initialZoom = screen.getByTestId('pinned-card-zoom').textContent;
    fireEvent.click(screen.getByTestId('pinned-card-zoom-in'));
    expect(screen.getByTestId('pinned-card-zoom').textContent).not.toBe(initialZoom);

    fireEvent.change(screen.getByTestId('pinned-card-opacity'), { target: { value: '60' } });
    expect(screen.getByTestId('pinned-card-opacity-value').textContent).toBe('60%');

    fireEvent.click(screen.getByTestId('pinned-card-close'));
    expect(screen.queryByTestId('pinned-reference-card')).toBeNull();

    fireEvent.keyDown(window, { key: 'p', ctrlKey: true });
    expect(screen.getByTestId('pinned-reference-card')).toBeTruthy();
  });

  it('applies non-destructive Beautify frame and scans QR payload from Package Manifest window', async () => {
    setClipboard(undefined);
    render(<App />);
    // Open capture overlay, switch to Window mode, and capture winNotes (3rd window with QR code)
    fireEvent.click(screen.getByRole('button', { name: 'New' }));
    fireEvent.click(screen.getByRole('button', { name: 'Window' }));
    fireEvent.click(screen.getAllByRole('button', { name: /^Capture Window:/ })[2]);

    const canvas = screen.getByTestId('snip-editor-canvas') as HTMLCanvasElement;
    const baseW = Number(canvas.getAttribute('data-width'));
    expect(canvas.getAttribute('data-beautify')).toBe('false');

    fireEvent.click(screen.getByTestId('beautify-toggle-button'));
    expect(canvas.getAttribute('data-beautify')).toBe('true');
    fireEvent.change(screen.getByTestId('beautify-style-select'), { target: { value: 'sunset' } });
    fireEvent.change(screen.getByTestId('beautify-padding-range'), { target: { value: '48' } });
    expect(canvas.width).toBe(baseW + 96);

    fireEvent.click(screen.getByTestId('scan-qr-button'));
    expect(screen.getByTestId('qr-scan-result')).toBeTruthy();
    expect(screen.getByTestId('qr-decoded-text').textContent).toContain('github.com/ddastoor/SnipClip');

    await act(async () => {
      fireEvent.click(screen.getByTestId('qr-copy-button'));
    });
    expect(screen.getByTestId('qr-copy-fallback').textContent).toMatch(/Clipboard blocked/);
  });

  it('toggles XDG autostart, StatusNotifierItem tray menu, and Snip/Record launcher workflow', async () => {
    vi.spyOn(HTMLAnchorElement.prototype, 'click').mockImplementation(() => undefined);
    render(<App />);

    // 1. Open settings popover for Autostart + Tray
    fireEvent.click(screen.getByRole('button', { name: 'Capture shortcut settings' }));
    const autostart = screen.getByTestId('autostart-toggle') as HTMLInputElement;
    expect(autostart.checked).toBe(false);
    fireEvent.click(autostart);
    expect(autostart.checked).toBe(true);
    expect(screen.getByTestId('autostart-desktop-path').textContent).toContain(
      'Exec=snipclip --background'
    );

    fireEvent.click(screen.getByTestId('tray-indicator-toggle'));
    fireEvent.click(screen.getByTestId('tray-indicator-pill'));
    expect(screen.getByTestId('tray-indicator-menu')).toBeTruthy();
    fireEvent.click(screen.getByTestId('tray-action-new-snip'));
    expect(screen.getByTestId('capture-overlay-canvas')).toBeTruthy();
    fireEvent.keyDown(window, { key: 'Escape' });

    // 2. Switch launcher to Record mode and run Start -> Stop & Save
    fireEvent.click(screen.getByTestId('mode-toggle-record'));
    fireEvent.change(screen.getByTestId('record-format-select'), { target: { value: 'webm' } });
    fireEvent.click(screen.getByTestId('start-record-button'));
    expect(screen.getByTestId('recording-timer').textContent).toBe('00:00');

    await act(async () => {
      fireEvent.click(screen.getByTestId('stop-record-button'));
    });
    expect(screen.queryByTestId('recording-timer')).toBeNull();
    fireEvent.click(screen.getByTestId('mode-toggle-snip'));
    expect(screen.getByRole('button', { name: 'New' })).toBeTruthy();
  });
});

describe('Features 1-8 edge cases, undo/eraser consistency, and 14-hook non-regression', () => {
  it('maintains Step badge renumbering across Eraser/Undo/Redo and supports Text cancel, Enter, and Escape', () => {
    const canvas = openSampleEditor();
    const win = SIMULATED_WINDOWS[0];
    stubCanvasBox(canvas, win.width, win.height);

    fireEvent.click(screen.getByTestId('tool-step-button'));
    fireEvent.pointerDown(canvas, { clientX: 60, clientY: 60, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 60, clientY: 60, pointerId: 1 });
    fireEvent.pointerDown(canvas, { clientX: 120, clientY: 60, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 120, clientY: 60, pointerId: 1 });
    fireEvent.pointerDown(canvas, { clientX: 180, clientY: 60, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 180, clientY: 60, pointerId: 1 });
    expect(canvas.getAttribute('data-annotations')).toBe('3');
    expect(screen.getByText('Placed step badge #3.')).toBeTruthy();

    // Erase step 1 -> remaining steps renumber to 1, 2 so the next step placed is #3
    fireEvent.click(screen.getByRole('button', { name: 'Eraser' }));
    fireEvent.pointerDown(canvas, { clientX: 60, clientY: 60, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 60, clientY: 60, pointerId: 1 });
    expect(canvas.getAttribute('data-annotations')).toBe('2');

    fireEvent.click(screen.getByTestId('tool-step-button'));
    fireEvent.pointerDown(canvas, { clientX: 240, clientY: 60, pointerId: 1 });
    fireEvent.pointerUp(canvas, { clientX: 240, clientY: 60, pointerId: 1 });
    expect(canvas.getAttribute('data-annotations')).toBe('3');
    expect(screen.getByText('Placed step badge #3.')).toBeTruthy();

    fireEvent.click(screen.getByRole('button', { name: 'Undo' }));
    expect(canvas.getAttribute('data-annotations')).toBe('2');
    fireEvent.click(screen.getByRole('button', { name: 'Redo' }));
    expect(canvas.getAttribute('data-annotations')).toBe('3');

    // Text tool: cancel, Enter submit, and Escape dismiss
    fireEvent.click(screen.getByTestId('tool-text-button'));
    fireEvent.pointerDown(canvas, { clientX: 200, clientY: 140, pointerId: 1 });
    expect(screen.getByTestId('text-callout-popover')).toBeTruthy();
    fireEvent.click(screen.getByTestId('text-callout-cancel'));
    expect(screen.queryByTestId('text-callout-popover')).toBeNull();
    expect(canvas.getAttribute('data-annotations')).toBe('3');

    fireEvent.pointerDown(canvas, { clientX: 200, clientY: 140, pointerId: 1 });
    const input = screen.getByTestId('text-callout-input');
    fireEvent.change(input, { target: { value: 'Release v2' } });
    fireEvent.keyDown(input, { key: 'Enter' });
    expect(screen.queryByTestId('text-callout-popover')).toBeNull();
    expect(canvas.getAttribute('data-annotations')).toBe('4');

    fireEvent.pointerDown(canvas, { clientX: 220, clientY: 180, pointerId: 1 });
    fireEvent.keyDown(screen.getByTestId('text-callout-input'), { key: 'Escape' });
    expect(screen.queryByTestId('text-callout-popover')).toBeNull();
    expect(canvas.getAttribute('data-annotations')).toBe('4');
  });

  it('copies OCR text on clipboard success, supports Undo/Redo on Auto-Redact, and handles textless snips', async () => {
    const writeText = vi.fn<(text: string) => Promise<void>>().mockResolvedValue(undefined);
    setClipboard({ writeText });
    try {
      const canvas = openSampleEditor();
      fireEvent.click(screen.getByTestId('text-actions-toggle'));
      await act(async () => {
        fireEvent.click(screen.getByTestId('ocr-copy-all-button'));
      });
      expect(writeText).toHaveBeenCalledTimes(1);
      const copied = writeText.mock.calls[0][0];
      expect(copied).toContain('secops@snipclip.dev');
      expect(copied).toContain('sk_live_9876543210abcdef');
      expect(copied).toContain('10.24.8.14');
      expect(screen.getByTestId('ocr-fallback-status').textContent).toMatch(/Copied \d+ chars of text\./);

      fireEvent.click(screen.getByTestId('ocr-auto-redact-button'));
      const redactedCount = Number(canvas.getAttribute('data-annotations'));
      expect(redactedCount).toBeGreaterThanOrEqual(3);
      fireEvent.click(screen.getByRole('button', { name: 'Undo' }));
      expect(canvas.getAttribute('data-annotations')).toBe('0');
      fireEvent.click(screen.getByRole('button', { name: 'Redo' }));
      expect(Number(canvas.getAttribute('data-annotations'))).toBe(redactedCount);

      // Capture an empty top-left wallpaper region (0,0 -> 40,40) with zero OCR text
      fireEvent.click(screen.getByRole('button', { name: 'New' }));
      const overlay = screen.getByTestId('capture-overlay-canvas');
      stubCanvasBox(overlay, DESKTOP_WIDTH, DESKTOP_HEIGHT);
      fireEvent.pointerDown(overlay, { clientX: 0, clientY: 0, pointerId: 1 });
      fireEvent.pointerMove(overlay, { clientX: 40, clientY: 40, pointerId: 1 });
      fireEvent.pointerUp(overlay, { clientX: 40, clientY: 40, pointerId: 1 });

      fireEvent.click(screen.getByTestId('text-actions-toggle'));
      await act(async () => {
        fireEvent.click(screen.getByTestId('ocr-copy-all-button'));
      });
      expect(screen.getByTestId('ocr-fallback-status').textContent).toBe(
        'No readable text detected in this snip.'
      );
      fireEvent.click(screen.getByTestId('ocr-auto-redact-button'));
      expect(screen.getByTestId('ocr-fallback-status').textContent).toBe(
        'No sensitive emails, phones, IPs, or tokens detected.'
      );
    } finally {
      setClipboard(undefined);
    }
  });

  it('updates 8x loupe live dimensions, flips near edges, falls back cleanly on C, and cancels on right-click', async () => {
    setClipboard(undefined);
    render(<App />);
    fireEvent.click(screen.getByRole('button', { name: 'New' }));
    const overlay = screen.getByTestId('capture-overlay-canvas');
    stubCanvasBox(overlay, DESKTOP_WIDTH, DESKTOP_HEIGHT);

    fireEvent.pointerDown(overlay, { clientX: 100, clientY: 80, pointerId: 1 });
    fireEvent.pointerMove(overlay, { clientX: 260, clientY: 180, pointerId: 1 });
    expect(screen.getByTestId('capture-loupe-dims').textContent).toBe('160 × 100 px');

    // Near bottom-right corner: loupe flips left & up so it stays inside [0..100%]
    fireEvent.pointerMove(overlay, { clientX: 1100, clientY: 600, pointerId: 1 });
    expect(screen.getByTestId('capture-loupe-coords').textContent).toBe('(1100, 600)');
    const hud = screen.getByTestId('capture-loupe-hud');
    expect(parseFloat(hud.style.left)).toBeLessThan(90);
    expect(parseFloat(hud.style.top)).toBeLessThan(90);

    await act(async () => {
      fireEvent.keyDown(window, { key: 'c' });
    });
    expect(screen.getByTestId('capture-loupe-status').textContent).toMatch(/Clipboard blocked — color #/);

    fireEvent.contextMenu(overlay);
    expect(screen.queryByTestId('capture-overlay-canvas')).toBeNull();
    expect(screen.getByTestId('snip-launcher-window')).toBeTruthy();
  });

  it('supports Pinned card drag, zoom-out, wheel zoom, Alt+Wheel opacity, Copy, and Escape dismissal', async () => {
    const write = vi.fn<(items: ClipboardItem[]) => Promise<void>>().mockResolvedValue(undefined);
    class FakeClipboardItem {
      constructor(public readonly items: Record<string, Blob>) {}
    }
    vi.stubGlobal('ClipboardItem', FakeClipboardItem);
    setClipboard({ write });
    try {
      openSampleEditor();
      fireEvent.keyDown(window, { key: 'p', ctrlKey: true });
      const card = screen.getByTestId('pinned-reference-card');
      expect(card.style.left).toBe('24px');
      expect(card.style.top).toBe('88px');

      const handle = screen.getByTestId('pinned-card-drag-handle');
      fireEvent.pointerDown(handle, { clientX: 10, clientY: 10, pointerId: 1 });
      fireEvent.pointerMove(handle, { clientX: 50, clientY: 40, pointerId: 1 });
      fireEvent.pointerUp(handle, { clientX: 50, clientY: 40, pointerId: 1 });
      expect(card.style.left).toBe('64px');
      expect(card.style.top).toBe('118px');

      fireEvent.click(screen.getByTestId('pinned-card-zoom-out'));
      expect(screen.getByTestId('pinned-card-zoom').textContent).toBe('50%');
      fireEvent.wheel(card, { deltaY: -100 });
      expect(screen.getByTestId('pinned-card-zoom').textContent).toBe('75%');
      fireEvent.wheel(card, { deltaY: 100, altKey: true });
      expect(screen.getByTestId('pinned-card-opacity-value').textContent).toBe('90%');

      await act(async () => {
        fireEvent.click(screen.getByTestId('pinned-card-copy'));
      });
      await waitFor(() => expect(write).toHaveBeenCalledTimes(1));

      fireEvent.keyDown(window, { key: 'Escape' });
      expect(screen.queryByTestId('pinned-reference-card')).toBeNull();
      expect(screen.getByTestId('snip-editor-window')).toBeTruthy();
    } finally {
      setClipboard(undefined);
    }
  });

  it('keeps Beautify non-destructive across toggle, PNG export, and Crop, and handles QR empty & copy states', async () => {
    const downloads: Array<{ name: string; href: string }> = [];
    vi.spyOn(HTMLAnchorElement.prototype, 'click').mockImplementation(function (
      this: HTMLAnchorElement
    ) {
      downloads.push({ name: this.download, href: this.href });
    });

    const canvas = openSampleEditor() as HTMLCanvasElement;
    const win = SIMULATED_WINDOWS[0];

    // No QR code in sample window SIMULATED_WINDOWS[0]
    fireEvent.click(screen.getByTestId('scan-qr-button'));
    expect(screen.getByTestId('qr-decoded-text').textContent).toBe(
      'No QR code detected in the current snip.'
    );
    expect(screen.queryByTestId('qr-copy-button')).toBeNull();

    // Beautify ON -> export dims expand, base data-width stays 590, toggle OFF restores exact canvas.width
    fireEvent.click(screen.getByTestId('beautify-toggle-button'));
    fireEvent.change(screen.getByTestId('beautify-padding-range'), { target: { value: '48' } });
    expect(canvas.getAttribute('data-width')).toBe(String(win.width));
    expect(canvas.width).toBe(win.width + 96);

    fireEvent.click(screen.getByTestId('save-snip-button'));
    expect(downloads[0].name).toBe(
      `snipclip-${releaseData.version}-${win.width + 96}x${win.height + 96}.png`
    );

    fireEvent.click(screen.getByTestId('beautify-toggle-button'));
    expect(canvas.getAttribute('data-beautify')).toBe('false');
    expect(canvas.width).toBe(win.width);

    // Crop while Beautify is ON remains uncorrupted
    fireEvent.click(screen.getByTestId('beautify-toggle-button'));
    fireEvent.click(screen.getByRole('button', { name: 'Crop' }));
    fireEvent.click(screen.getByRole('button', { name: 'Apply Crop' }));
    const croppedW = Number(canvas.getAttribute('data-width'));
    expect(croppedW).toBeGreaterThan(0);
    expect(croppedW).toBeLessThan(win.width);
    fireEvent.click(screen.getByTestId('beautify-toggle-button'));
    expect(canvas.width).toBe(croppedW);

    // Capture winNotes (with QR) and verify clipboard copy success
    const writeText = vi.fn<(text: string) => Promise<void>>().mockResolvedValue(undefined);
    setClipboard({ writeText });
    try {
      fireEvent.click(screen.getByRole('button', { name: 'New' }));
      fireEvent.click(screen.getByRole('button', { name: 'Window' }));
      fireEvent.click(screen.getAllByRole('button', { name: /^Capture Window:/ })[2]);
      fireEvent.click(screen.getByTestId('scan-qr-button'));
      await act(async () => {
        fireEvent.click(screen.getByTestId('qr-copy-button'));
      });
      expect(writeText).toHaveBeenCalledWith(
        `https://github.com/ddastoor/SnipClip/releases/tag/v${releaseData.version}`
      );
      expect(screen.getByTestId('qr-copy-fallback').textContent).toBe('Copied QR payload.');
    } finally {
      setClipboard(undefined);
    }
  });

  it('keeps 460x200 launcher in Record mode (.mp4/.gif + timer), toggles autostart off, and exercises SNI Open/Quit', async () => {
    const downloads: Array<{ name: string; href: string }> = [];
    vi.spyOn(HTMLAnchorElement.prototype, 'click').mockImplementation(function (
      this: HTMLAnchorElement
    ) {
      downloads.push({ name: this.download, href: this.href });
    });

    render(<App />);
    const launcher = screen.getByTestId('snip-launcher-window');
    fireEvent.click(screen.getByTestId('mode-toggle-record'));
    expect(launcher.style.maxWidth).toBe('460px');
    expect(launcher.style.minHeight).toBe('200px');

    fireEvent.change(screen.getByTestId('record-format-select'), { target: { value: 'mp4' } });
    vi.useFakeTimers();
    try {
      fireEvent.click(screen.getByTestId('start-record-button'));
      expect(screen.getByTestId('recording-timer').textContent).toBe('00:00');
      act(() => {
        vi.advanceTimersByTime(1000);
      });
      expect(screen.getByTestId('recording-timer').textContent).toBe('00:01');
    } finally {
      vi.useRealTimers();
    }
    await act(async () => {
      fireEvent.click(screen.getByTestId('stop-record-button'));
    });
    expect(downloads[0].name).toBe(`snipclip-recording-${releaseData.version}.mp4`);

    fireEvent.change(screen.getByTestId('record-format-select'), { target: { value: 'gif' } });
    fireEvent.click(screen.getByTestId('start-record-button'));
    await act(async () => {
      fireEvent.click(screen.getByTestId('stop-record-button'));
    });
    expect(downloads[1].name).toBe(`snipclip-recording-${releaseData.version}.gif`);

    // Autostart enable -> disable + Tray Open Window -> Quit SnipClip
    fireEvent.click(screen.getByRole('button', { name: 'Capture shortcut settings' }));
    const autostart = screen.getByTestId('autostart-toggle') as HTMLInputElement;
    fireEvent.click(autostart);
    expect(autostart.checked).toBe(true);
    fireEvent.click(autostart);
    expect(autostart.checked).toBe(false);
    expect(screen.getByTestId('autostart-desktop-path').textContent).toContain('(disabled)');

    fireEvent.click(screen.getByTestId('tray-indicator-toggle'));
    fireEvent.click(screen.getByRole('button', { name: 'Load sample window snip' }));
    expect(screen.getByTestId('snip-editor-window')).toBeTruthy();

    fireEvent.click(screen.getByTestId('tray-indicator-pill'));
    fireEvent.click(screen.getByTestId('tray-action-open-window'));
    expect(screen.queryByTestId('tray-indicator-menu')).toBeNull();
    expect(screen.getByTestId('snip-editor-window')).toBeTruthy();

    fireEvent.click(screen.getByTestId('tray-indicator-pill'));
    fireEvent.click(screen.getByTestId('tray-action-quit'));
    expect(screen.queryByTestId('tray-indicator-pill')).toBeNull();
    expect(screen.getByTestId('snip-launcher-window')).toBeTruthy();
  });

  it('preserves all 14 baseline data-testid hooks across Launcher, Overlay, Editor, Display Panel, and Release Section', async () => {
    setClipboard(undefined);
    render(<App />);

    // 1. Launcher + DisplayDetectionPanel + DebReleaseSection hooks
    expect(screen.getByTestId('snip-launcher-window')).toBeTruthy();
    expect(screen.getByTestId('detected-protocol-value')).toBeTruthy();
    expect(screen.getByTestId('detected-source-value')).toBeTruthy();
    expect(screen.getByTestId('detected-capture-driver')).toBeTruthy();
    expect(screen.getByTestId('detected-clipboard-driver')).toBeTruthy();
    expect(screen.getByTestId('github-releases-link')).toBeTruthy();
    expect(screen.getByTestId('synced-deb-filename').textContent).toBe(releaseData.debFilename);

    await act(async () => {
      fireEvent.click(screen.getByRole('button', { name: 'Copy apt install command' }));
    });
    expect(screen.getByTestId('copy-fallback-status')).toBeTruthy();

    // 2. Capture overlay hook
    fireEvent.click(screen.getByRole('button', { name: 'New' }));
    expect(screen.getByTestId('capture-overlay-canvas')).toBeTruthy();
    fireEvent.keyDown(window, { key: 'Escape' });

    // 3. Editor hooks
    fireEvent.click(screen.getByRole('button', { name: 'Load sample window snip' }));
    expect(screen.getByTestId('snip-editor-window')).toBeTruthy();
    expect(screen.getByTestId('snip-editor-canvas')).toBeTruthy();
    expect(screen.getByTestId('copy-snip-button')).toBeTruthy();
    expect(screen.getByTestId('save-snip-button')).toBeTruthy();
    expect(screen.getByTestId('editor-zoom-level').textContent).toBe('100%');
  });
});
