import React, { useEffect, useMemo, useRef, useState } from 'react';
import { drawLoupeMagnifierPatch, sampleCanvasPixelHex } from '../utils/canvasEffects';
import { DESKTOP_HEIGHT, DESKTOP_WIDTH, SIMULATED_WINDOWS, SimulatedWindow } from '../utils/desktopScene';
import {
  computeLoupeLayout,
  normalizeRect,
  Point2D,
  RectBounds,
  SnipMode,
} from '../utils/snipEngine';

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

export const CaptureOverlay: React.FC<CaptureOverlayProps> = ({
  simulatedDesktop,
  snipMode,
  onChangeMode,
  onCancel,
  onCaptureRect,
  onCaptureWindow,
  onCaptureFullscreen,
  onCaptureFreeform,
  onColorCopied,
}) => {
  const [captureStart, setCaptureStart] = useState<Point2D | null>(null);
  const [captureCurrent, setCaptureCurrent] = useState<Point2D | null>(null);
  const [lassoPoints, setLassoPoints] = useState<Point2D[]>([]);
  const [hoveredWindow, setHoveredWindow] = useState<SimulatedWindow | null>(
    SIMULATED_WINDOWS[0]
  );
  const [hoverPoint, setHoverPoint] = useState<Point2D>({ x: 160, y: 120 });
  const [loupeStatus, setLoupeStatus] = useState<string>('Press C to copy #HEX');

  const captureCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const loupeCanvasRef = useRef<HTMLCanvasElement | null>(null);

  const clampedX = Math.max(0, Math.min(DESKTOP_WIDTH - 1, Math.round(hoverPoint.x)));
  const clampedY = Math.max(0, Math.min(DESKTOP_HEIGHT - 1, Math.round(hoverPoint.y)));

  const hoveredHex = useMemo(
    () => sampleCanvasPixelHex(simulatedDesktop, clampedX, clampedY),
    [simulatedDesktop, clampedX, clampedY]
  );

  const activeDims = useMemo(() => {
    if (snipMode === SnipMode.Rectangle && captureStart && captureCurrent) {
      const rect = normalizeRect(captureStart, captureCurrent, DESKTOP_WIDTH, DESKTOP_HEIGHT);
      return { width: rect.width, height: rect.height };
    }
    if (snipMode === SnipMode.Window && hoveredWindow) {
      return { width: hoveredWindow.width, height: hoveredWindow.height };
    }
    return { width: 0, height: 0 };
  }, [snipMode, captureStart, captureCurrent, hoveredWindow]);

  const loupeLayout = useMemo(
    () =>
      computeLoupeLayout(
        clampedX,
        clampedY,
        DESKTOP_WIDTH,
        DESKTOP_HEIGHT,
        176,
        176,
        20
      ),
    [clampedX, clampedY]
  );

  // Render overlay backdrop and active selection
  useEffect(() => {
    const canvas = captureCanvasRef.current;
    if (!canvas) return;

    canvas.width = DESKTOP_WIDTH;
    canvas.height = DESKTOP_HEIGHT;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    ctx.drawImage(simulatedDesktop, 0, 0);

    // Dimmed overlay scrim
    ctx.fillStyle = 'rgba(15, 23, 42, 0.52)';
    ctx.fillRect(0, 0, DESKTOP_WIDTH, DESKTOP_HEIGHT);

    if (snipMode === SnipMode.Rectangle && captureStart && captureCurrent) {
      const rect = normalizeRect(captureStart, captureCurrent, DESKTOP_WIDTH, DESKTOP_HEIGHT);
      if (rect.width > 0 && rect.height > 0) {
        ctx.drawImage(
          simulatedDesktop,
          rect.x,
          rect.y,
          rect.width,
          rect.height,
          rect.x,
          rect.y,
          rect.width,
          rect.height
        );
        ctx.strokeStyle = '#38bdf8';
        ctx.lineWidth = 2;
        ctx.strokeRect(rect.x, rect.y, rect.width, rect.height);

        const label = `${rect.width} × ${rect.height} px`;
        ctx.font = '600 12px "JetBrains Mono", monospace';
        const tw = ctx.measureText(label).width + 16;
        const ly = Math.max(8, rect.y - 28);
        ctx.fillStyle = '#0f172a';
        ctx.fillRect(rect.x, ly, tw, 22);
        ctx.fillStyle = '#f8fafc';
        ctx.fillText(label, rect.x + 8, ly + 15);
      }
    } else if (snipMode === SnipMode.Window && hoveredWindow) {
      ctx.drawImage(
        simulatedDesktop,
        hoveredWindow.x,
        hoveredWindow.y,
        hoveredWindow.width,
        hoveredWindow.height,
        hoveredWindow.x,
        hoveredWindow.y,
        hoveredWindow.width,
        hoveredWindow.height
      );
      ctx.strokeStyle = '#38bdf8';
      ctx.lineWidth = 2.5;
      ctx.strokeRect(
        hoveredWindow.x,
        hoveredWindow.y,
        hoveredWindow.width,
        hoveredWindow.height
      );
    } else if (snipMode === SnipMode.Freeform && lassoPoints.length >= 2) {
      ctx.save();
      ctx.beginPath();
      ctx.moveTo(lassoPoints[0].x, lassoPoints[0].y);
      for (let i = 1; i < lassoPoints.length; i++) {
        ctx.lineTo(lassoPoints[i].x, lassoPoints[i].y);
      }
      ctx.closePath();
      ctx.clip();
      ctx.drawImage(simulatedDesktop, 0, 0);
      ctx.restore();

      ctx.strokeStyle = '#38bdf8';
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(lassoPoints[0].x, lassoPoints[0].y);
      for (let i = 1; i < lassoPoints.length; i++) {
        ctx.lineTo(lassoPoints[i].x, lassoPoints[i].y);
      }
      ctx.stroke();
    }
  }, [simulatedDesktop, snipMode, captureStart, captureCurrent, hoveredWindow, lassoPoints]);

  // Render 8x loupe magnifier canvas
  useEffect(() => {
    const loupe = loupeCanvasRef.current;
    if (!loupe) return;
    drawLoupeMagnifierPatch(loupe, simulatedDesktop, clampedX, clampedY, 8);
  }, [simulatedDesktop, clampedX, clampedY]);

  // Handle 'C' key to copy hovered #RRGGBB color
  useEffect(() => {
    const onKeyDown = async (e: KeyboardEvent) => {
      if (e.ctrlKey || e.metaKey || e.altKey || e.shiftKey) return;
      if (e.key.toLowerCase() !== 'c') return;

      e.preventDefault();
      e.stopPropagation();

      let succeeded = false;
      try {
        if (navigator.clipboard?.writeText) {
          await navigator.clipboard.writeText(hoveredHex);
          succeeded = true;
        }
      } catch {
        succeeded = false;
      }

      if (succeeded) {
        setLoupeStatus(`Copied ${hoveredHex}`);
      } else {
        setLoupeStatus(`Clipboard blocked — color ${hoveredHex}`);
      }
      onColorCopied(hoveredHex, succeeded);
    };

    window.addEventListener('keydown', onKeyDown, true);
    return () => window.removeEventListener('keydown', onKeyDown, true);
  }, [hoveredHex, onColorCopied]);

  const getPointerCoordsInCanvas = (
    e: React.PointerEvent<HTMLCanvasElement>,
    canvas: HTMLCanvasElement
  ): Point2D => {
    const rect = canvas.getBoundingClientRect();
    if (rect.width <= 0 || rect.height <= 0) {
      return { x: clampedX, y: clampedY };
    }
    const scaleX = canvas.width / rect.width;
    const scaleY = canvas.height / rect.height;
    return {
      x: (e.clientX - rect.left) * scaleX,
      y: (e.clientY - rect.top) * scaleY,
    };
  };

  const onCapturePointerDown = (e: React.PointerEvent<HTMLCanvasElement>) => {
    if (e.button === 2) {
      e.preventDefault();
      onCancel();
      return;
    }

    const canvas = captureCanvasRef.current;
    if (!canvas) return;
    const pt = getPointerCoordsInCanvas(e, canvas);
    setHoverPoint(pt);

    if (snipMode === SnipMode.Window) {
      const hit = SIMULATED_WINDOWS.find(
        (w) => pt.x >= w.x && pt.x <= w.x + w.width && pt.y >= w.y && pt.y <= w.y + w.height
      );
      if (hit) {
        onCaptureWindow(hit);
      }
      return;
    }

    e.currentTarget.setPointerCapture(e.pointerId);
    setCaptureStart(pt);
    setCaptureCurrent(pt);
    if (snipMode === SnipMode.Freeform) {
      setLassoPoints([pt]);
    }
  };

  const onCapturePointerMove = (e: React.PointerEvent<HTMLCanvasElement>) => {
    const canvas = captureCanvasRef.current;
    if (!canvas) return;
    const pt = getPointerCoordsInCanvas(e, canvas);
    setHoverPoint(pt);

    if (snipMode === SnipMode.Window) {
      const hit =
        SIMULATED_WINDOWS.find(
          (w) => pt.x >= w.x && pt.x <= w.x + w.width && pt.y >= w.y && pt.y <= w.y + w.height
        ) || null;
      setHoveredWindow(hit);
      return;
    }

    if (!captureStart) return;
    setCaptureCurrent(pt);
    if (snipMode === SnipMode.Freeform) {
      setLassoPoints((prev) => [...prev, pt]);
    }
  };

  const onCapturePointerUp = (e: React.PointerEvent<HTMLCanvasElement>) => {
    const canvas = captureCanvasRef.current;
    if (!canvas || !captureStart) return;
    const pt = getPointerCoordsInCanvas(e, canvas);
    setHoverPoint(pt);

    if (snipMode === SnipMode.Rectangle) {
      const rect = normalizeRect(captureStart, pt, DESKTOP_WIDTH, DESKTOP_HEIGHT);
      setCaptureStart(null);
      setCaptureCurrent(null);
      if (rect.width >= 12 && rect.height >= 12) {
        onCaptureRect(rect);
      }
      return;
    }

    if (snipMode === SnipMode.Freeform) {
      const finalPts = [...lassoPoints, pt];
      setCaptureStart(null);
      setCaptureCurrent(null);
      setLassoPoints([]);
      onCaptureFreeform(finalPts);
    }
  };

  const hudLeftPct = `${(loupeLayout.boxX / DESKTOP_WIDTH) * 100}%`;
  const hudTopPct = `${(loupeLayout.boxY / DESKTOP_HEIGHT) * 100}%`;

  return (
    <div className="max-w-[1120px] mx-auto bg-slate-900 border border-slate-800 rounded-xl shadow-xl p-4 flex flex-col items-center">
      {/* Floating Windows 11 Capture Mode Switcher Pill */}
      <div
        role="toolbar"
        aria-label="Live capture mode switcher"
        className="mb-3 flex flex-wrap items-center gap-1 p-1.5 bg-slate-800 border border-slate-700 rounded-lg text-xs shadow-md"
      >
        {(
          [
            { mode: SnipMode.Rectangle, label: 'Rectangle' },
            { mode: SnipMode.Window, label: 'Window' },
            { mode: SnipMode.Fullscreen, label: 'Fullscreen' },
            { mode: SnipMode.Freeform, label: 'Freeform' },
          ] as const
        ).map((item) => (
          <button
            key={item.mode}
            type="button"
            onClick={() => {
              if (item.mode === SnipMode.Fullscreen) {
                onCaptureFullscreen();
              } else {
                onChangeMode(item.mode);
              }
            }}
            className={`px-3 py-1.5 font-semibold rounded-md transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
              snipMode === item.mode
                ? 'bg-blue-600 text-white'
                : 'text-slate-300 hover:bg-slate-700 hover:text-white'
            }`}
          >
            {item.label}
          </button>
        ))}
        <button
          type="button"
          onClick={onCancel}
          className="px-3 py-1.5 font-medium text-slate-300 hover:bg-slate-700 hover:text-white rounded-md whitespace-nowrap shrink-0 cursor-pointer"
        >
          Cancel (Esc)
        </button>
      </div>

      <p className="text-xs text-slate-300 mb-3 text-center">
        {snipMode === SnipMode.Rectangle &&
          'Drag across any region of the simulated Debian desktop to capture a rectangular snip. Press C to copy #HEX color.'}
        {snipMode === SnipMode.Window &&
          'Click any open Debian window below to snap-capture its exact window frame. Press C to copy #HEX color.'}
        {snipMode === SnipMode.Freeform &&
          'Drag a freehand lasso loop around any part of the screen to clip a custom shape. Press C to copy #HEX color.'}
      </p>

      <div className="relative w-full max-w-[1120px]">
        <canvas
          ref={captureCanvasRef}
          data-testid="capture-overlay-canvas"
          onPointerDown={onCapturePointerDown}
          onPointerMove={onCapturePointerMove}
          onPointerUp={onCapturePointerUp}
          onContextMenu={(e) => {
            e.preventDefault();
            onCancel();
          }}
          className="w-full h-auto rounded-lg border border-slate-700 cursor-crosshair touch-none block"
        />

        {/* 8x Pixel Loupe Magnifier HUD */}
        <div
          data-testid="capture-loupe-hud"
          style={{ left: hudLeftPct, top: hudTopPct }}
          className="pointer-events-none absolute z-20 w-44 rounded-lg bg-slate-950/95 border border-slate-700 shadow-2xl p-2 text-[11px] font-mono text-slate-100"
        >
          <div className="flex items-center justify-between text-[10px] text-sky-400 mb-1">
            <span>8× LOUPE</span>
            <span data-testid="capture-loupe-coords">
              ({clampedX}, {clampedY})
            </span>
          </div>
          <canvas
            ref={loupeCanvasRef}
            data-testid="capture-loupe-canvas"
            width={112}
            height={72}
            className="w-full h-[72px] rounded border border-slate-700 bg-slate-900 block mb-1.5"
          />
          <div className="flex items-center justify-between gap-1 text-[10px] text-slate-300">
            <span data-testid="capture-loupe-dims">
              {activeDims.width} × {activeDims.height} px
            </span>
            <span
              data-testid="capture-loupe-hex"
              className="inline-flex items-center gap-1 font-semibold text-white"
            >
              <span
                aria-hidden="true"
                style={{ backgroundColor: hoveredHex }}
                className="inline-block w-2.5 h-2.5 rounded-xs border border-white/40"
              />
              <span>{hoveredHex}</span>
            </span>
          </div>
          <div
            data-testid="capture-loupe-status"
            className="mt-1 pt-1 border-t border-slate-800 text-[10px] text-slate-400 truncate"
          >
            {loupeStatus}
          </div>
        </div>

        {/* Accessible Window Buttons when in Window Snip Mode */}
        {snipMode === SnipMode.Window && (
          <div className="mt-3 flex flex-wrap items-center justify-center gap-2">
            {SIMULATED_WINDOWS.map((win) => (
              <button
                key={win.id}
                type="button"
                onMouseEnter={() => setHoveredWindow(win)}
                onClick={() => onCaptureWindow(win)}
                className="px-3 py-1.5 text-xs font-medium text-slate-200 bg-slate-800 border border-slate-700 rounded-md hover:border-sky-400 hover:text-white transition-colors whitespace-nowrap shrink-0 cursor-pointer"
              >
                Capture Window: {win.title.split('—')[0].split(':')[0].trim()} ({win.width}×
                {win.height})
              </button>
            ))}
          </div>
        )}
      </div>
    </div>
  );
};
