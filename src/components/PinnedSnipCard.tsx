import React, { useEffect, useRef, useState } from 'react';
import { Copy, GripHorizontal, Pin, X, ZoomIn, ZoomOut } from 'lucide-react';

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

const MIN_PIN_ZOOM = 0.25;
const MAX_PIN_ZOOM = 4;
const PIN_ZOOM_STEP = 0.25;

function clampPinZoom(z: number): number {
  return Math.min(MAX_PIN_ZOOM, Math.max(MIN_PIN_ZOOM, Number(z.toFixed(2))));
}

function clampOpacity(val: number): number {
  return Math.min(100, Math.max(20, Math.round(val)));
}

export const PinnedSnipCard: React.FC<PinnedSnipCardProps> = ({
  pinned,
  onUpdate,
  onCopy,
  onClose,
}) => {
  const [dragOrigin, setDragOrigin] = useState<{
    startX: number;
    startY: number;
    origX: number;
    origY: number;
  } | null>(null);
  const cardRef = useRef<HTMLDivElement | null>(null);

  useEffect(() => {
    const el = cardRef.current;
    if (!el) return;
    const onWheel = (e: WheelEvent) => {
      if (e.deltaY === 0) return;
      e.preventDefault();
      const dir = e.deltaY < 0 ? 1 : -1;
      if (e.altKey) {
        onUpdate((prev) => ({
          ...prev,
          opacity: clampOpacity(prev.opacity + dir * 5),
        }));
      } else {
        onUpdate((prev) => ({
          ...prev,
          zoom: clampPinZoom(prev.zoom + dir * PIN_ZOOM_STEP),
        }));
      }
    };
    el.addEventListener('wheel', onWheel, { passive: false });
    return () => el.removeEventListener('wheel', onWheel);
  }, [onUpdate]);

  const displayWidth = Math.max(120, Math.min(440, Math.round(pinned.width * pinned.zoom)));

  return (
    <div
      ref={cardRef}
      data-testid="pinned-reference-card"
      role="dialog"
      aria-label="Pinned reference snip"
      style={{
        left: `${pinned.x}px`,
        top: `${pinned.y}px`,
        opacity: pinned.opacity / 100,
      }}
      className="fixed z-40 rounded-xl bg-white border border-slate-300 shadow-2xl overflow-hidden select-none max-w-[92vw]"
    >
      {/* Drag Handle & Quick Controls */}
      <div
        data-testid="pinned-card-drag-handle"
        onPointerDown={(e) => {
          if ((e.target as HTMLElement).closest('button, input')) return;
          e.currentTarget.setPointerCapture(e.pointerId);
          setDragOrigin({
            startX: e.clientX,
            startY: e.clientY,
            origX: pinned.x,
            origY: pinned.y,
          });
        }}
        onPointerMove={(e) => {
          if (!dragOrigin) return;
          const dx = e.clientX - dragOrigin.startX;
          const dy = e.clientY - dragOrigin.startY;
          onUpdate((prev) => ({
            ...prev,
            x: Math.max(8, dragOrigin.origX + dx),
            y: Math.max(8, dragOrigin.origY + dy),
          }));
        }}
        onPointerUp={() => setDragOrigin(null)}
        className="px-2.5 py-1.5 bg-slate-900 text-slate-100 flex items-center justify-between gap-2 text-[11px] cursor-grab active:cursor-grabbing"
      >
        <div className="flex items-center gap-1.5 font-semibold truncate">
          <Pin className="w-3 h-3 text-sky-400 shrink-0" aria-hidden="true" />
          <GripHorizontal className="w-3.5 h-3.5 text-slate-400 shrink-0" aria-hidden="true" />
          <span>Pinned Snip</span>
        </div>

        <div className="flex items-center gap-1 shrink-0">
          <button
            type="button"
            data-testid="pinned-card-zoom-out"
            aria-label="Zoom out pinned snip"
            disabled={pinned.zoom <= MIN_PIN_ZOOM}
            onClick={() =>
              onUpdate((prev) => ({
                ...prev,
                zoom: clampPinZoom(prev.zoom - PIN_ZOOM_STEP),
              }))
            }
            className="p-0.5 text-slate-300 hover:text-white disabled:opacity-40 cursor-pointer"
          >
            <ZoomOut className="w-3 h-3" aria-hidden="true" />
          </button>
          <span
            data-testid="pinned-card-zoom"
            className="font-mono tabular-nums text-[10px] w-9 text-center"
          >
            {Math.round(pinned.zoom * 100)}%
          </span>
          <button
            type="button"
            data-testid="pinned-card-zoom-in"
            aria-label="Zoom in pinned snip"
            disabled={pinned.zoom >= MAX_PIN_ZOOM}
            onClick={() =>
              onUpdate((prev) => ({
                ...prev,
                zoom: clampPinZoom(prev.zoom + PIN_ZOOM_STEP),
              }))
            }
            className="p-0.5 text-slate-300 hover:text-white disabled:opacity-40 cursor-pointer"
          >
            <ZoomIn className="w-3 h-3" aria-hidden="true" />
          </button>

          <button
            type="button"
            data-testid="pinned-card-copy"
            aria-label="Copy pinned snip"
            title="Copy pinned snip (Ctrl+C)"
            onClick={() => void onCopy()}
            className="p-0.5 text-slate-300 hover:text-white cursor-pointer"
          >
            <Copy className="w-3 h-3" aria-hidden="true" />
          </button>
          <button
            type="button"
            data-testid="pinned-card-close"
            aria-label="Close pinned snip"
            title="Unpin reference card (Esc)"
            onClick={onClose}
            className="p-0.5 text-slate-300 hover:text-red-400 cursor-pointer"
          >
            <X className="w-3.5 h-3.5" aria-hidden="true" />
          </button>
        </div>
      </div>

      {/* Pinned Snip Image Preview */}
      <div className="p-2 bg-slate-100 max-h-[260px] overflow-auto flex items-center justify-center">
        <img
          src={pinned.dataUrl}
          alt="Pinned reference snip"
          style={{ width: `${displayWidth}px` }}
          className="h-auto rounded border border-slate-200 bg-white block"
        />
      </div>

      {/* Opacity Footer */}
      <div className="px-2.5 py-1.5 bg-white border-t border-slate-200 flex items-center justify-between gap-2 text-[11px] text-slate-600">
        <label htmlFor="pinned-card-opacity-slider" className="font-medium shrink-0">
          Opacity
        </label>
        <input
          id="pinned-card-opacity-slider"
          data-testid="pinned-card-opacity"
          type="range"
          min={20}
          max={100}
          value={pinned.opacity}
          onChange={(e) =>
            onUpdate((prev) => ({
              ...prev,
              opacity: clampOpacity(Number(e.target.value)),
            }))
          }
          className="w-24 accent-blue-600 cursor-pointer"
        />
        <span
          data-testid="pinned-card-opacity-value"
          className="font-mono tabular-nums text-slate-800 w-9 text-right"
        >
          {pinned.opacity}%
        </span>
      </div>
    </div>
  );
};
