import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import {
  ArrowUpRight,
  Check,
  Circle,
  Copy,
  Crop,
  Download,
  Eraser,
  EyeOff,
  FileText,
  FolderOpen,
  Grid,
  Highlighter,
  Keyboard,
  ListOrdered,
  Minus,
  MoreHorizontal,
  PenTool,
  Pin,
  Plus,
  QrCode,
  Redo2,
  RotateCcw,
  Ruler,
  Scissors,
  Sparkles,
  Square,
  SquareDot,
  Trash2,
  Type,
  Undo2,
  Video,
  X,
  ZoomIn,
  ZoomOut,
} from 'lucide-react';
import {
  AnnotationOperation,
  AnnotationTool,
  BeautifyConfig,
  BeautifyStyle,
  computeBeautifiedDimensions,
  computePolygonBounds,
  computeSnipWindowDimensions,
  computeStepNumbers,
  DEFAULT_BEAUTIFY_CONFIG,
  DEFAULT_CUSTOM_SHORTCUT,
  DetectedSessionResult,
  evaluateCaptureShortcut,
  fitRulerToCanvas,
  formatShortcutBinding,
  hitTestAnnotation,
  isEditableElement,
  isPrintScreenKey,
  LAUNCHER_WINDOW_HEIGHT,
  LAUNCHER_WINDOW_WIDTH,
  normalizeRect,
  parseShortcutString,
  Point2D,
  RectBounds,
  RulerState,
  SHORTCUT_PRESETS,
  ShortcutBinding,
  SnipMode,
  snapPointToRuler,
  textCalloutFontSize,
  validateRecordedShortcut,
} from '../utils/snipEngine';
import {
  DESKTOP_HEIGHT,
  DESKTOP_WIDTH,
  extractSubCanvas,
  getSimulatedDesktopQrRegions,
  getSimulatedDesktopTextRegions,
  renderSimulatedDebianDesktop,
  SIMULATED_WINDOWS,
  SimulatedWindow,
} from '../utils/desktopScene';
import {
  createSimulatedRecordingBlob,
  drawStepBadgeAnnotation,
  drawTextAnnotation,
  RecordFormat,
  renderBeautifiedCanvas,
} from '../utils/canvasEffects';
import {
  findSensitiveOcrRegions,
  joinOcrWords,
  OcrWordBox,
  parseOcrTsv,
  parseQrPayload,
  QrScanResult,
} from '../utils/ocrRedact';
import { CaptureOverlay } from './CaptureOverlay';
import { PinnedSnipCard, PinnedSnipState } from './PinnedSnipCard';

interface SnipStudioProps {
  version: string;
  debFilename: string;
  sessionInfo: DetectedSessionResult;
}

interface EditorSnapshot {
  imageCanvas: HTMLCanvasElement;
  annotations: AnnotationOperation[];
}

const INK_COLORS = [
  { name: 'Crimson', hex: '#ef4444', swatchClass: 'bg-red-500' },
  { name: 'Amber', hex: '#f59e0b', swatchClass: 'bg-amber-500' },
  { name: 'Emerald', hex: '#10b981', swatchClass: 'bg-emerald-500' },
  { name: 'Royal Blue', hex: '#2563eb', swatchClass: 'bg-blue-600' },
  { name: 'Violet', hex: '#7c3aed', swatchClass: 'bg-violet-600' },
  { name: 'Slate Ink', hex: '#0f172a', swatchClass: 'bg-slate-900' },
];

function cloneCanvas(src: HTMLCanvasElement): HTMLCanvasElement {
  const copy = document.createElement('canvas');
  copy.width = src.width;
  copy.height = src.height;
  const ctx = copy.getContext('2d');
  if (ctx) {
    ctx.drawImage(src, 0, 0);
  }
  return copy;
}

export const MIN_EDITOR_ZOOM = 0.25;
export const MAX_EDITOR_ZOOM = 4;
const ZOOM_STEP = 0.25;
const RULER_WHEEL_STEP_DEG = 5;

export type ExportFormat = 'png' | 'jpeg';

function clampZoom(z: number): number {
  return Math.min(MAX_EDITOR_ZOOM, Math.max(MIN_EDITOR_ZOOM, Number(z.toFixed(2))));
}

function normalizeRulerAngle(deg: number): number {
  return ((Math.round(deg) % 180) + 180) % 180;
}

function isPointInsideRulerState(pt: Point2D, ruler: RulerState): boolean {
  if (!ruler.visible) return false;
  const rad = (ruler.angleDeg * Math.PI) / 180;
  const dx = Math.cos(rad);
  const dy = Math.sin(rad);
  const relX = pt.x - ruler.x;
  const relY = pt.y - ruler.y;
  const along = relX * dx + relY * dy;
  const perp = relX * -dy + relY * dx;
  return Math.abs(along) <= ruler.length / 2 && Math.abs(perp) <= ruler.halfThickness - 2;
}

function drawAnnotationOnContext(
  ctx: CanvasRenderingContext2D,
  op: AnnotationOperation,
  backingSource: HTMLCanvasElement,
  stepNumbers?: Map<string, number>
): void {
  if (op.points.length === 0) return;

  if (op.tool === AnnotationTool.Text) {
    drawTextAnnotation(ctx, op);
    return;
  }

  if (op.tool === AnnotationTool.Step) {
    drawStepBadgeAnnotation(ctx, op, stepNumbers?.get(op.id) ?? 1);
    return;
  }

  ctx.save();
  if (op.tool === AnnotationTool.Highlighter) {
    ctx.globalAlpha = 0.38;
    ctx.strokeStyle = op.color;
    ctx.lineWidth = op.strokeWidth * 4.2;
    ctx.lineCap = 'butt';
    ctx.lineJoin = 'round';
    ctx.beginPath();
    ctx.moveTo(op.points[0].x, op.points[0].y);
    for (let i = 1; i < op.points.length; i++) {
      ctx.lineTo(op.points[i].x, op.points[i].y);
    }
    if (op.points.length === 1) {
      ctx.lineTo(op.points[0].x + 0.5, op.points[0].y);
    }
    ctx.stroke();
    ctx.restore();
    return;
  }

  if (op.tool === AnnotationTool.Pen) {
    ctx.strokeStyle = op.color;
    ctx.lineWidth = op.strokeWidth;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    ctx.beginPath();
    ctx.moveTo(op.points[0].x, op.points[0].y);
    for (let i = 1; i < op.points.length; i++) {
      ctx.lineTo(op.points[i].x, op.points[i].y);
    }
    if (op.points.length === 1) {
      ctx.lineTo(op.points[0].x + 0.5, op.points[0].y);
    }
    ctx.stroke();
    ctx.restore();
    return;
  }

  if (op.points.length < 2) {
    ctx.restore();
    return;
  }

  const p1 = op.points[0];
  const p2 = op.points[op.points.length - 1];
  const rx = Math.min(p1.x, p2.x);
  const ry = Math.min(p1.y, p2.y);
  const rw = Math.abs(p2.x - p1.x);
  const rh = Math.abs(p2.y - p1.y);

  ctx.strokeStyle = op.color;
  ctx.lineWidth = op.strokeWidth;
  ctx.lineCap = 'round';
  ctx.lineJoin = 'round';

  if (op.tool === AnnotationTool.Rect) {
    ctx.strokeRect(rx, ry, rw, rh);
  } else if (op.tool === AnnotationTool.Ellipse) {
    ctx.beginPath();
    ctx.ellipse(rx + rw / 2, ry + rh / 2, rw / 2, rh / 2, 0, 0, Math.PI * 2);
    ctx.stroke();
  } else if (op.tool === AnnotationTool.Line) {
    ctx.beginPath();
    ctx.moveTo(p1.x, p1.y);
    ctx.lineTo(p2.x, p2.y);
    ctx.stroke();
  } else if (op.tool === AnnotationTool.Arrow) {
    const angle = Math.atan2(p2.y - p1.y, p2.x - p1.x);
    const headLen = Math.max(11, op.strokeWidth * 3.6);
    ctx.beginPath();
    ctx.moveTo(p1.x, p1.y);
    ctx.lineTo(p2.x, p2.y);
    ctx.moveTo(p2.x, p2.y);
    ctx.lineTo(
      p2.x - headLen * Math.cos(angle - Math.PI / 6),
      p2.y - headLen * Math.sin(angle - Math.PI / 6)
    );
    ctx.moveTo(p2.x, p2.y);
    ctx.lineTo(
      p2.x - headLen * Math.cos(angle + Math.PI / 6),
      p2.y - headLen * Math.sin(angle + Math.PI / 6)
    );
    ctx.stroke();
  } else if (op.tool === AnnotationTool.Redact) {
    ctx.fillStyle = '#0f172a';
    ctx.fillRect(rx, ry, rw, rh);
  } else if (op.tool === AnnotationTool.Pixelate) {
    if (rw >= 6 && rh >= 6) {
      const blockW = Math.max(2, Math.floor(rw / 10));
      const blockH = Math.max(2, Math.floor(rh / 10));
      const off = document.createElement('canvas');
      off.width = blockW;
      off.height = blockH;
      const octx = off.getContext('2d');
      if (octx) {
        octx.imageSmoothingEnabled = false;
        octx.drawImage(backingSource, rx, ry, rw, rh, 0, 0, blockW, blockH);
        ctx.imageSmoothingEnabled = false;
        ctx.drawImage(off, 0, 0, blockW, blockH, rx, ry, rw, rh);
      }
    }
  }

  ctx.restore();
}

export const SnipStudio: React.FC<SnipStudioProps> = ({
  version,
  debFilename,
  sessionInfo,
}) => {
  const [snipMode, setSnipMode] = useState<SnipMode>(SnipMode.Rectangle);
  const [delaySeconds, setDelaySeconds] = useState<number>(0);
  const [countdownLeft, setCountdownLeft] = useState<number | null>(null);
  const [isCapturing, setIsCapturing] = useState<boolean>(false);

  const [tool, setTool] = useState<AnnotationTool>(AnnotationTool.Pen);
  const [inkColor, setInkColor] = useState<string>('#ef4444');
  const [strokeWidth, setStrokeWidth] = useState<number>(3);
  const [zoom, setZoom] = useState<number>(1);

  const [baseCanvas, setBaseCanvas] = useState<HTMLCanvasElement | null>(null);
  const [annotations, setAnnotations] = useState<AnnotationOperation[]>([]);
  const [activeOp, setActiveOp] = useState<AnnotationOperation | null>(null);
  const [undoStack, setUndoStack] = useState<EditorSnapshot[]>([]);
  const [redoStack, setRedoStack] = useState<EditorSnapshot[]>([]);

  const [ruler, setRuler] = useState<RulerState>({
    visible: false,
    x: 295,
    y: 175,
    angleDeg: 0,
    length: 400,
    halfThickness: 26,
  });
  const [draggingRulerOffset, setDraggingRulerOffset] = useState<Point2D | null>(null);

  const [cropRect, setCropRect] = useState<RectBounds | null>(null);
  const [cropDragStart, setCropDragStart] = useState<Point2D | null>(null);

  const [statusMessage, setStatusMessage] = useState<string>(
    `Startup auto-detected ${sessionInfo.protocol.toUpperCase()} (${sessionInfo.detectionSource}) — ready to snip or annotate.`
  );
  const [copyFeedback, setCopyFeedback] = useState<boolean>(false);
  const [exportFormat, setExportFormat] = useState<ExportFormat>('png');

  // Keyboard shortcut configuration (PrintScreen + user-definable key combination)
  const [printScreenEnabled, setPrintScreenEnabled] = useState<boolean>(() => {
    try {
      return window.localStorage.getItem('snipclip.printScreenEnabled') !== 'false';
    } catch {
      return true;
    }
  });
  const [customShortcut, setCustomShortcut] = useState<ShortcutBinding>(() => {
    try {
      const saved = window.localStorage.getItem('snipclip.customShortcut');
      return (saved && parseShortcutString(saved)) || DEFAULT_CUSTOM_SHORTCUT;
    } catch {
      return DEFAULT_CUSTOM_SHORTCUT;
    }
  });
  const [isRecordingShortcut, setIsRecordingShortcut] = useState<boolean>(false);
  const [shortcutError, setShortcutError] = useState<string | null>(null);
  const [isSettingsOpen, setIsSettingsOpen] = useState<boolean>(false);
  const lastPrintScreenKeyDownAtRef = useRef<number>(0);

  // Feature states: origin tracking, Text/Step, OCR, Beautify, QR, Pin, Autostart/Tray, Record
  const [captureOrigin, setCaptureOrigin] = useState<Point2D | null>(null);
  const [capturedFromDesktop, setCapturedFromDesktop] = useState<boolean>(false);

  const [pendingTextAnchor, setPendingTextAnchor] = useState<Point2D | null>(null);
  const [pendingTextValue, setPendingTextValue] = useState<string>('');

  const [isTextActionsOpen, setIsTextActionsOpen] = useState<boolean>(false);
  const [ocrFallbackStatus, setOcrFallbackStatus] = useState<string | null>(null);

  const [beautify, setBeautify] = useState<BeautifyConfig>(DEFAULT_BEAUTIFY_CONFIG);
  const [pinnedSnip, setPinnedSnip] = useState<PinnedSnipState | null>(null);

  const [qrResult, setQrResult] = useState<QrScanResult | null>(null);
  const [qrCopyStatus, setQrCopyStatus] = useState<string | null>(null);

  const [autostartEnabled, setAutostartEnabled] = useState<boolean>(false);
  const [trayIndicatorEnabled, setTrayIndicatorEnabled] = useState<boolean>(false);
  const [isTrayMenuOpen, setIsTrayMenuOpen] = useState<boolean>(false);

  const [workbenchMode, setWorkbenchMode] = useState<'snip' | 'record'>('snip');
  const [recordFormat, setRecordFormat] = useState<RecordFormat>('mp4');
  const [isRecordingScreen, setIsRecordingScreen] = useState<boolean>(false);
  const [recordingSeconds, setRecordingSeconds] = useState<number>(0);

  const editorCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const fileInputRef = useRef<HTMLInputElement | null>(null);
  const settingsContainerRef = useRef<HTMLDivElement | null>(null);
  const textActionsContainerRef = useRef<HTMLDivElement | null>(null);
  const textCalloutInputRef = useRef<HTMLInputElement | null>(null);

  const stepNumbers = useMemo(() => computeStepNumbers(annotations), [annotations]);

  const simulatedDesktop = useMemo(() => {
    return renderSimulatedDebianDesktop(
      version,
      sessionInfo.protocol,
      sessionInfo.desktopEnvironment,
      sessionInfo.captureDriver
    );
  }, [version, sessionInfo.protocol, sessionInfo.desktopEnvironment, sessionInfo.captureDriver]);

  // Announce session auto-detection when session environment changes
  useEffect(() => {
    setStatusMessage(
      `Auto-detected ${sessionInfo.protocol.toUpperCase()} via ${sessionInfo.detectionSource} → ${sessionInfo.captureDriver}.`
    );
  }, [sessionInfo.protocol, sessionInfo.detectionSource, sessionInfo.captureDriver]);

  // Close shortcut settings popover when clicking outside
  useEffect(() => {
    if (!isSettingsOpen) return;
    const onPointerDownOutside = (e: MouseEvent) => {
      if (
        settingsContainerRef.current &&
        !settingsContainerRef.current.contains(e.target as Node)
      ) {
        setIsSettingsOpen(false);
        setIsRecordingShortcut(false);
        setShortcutError(null);
      }
    };
    window.addEventListener('mousedown', onPointerDownOutside);
    return () => window.removeEventListener('mousedown', onPointerDownOutside);
  }, [isSettingsOpen]);

  // Close text actions popover when clicking outside
  useEffect(() => {
    if (!isTextActionsOpen) return;
    const onPointerDownOutside = (e: MouseEvent) => {
      if (
        textActionsContainerRef.current &&
        !textActionsContainerRef.current.contains(e.target as Node)
      ) {
        setIsTextActionsOpen(false);
      }
    };
    window.addEventListener('mousedown', onPointerDownOutside);
    return () => window.removeEventListener('mousedown', onPointerDownOutside);
  }, [isTextActionsOpen]);

  // Focus inline text callout input when opened
  useEffect(() => {
    if (pendingTextAnchor) {
      textCalloutInputRef.current?.focus();
    }
  }, [pendingTextAnchor]);

  // Recording elapsed timer
  useEffect(() => {
    if (!isRecordingScreen) return;
    const id = window.setInterval(() => {
      setRecordingSeconds((prev) => prev + 1);
    }, 1000);
    return () => window.clearInterval(id);
  }, [isRecordingScreen]);

  const handleLoadSampleWindow = useCallback(() => {
    const termWin = SIMULATED_WINDOWS[0];
    const sample = extractSubCanvas(
      simulatedDesktop,
      termWin.x,
      termWin.y,
      termWin.width,
      termWin.height
    );
    setBaseCanvas(sample);
    setCaptureOrigin({ x: termWin.x, y: termWin.y });
    setCapturedFromDesktop(true);
    setAnnotations([]);
    setActiveOp(null);
    setUndoStack([]);
    setRedoStack([]);
    setCropRect(null);
    setPendingTextAnchor(null);
    setQrResult(null);
    setQrCopyStatus(null);
    setOcrFallbackStatus(null);
    setZoom(1);
    setIsSettingsOpen(false);
    setStatusMessage(
      `Loaded sample window snip "${termWin.title}" (${termWin.width} × ${termWin.height} px).`
    );
  }, [simulatedDesktop]);

  const handleResetToLauncher = useCallback(() => {
    setBaseCanvas(null);
    setCaptureOrigin(null);
    setCapturedFromDesktop(false);
    setAnnotations([]);
    setActiveOp(null);
    setUndoStack([]);
    setRedoStack([]);
    setCropRect(null);
    setPendingTextAnchor(null);
    setQrResult(null);
    setQrCopyStatus(null);
    setOcrFallbackStatus(null);
    setIsTextActionsOpen(false);
    setZoom(1);
    setIsCapturing(false);
    setIsSettingsOpen(false);
    setStatusMessage('Closed snip — ready in compact launcher mode.');
  }, []);

  // A new snip, uploaded image, crop, or undo replaces the backing canvas: any in-progress crop
  // selection refers to stale dimensions, so leave Crop mode and drop the selection.
  useEffect(() => {
    setTool((prev) => (prev === AnnotationTool.Crop ? AnnotationTool.Pen : prev));
    setCropRect(null);
    setCropDragStart(null);
  }, [baseCanvas]);

  // Keep ruler centered and proportioned inside newly captured or cropped canvases
  useEffect(() => {
    if (!baseCanvas) return;
    setRuler((prev) => fitRulerToCanvas(baseCanvas.width, baseCanvas.height, prev));
  }, [baseCanvas]);

  // Countdown timer effect for delayed snips
  useEffect(() => {
    if (countdownLeft === null) return;
    if (countdownLeft <= 0) {
      setCountdownLeft(null);
      if (snipMode === SnipMode.Fullscreen) {
        const full = cloneCanvas(simulatedDesktop);
        setBaseCanvas(full);
        setCaptureOrigin({ x: 0, y: 0 });
        setCapturedFromDesktop(true);
        setAnnotations([]);
        setUndoStack([]);
        setRedoStack([]);
        setCropRect(null);
        setQrResult(null);
        setOcrFallbackStatus(null);
        setZoom(0.75);
        setStatusMessage(`Captured Fullscreen snip (${full.width} × ${full.height} px).`);
      } else {
        setIsCapturing(true);
      }
      return;
    }
    const id = window.setTimeout(() => {
      setCountdownLeft((prev) => (prev !== null ? prev - 1 : null));
    }, 1000);
    return () => window.clearTimeout(id);
  }, [countdownLeft, snipMode, simulatedDesktop]);

  const pushUndoSnapshot = useCallback(() => {
    if (!baseCanvas) return;
    setUndoStack((prev) => [
      ...prev.slice(-29),
      {
        imageCanvas: cloneCanvas(baseCanvas),
        annotations: annotations.map((a) => ({
          ...a,
          points: a.points.map((p) => ({ ...p })),
        })),
      },
    ]);
    setRedoStack([]);
  }, [baseCanvas, annotations]);

  const handleUndo = useCallback(() => {
    if (undoStack.length === 0 || !baseCanvas) return;
    const prev = undoStack[undoStack.length - 1];
    setRedoStack((r) => [
      ...r,
      {
        imageCanvas: cloneCanvas(baseCanvas),
        annotations: annotations.map((a) => ({ ...a, points: [...a.points] })),
      },
    ]);
    setUndoStack((u) => u.slice(0, -1));
    setBaseCanvas(prev.imageCanvas);
    setAnnotations(prev.annotations);
    setStatusMessage('Undid last edit.');
  }, [undoStack, baseCanvas, annotations]);

  const handleRedo = useCallback(() => {
    if (redoStack.length === 0 || !baseCanvas) return;
    const next = redoStack[redoStack.length - 1];
    setUndoStack((u) => [
      ...u,
      {
        imageCanvas: cloneCanvas(baseCanvas),
        annotations: annotations.map((a) => ({ ...a, points: [...a.points] })),
      },
    ]);
    setRedoStack((r) => r.slice(0, -1));
    setBaseCanvas(next.imageCanvas);
    setAnnotations(next.annotations);
    setStatusMessage('Redid edit.');
  }, [redoStack, baseCanvas, annotations]);

  const formattedCustomShortcut = useMemo(
    () => formatShortcutBinding(customShortcut),
    [customShortcut]
  );

  useEffect(() => {
    try {
      window.localStorage.setItem('snipclip.printScreenEnabled', String(printScreenEnabled));
    } catch {
      // Ignore storage errors in restricted environments
    }
  }, [printScreenEnabled]);

  useEffect(() => {
    try {
      window.localStorage.setItem('snipclip.customShortcut', formattedCustomShortcut);
    } catch {
      // Ignore storage errors in restricted environments
    }
  }, [formattedCustomShortcut]);

  const triggerSnipCapture = useCallback(
    (triggerSource?: string) => {
      const viaSuffix = triggerSource ? ` via ${triggerSource}` : '';

      if (delaySeconds > 0) {
        setCountdownLeft(delaySeconds);
        setStatusMessage(`Timer started${viaSuffix} — capturing in ${delaySeconds} seconds…`);
        return;
      }

      if (snipMode === SnipMode.Fullscreen) {
        const full = cloneCanvas(simulatedDesktop);
        setBaseCanvas(full);
        setCaptureOrigin({ x: 0, y: 0 });
        setCapturedFromDesktop(true);
        setAnnotations([]);
        setUndoStack([]);
        setRedoStack([]);
        setCropRect(null);
        setPendingTextAnchor(null);
        setQrResult(null);
        setQrCopyStatus(null);
        setOcrFallbackStatus(null);
        setZoom(0.75);
        setStatusMessage(
          `Captured Fullscreen snip${viaSuffix} (${full.width} × ${full.height} px).`
        );
        return;
      }

      setIsSettingsOpen(false);
      setIsTextActionsOpen(false);
      setIsCapturing(true);
      setStatusMessage(
        `Snipping active${viaSuffix} (${snipMode} mode) — select an area on the Debian desktop.`
      );
    },
    [delaySeconds, snipMode, simulatedDesktop]
  );

  const buildUnframedFlattenedCanvas = useCallback((): HTMLCanvasElement | null => {
    if (!baseCanvas) return null;
    const flat = cloneCanvas(baseCanvas);
    const ctx = flat.getContext('2d');
    if (!ctx) return flat;
    for (const op of annotations) {
      // Sample Pixelate blocks from the pristine baseCanvas (exactly like the live preview), not
      // from the partially inked `flat` copy, so exported/cropped pixels match what is on screen.
      drawAnnotationOnContext(ctx, op, baseCanvas, stepNumbers);
    }
    return flat;
  }, [baseCanvas, annotations, stepNumbers]);

  const buildFlattenedCanvas = useCallback((): HTMLCanvasElement | null => {
    const unframed = buildUnframedFlattenedCanvas();
    if (!unframed) return null;
    return beautify.enabled ? renderBeautifiedCanvas(unframed, beautify) : unframed;
  }, [buildUnframedFlattenedCanvas, beautify]);

  const extractOcrWords = useCallback((): OcrWordBox[] => {
    if (!baseCanvas) return [];
    const customTsv = baseCanvas.dataset?.ocrTsv;
    if (customTsv) {
      return parseOcrTsv(customTsv);
    }
    if (!capturedFromDesktop || !captureOrigin) {
      return [];
    }
    const desktopRegions = getSimulatedDesktopTextRegions(
      version,
      sessionInfo.protocol,
      sessionInfo.desktopEnvironment,
      sessionInfo.captureDriver
    );
    const imgW = baseCanvas.width;
    const imgH = baseCanvas.height;
    const ox = captureOrigin.x;
    const oy = captureOrigin.y;

    const overlapping = desktopRegions.filter((r) => {
      const rx = r.x - ox;
      const ry = r.y - oy;
      return rx + r.width > 0 && rx < imgW && ry + r.height > 0 && ry < imgH;
    });
    if (overlapping.length === 0) return [];

    const tsvRows = ['level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext'];
    overlapping.forEach((r, idx) => {
      const left = Math.max(0, Math.round(r.x - ox));
      const top = Math.max(0, Math.round(r.y - oy));
      const width = Math.max(1, Math.min(imgW - left, Math.round(r.width)));
      const height = Math.max(1, Math.min(imgH - top, Math.round(r.height)));
      tsvRows.push(`5\t1\t1\t1\t${r.lineIndex + 1}\t${idx + 1}\t${left}\t${top}\t${width}\t${height}\t95\t${r.text}`);
    });
    return parseOcrTsv(tsvRows.join('\n'));
  }, [
    baseCanvas,
    capturedFromDesktop,
    captureOrigin,
    version,
    sessionInfo.protocol,
    sessionInfo.desktopEnvironment,
    sessionInfo.captureDriver,
  ]);

  const handleOcrCopyAllText = useCallback(async () => {
    const words = extractOcrWords();
    const joined = joinOcrWords(words);
    if (!joined) {
      setOcrFallbackStatus('No readable text detected in this snip.');
      setStatusMessage('Text Actions: no text detected in current snip.');
      return;
    }

    let copied = false;
    try {
      if (navigator.clipboard?.writeText) {
        await navigator.clipboard.writeText(joined);
        copied = true;
      }
    } catch {
      copied = false;
    }

    if (copied) {
      setOcrFallbackStatus(`Copied ${joined.length} chars of text.`);
      setStatusMessage(`Copied extracted OCR text (${joined.length} chars).`);
    } else {
      setOcrFallbackStatus(`Clipboard blocked — extracted text: ${joined}`);
      setStatusMessage('Clipboard text copy is blocked — view extracted text in Text Actions.');
    }
  }, [extractOcrWords]);

  const handleOcrAutoRedact = useCallback(() => {
    if (!baseCanvas) return;
    const words = extractOcrWords();
    const matches = findSensitiveOcrRegions(words, baseCanvas.width, baseCanvas.height);
    if (matches.length === 0) {
      setOcrFallbackStatus('No sensitive emails, phones, IPs, or tokens detected.');
      setStatusMessage('Auto-Redact: no sensitive patterns found.');
      return;
    }

    pushUndoSnapshot();
    const now = Date.now();
    const redactOps: AnnotationOperation[] = matches.map((m, idx) => ({
      id: `redact-${now}-${idx}`,
      tool: AnnotationTool.Redact,
      color: '#0f172a',
      strokeWidth: 3,
      points: [
        { x: m.bounds.x, y: m.bounds.y },
        { x: m.bounds.x + m.bounds.width, y: m.bounds.y + m.bounds.height },
      ],
    }));
    setAnnotations((prev) => [...prev, ...redactOps]);
    setOcrFallbackStatus(`Redacted ${matches.length} sensitive item(s).`);
    setStatusMessage(`Auto-redacted ${matches.length} sensitive region(s) (Undo available).`);
  }, [baseCanvas, extractOcrWords, pushUndoSnapshot]);

  const handleScanQr = useCallback(() => {
    if (!baseCanvas) return;
    setQrCopyStatus(null);
    const customQr = baseCanvas.dataset?.qrPayload;
    if (customQr) {
      const parsed = parseQrPayload(customQr);
      setQrResult(parsed);
      setStatusMessage(parsed.found ? `QR decoded: ${parsed.payload}` : 'No QR code detected in the current snip.');
      return;
    }

    if (capturedFromDesktop && captureOrigin) {
      const qrs = getSimulatedDesktopQrRegions(version);
      const hit = qrs.find((q) => {
        const rx = q.x - captureOrigin.x;
        const ry = q.y - captureOrigin.y;
        return rx + q.width > 0 && rx < baseCanvas.width && ry + q.height > 0 && ry < baseCanvas.height;
      });
      if (hit) {
        const parsed = parseQrPayload(hit.payload);
        setQrResult(parsed);
        setStatusMessage(`QR decoded: ${parsed.payload}`);
        return;
      }
    }

    setQrResult({ found: false, payload: '', isUrl: false });
    setStatusMessage('No QR code detected in the current snip.');
  }, [baseCanvas, capturedFromDesktop, captureOrigin, version]);

  const handleCopyQrPayload = useCallback(async () => {
    if (!qrResult?.found || !qrResult.payload) return;
    let copied = false;
    try {
      if (navigator.clipboard?.writeText) {
        await navigator.clipboard.writeText(qrResult.payload);
        copied = true;
      }
    } catch {
      copied = false;
    }

    if (copied) {
      setQrCopyStatus('Copied QR payload.');
      setStatusMessage(`Copied QR payload (${qrResult.payload}).`);
    } else {
      setQrCopyStatus('Clipboard blocked — copy the decoded QR text manually.');
      setStatusMessage('Clipboard text copy is blocked — copy decoded QR text manually.');
    }
  }, [qrResult]);

  const handlePinSnip = useCallback(() => {
    const flat = buildFlattenedCanvas();
    if (!flat) return;
    const dataUrl = flat.toDataURL('image/png');
    setPinnedSnip({
      id: `pin-${Date.now()}`,
      dataUrl,
      width: flat.width,
      height: flat.height,
      zoom: 0.75,
      opacity: 95,
      x: 24,
      y: 88,
    });
    setStatusMessage(`Pinned reference snip (${flat.width} × ${flat.height} px) — Ctrl+P.`);
  }, [buildFlattenedCanvas]);

  const handleStartRecording = useCallback(() => {
    setRecordingSeconds(0);
    setIsRecordingScreen(true);
    setStatusMessage(`Recording ${recordFormat.toUpperCase()} screen capture…`);
  }, [recordFormat]);

  const handleStopAndSaveRecording = useCallback(async () => {
    setIsRecordingScreen(false);
    const sourceCanvas = buildFlattenedCanvas() ?? simulatedDesktop;
    const result = await createSimulatedRecordingBlob(sourceCanvas, recordFormat);
    const filename = `snipclip-recording-${version}.${result.filenameExt}`;

    let href = `data:${result.mimeType};charset=utf-8,${encodeURIComponent(
      `SnipClip recording (${result.filenameExt})`
    )}`;
    let shouldRevoke = false;
    if (typeof URL !== 'undefined' && typeof URL.createObjectURL === 'function') {
      try {
        href = URL.createObjectURL(result.blob);
        shouldRevoke = true;
      } catch {
        shouldRevoke = false;
      }
    }

    const a = document.createElement('a');
    a.href = href;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    if (shouldRevoke && typeof URL.revokeObjectURL === 'function') {
      URL.revokeObjectURL(href);
    }

    setRecordingSeconds(0);
    setStatusMessage(`Saved screen recording ${filename}.`);
  }, [buildFlattenedCanvas, simulatedDesktop, recordFormat, version]);

  const handleCopySnip = useCallback(async () => {
    const flat = buildFlattenedCanvas();
    if (!flat) return;

    let copiedViaClipboardApi = false;
    try {
      const blob = await new Promise<Blob | null>((resolve) => flat.toBlob(resolve, 'image/png'));
      if (blob && navigator.clipboard && typeof ClipboardItem !== 'undefined') {
        await navigator.clipboard.write([new ClipboardItem({ 'image/png': blob })]);
        copiedViaClipboardApi = true;
      }
    } catch {
      copiedViaClipboardApi = false;
    }

    if (copiedViaClipboardApi) {
      setCopyFeedback(true);
      window.setTimeout(() => setCopyFeedback(false), 2000);
      setStatusMessage(
        `Copied PNG (${flat.width} × ${flat.height} px) via ${sessionInfo.clipboardDriver}.`
      );
      return;
    }
    // Never show a false "Copied" checkmark: the browser refused or lacks image clipboard support.
    setCopyFeedback(false);
    setStatusMessage(
      `Clipboard image copy is blocked in this browser context — use Save PNG/JPEG instead (native SnipClip uses ${sessionInfo.clipboardDriver}).`
    );
  }, [buildFlattenedCanvas, sessionInfo.clipboardDriver]);

  const handleSaveImage = useCallback(() => {
    const flat = buildFlattenedCanvas();
    if (!flat) return;
    const isJpeg = exportFormat === 'jpeg';
    let source = flat;
    if (isJpeg) {
      // JPEG has no alpha channel: composite freeform/transparent regions onto white first.
      const opaque = document.createElement('canvas');
      opaque.width = flat.width;
      opaque.height = flat.height;
      const octx = opaque.getContext('2d');
      if (octx) {
        octx.fillStyle = '#ffffff';
        octx.fillRect(0, 0, opaque.width, opaque.height);
        octx.drawImage(flat, 0, 0);
        source = opaque;
      }
    }
    const mime = isJpeg ? 'image/jpeg' : 'image/png';
    const ext = isJpeg ? 'jpg' : 'png';
    const filename = `snipclip-${version}-${flat.width}x${flat.height}.${ext}`;
    const url = isJpeg ? source.toDataURL(mime, 0.92) : source.toDataURL(mime);
    const a = document.createElement('a');
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setStatusMessage(`Saved ${filename}.`);
  }, [buildFlattenedCanvas, version, exportFormat]);

  // Keyboard shortcuts (PrintScreen, custom capture combination, recorder, Ctrl+Z, Ctrl+Y, Ctrl+C, Ctrl+S, Escape)
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      if (isRecordingShortcut) {
        if (e.key === 'Escape') {
          e.preventDefault();
          e.stopPropagation();
          setIsRecordingShortcut(false);
          setShortcutError(null);
          setStatusMessage('Shortcut recording cancelled.');
          return;
        }

        const validation = validateRecordedShortcut(e);
        e.preventDefault();
        e.stopPropagation();

        if (validation.pendingModifierOnly) {
          return;
        }

        if (!validation.valid || !validation.binding) {
          setShortcutError(validation.error ?? 'Invalid shortcut combination.');
          return;
        }

        const nextFormatted = formatShortcutBinding(validation.binding);
        setCustomShortcut(validation.binding);
        setIsRecordingShortcut(false);
        setShortcutError(null);
        setStatusMessage(`Saved custom capture shortcut: ${nextFormatted}.`);
        return;
      }

      if (e.key === 'Escape') {
        if (pendingTextAnchor) {
          setPendingTextAnchor(null);
          setPendingTextValue('');
        } else if (isCapturing) {
          setIsCapturing(false);
          setStatusMessage('Snip cancelled.');
        } else if (countdownLeft !== null) {
          setCountdownLeft(null);
          setStatusMessage('Delayed snip cancelled.');
        } else if (isTextActionsOpen) {
          setIsTextActionsOpen(false);
        } else if (isSettingsOpen) {
          setIsSettingsOpen(false);
          setShortcutError(null);
        } else if (pinnedSnip) {
          setPinnedSnip(null);
        } else if (tool === AnnotationTool.Crop) {
          setTool(AnnotationTool.Pen);
          setCropRect(null);
        }
        return;
      }

      const editable = isEditableElement(e.target as HTMLElement | null);
      const shortcutEval = evaluateCaptureShortcut(e, {
        printScreenEnabled,
        customShortcut,
        isEditableTarget: editable,
        isRecordingShortcut,
        isCapturing,
        isCountingDown: countdownLeft !== null,
      });

      if (shortcutEval.triggered && shortcutEval.matchedTrigger) {
        e.preventDefault();
        e.stopPropagation();
        if (shortcutEval.matchedTrigger === 'PrintScreen') {
          lastPrintScreenKeyDownAtRef.current = Date.now();
        }
        triggerSnipCapture(shortcutEval.matchedTrigger);
        return;
      }

      if (editable) {
        return;
      }

      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z' && !e.shiftKey) {
        e.preventDefault();
        handleUndo();
      } else if (
        ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'y') ||
        ((e.ctrlKey || e.metaKey) && e.shiftKey && e.key.toLowerCase() === 'z')
      ) {
        e.preventDefault();
        handleRedo();
      } else if (
        baseCanvas &&
        !isCapturing &&
        (e.ctrlKey || e.metaKey) &&
        !e.shiftKey &&
        !e.altKey &&
        e.key.toLowerCase() === 'c' &&
        !window.getSelection()?.toString()
      ) {
        e.preventDefault();
        void handleCopySnip();
      } else if (
        baseCanvas &&
        !isCapturing &&
        (e.ctrlKey || e.metaKey) &&
        !e.shiftKey &&
        !e.altKey &&
        e.key.toLowerCase() === 's'
      ) {
        e.preventDefault();
        handleSaveImage();
      } else if (
        baseCanvas &&
        !isCapturing &&
        (e.ctrlKey || e.metaKey) &&
        !e.shiftKey &&
        !e.altKey &&
        e.key.toLowerCase() === 'p'
      ) {
        e.preventDefault();
        handlePinSnip();
      }
    };

    // Fallback for Linux/OS window managers that intercept PrintScreen keydown and only emit keyup
    const onKeyUp = (e: KeyboardEvent) => {
      if (
        !isRecordingShortcut &&
        !isCapturing &&
        countdownLeft === null &&
        printScreenEnabled &&
        isPrintScreenKey(e.key, e.code) &&
        !e.ctrlKey &&
        !e.metaKey &&
        !e.altKey &&
        !e.shiftKey
      ) {
        if (Date.now() - lastPrintScreenKeyDownAtRef.current > 500) {
          e.preventDefault();
          triggerSnipCapture('PrintScreen');
        }
      }
    };

    window.addEventListener('keydown', onKeyDown, true);
    window.addEventListener('keyup', onKeyUp, true);
    return () => {
      window.removeEventListener('keydown', onKeyDown, true);
      window.removeEventListener('keyup', onKeyUp, true);
    };
  }, [
    isRecordingShortcut,
    isCapturing,
    countdownLeft,
    isSettingsOpen,
    isTextActionsOpen,
    pendingTextAnchor,
    pinnedSnip,
    tool,
    printScreenEnabled,
    customShortcut,
    baseCanvas,
    triggerSnipCapture,
    handleUndo,
    handleRedo,
    handleCopySnip,
    handleSaveImage,
    handlePinSnip,
  ]);

  // Render the main annotation editor canvas whenever state changes
  useEffect(() => {
    const canvas = editorCanvasRef.current;
    if (!canvas || !baseCanvas) return;

    const imgW = baseCanvas.width;
    const imgH = baseCanvas.height;

    const renderUnframedScene = (ctx: CanvasRenderingContext2D) => {
      ctx.clearRect(0, 0, imgW, imgH);

      // Subtle transparency checkerboard for freeform snips
      const tile = 12;
      for (let y = 0; y < imgH; y += tile) {
        for (let x = 0; x < imgW; x += tile) {
          ctx.fillStyle = ((x / tile + y / tile) & 1) === 0 ? '#ffffff' : '#f1f5f9';
          ctx.fillRect(x, y, tile, tile);
        }
      }

      ctx.drawImage(baseCanvas, 0, 0);

      for (const op of annotations) {
        drawAnnotationOnContext(ctx, op, baseCanvas, stepNumbers);
      }
      if (activeOp) {
        drawAnnotationOnContext(ctx, activeOp, baseCanvas, stepNumbers);
      }

      // Ruler overlay
      if (ruler.visible) {
        ctx.save();
        ctx.translate(ruler.x, ruler.y);
        ctx.rotate((ruler.angleDeg * Math.PI) / 180);
        const halfL = ruler.length / 2;
        const halfT = ruler.halfThickness;

        ctx.fillStyle = 'rgba(248, 250, 252, 0.9)';
        ctx.strokeStyle = '#475569';
        ctx.lineWidth = 1.5;
        ctx.fillRect(-halfL, -halfT, ruler.length, halfT * 2);
        ctx.strokeRect(-halfL, -halfT, ruler.length, halfT * 2);

        ctx.strokeStyle = '#64748b';
        ctx.lineWidth = 1;
        for (let tx = -halfL + 10; tx <= halfL - 10; tx += 10) {
          const tickLen = tx % 50 === 0 ? 11 : 5;
          ctx.beginPath();
          ctx.moveTo(tx, -halfT);
          ctx.lineTo(tx, -halfT + tickLen);
          ctx.moveTo(tx, halfT);
          ctx.lineTo(tx, halfT - tickLen);
          ctx.stroke();
        }

        ctx.fillStyle = '#0f172a';
        ctx.font = '600 12px "JetBrains Mono", monospace';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        const normalizedDeg = ((Math.round(ruler.angleDeg) % 180) + 180) % 180;
        ctx.fillText(`Ruler · ${normalizedDeg}° (drag to move)`, 0, 0);
        ctx.restore();
      }

      // Crop overlay
      if (tool === AnnotationTool.Crop && cropRect) {
        ctx.save();
        ctx.fillStyle = 'rgba(15, 23, 42, 0.52)';
        ctx.fillRect(0, 0, imgW, cropRect.y);
        ctx.fillRect(0, cropRect.y + cropRect.height, imgW, imgH - (cropRect.y + cropRect.height));
        ctx.fillRect(0, cropRect.y, cropRect.x, cropRect.height);
        ctx.fillRect(
          cropRect.x + cropRect.width,
          cropRect.y,
          imgW - (cropRect.x + cropRect.width),
          cropRect.height
        );

        ctx.strokeStyle = '#2563eb';
        ctx.lineWidth = 2;
        ctx.setLineDash([6, 4]);
        ctx.strokeRect(cropRect.x, cropRect.y, cropRect.width, cropRect.height);
        ctx.restore();
      }
    };

    if (beautify.enabled) {
      const unframed = document.createElement('canvas');
      unframed.width = imgW;
      unframed.height = imgH;
      const uctx = unframed.getContext('2d');
      if (uctx) {
        renderUnframedScene(uctx);
      }
      const framed = renderBeautifiedCanvas(unframed, beautify);
      canvas.width = Math.max(1, Math.round(framed.width * zoom));
      canvas.height = Math.max(1, Math.round(framed.height * zoom));
      const ctx = canvas.getContext('2d');
      if (!ctx) return;
      ctx.save();
      ctx.scale(zoom, zoom);
      ctx.drawImage(framed, 0, 0);
      ctx.restore();
      return;
    }

    canvas.width = Math.max(1, Math.round(imgW * zoom));
    canvas.height = Math.max(1, Math.round(imgH * zoom));
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    ctx.save();
    ctx.scale(zoom, zoom);
    renderUnframedScene(ctx);
    ctx.restore();
  }, [baseCanvas, annotations, activeOp, ruler, tool, cropRect, zoom, beautify, stepNumbers]);

  // Ctrl/Cmd + Wheel zooms the canvas (25%–400%); plain wheel over the ruler rotates it ±5°.
  // Registered natively with { passive: false } because React's onWheel is passive and cannot
  // preventDefault the page scroll / browser zoom.
  useEffect(() => {
    const canvas = editorCanvasRef.current;
    if (!canvas || !baseCanvas || isCapturing) return;
    const onWheel = (e: WheelEvent) => {
      if (e.deltaY === 0) return;
      const direction = e.deltaY < 0 ? 1 : -1;
      if (e.ctrlKey || e.metaKey) {
        e.preventDefault();
        setZoom((z) => clampZoom(z + direction * ZOOM_STEP));
        return;
      }
      const rect = canvas.getBoundingClientRect();
      if (rect.width === 0 || rect.height === 0) return;
      const pad = beautify.enabled ? Math.round(Math.max(8, Math.min(160, beautify.padding))) : 0;
      const fullW = baseCanvas.width + pad * 2;
      const fullH = baseCanvas.height + pad * 2;
      const pt = {
        x: ((e.clientX - rect.left) / rect.width) * fullW - pad,
        y: ((e.clientY - rect.top) / rect.height) * fullH - pad,
      };
      if (isPointInsideRulerState(pt, ruler)) {
        e.preventDefault();
        setRuler((prev) => ({
          ...prev,
          angleDeg: normalizeRulerAngle(prev.angleDeg + direction * RULER_WHEEL_STEP_DEG),
        }));
      }
    };
    canvas.addEventListener('wheel', onWheel, { passive: false });
    return () => canvas.removeEventListener('wheel', onWheel);
  }, [baseCanvas, isCapturing, ruler, beautify]);

  const startNewSnip = () => {
    triggerSnipCapture();
  };

  const applyCapturedCanvas = (
    captured: HTMLCanvasElement,
    origin: Point2D,
    nextZoom: number,
    message: string
  ) => {
    setBaseCanvas(captured);
    setCaptureOrigin(origin);
    setCapturedFromDesktop(true);
    setAnnotations([]);
    setActiveOp(null);
    setUndoStack([]);
    setRedoStack([]);
    setCropRect(null);
    setPendingTextAnchor(null);
    setQrResult(null);
    setQrCopyStatus(null);
    setOcrFallbackStatus(null);
    setZoom(nextZoom);
    setIsCapturing(false);
    setStatusMessage(message);
  };

  const completeRectCapture = (rect: RectBounds) => {
    const sub = extractSubCanvas(simulatedDesktop, rect.x, rect.y, rect.width, rect.height);
    applyCapturedCanvas(
      sub,
      { x: rect.x, y: rect.y },
      1,
      `Captured rectangular snip (${rect.width} × ${rect.height} px).`
    );
  };

  const completeWindowCapture = (win: SimulatedWindow) => {
    const captured = extractSubCanvas(simulatedDesktop, win.x, win.y, win.width, win.height);
    applyCapturedCanvas(
      captured,
      { x: win.x, y: win.y },
      1,
      `Captured window "${win.title}" (${win.width} × ${win.height} px).`
    );
  };

  const completeFullscreenCapture = () => {
    const full = cloneCanvas(simulatedDesktop);
    applyCapturedCanvas(
      full,
      { x: 0, y: 0 },
      0.75,
      `Captured Fullscreen snip (${full.width} × ${full.height} px).`
    );
  };

  const completeFreeformCapture = (finalPts: Point2D[]) => {
    const bounds = computePolygonBounds(finalPts, DESKTOP_WIDTH, DESKTOP_HEIGHT);
    if (!bounds) return;
    const out = document.createElement('canvas');
    out.width = bounds.width;
    out.height = bounds.height;
    const ctx = out.getContext('2d');
    if (ctx) {
      ctx.beginPath();
      ctx.moveTo(finalPts[0].x - bounds.x, finalPts[0].y - bounds.y);
      for (let i = 1; i < finalPts.length; i++) {
        ctx.lineTo(finalPts[i].x - bounds.x, finalPts[i].y - bounds.y);
      }
      ctx.closePath();
      ctx.clip();
      ctx.drawImage(
        simulatedDesktop,
        bounds.x,
        bounds.y,
        bounds.width,
        bounds.height,
        0,
        0,
        bounds.width,
        bounds.height
      );
    }
    applyCapturedCanvas(
      out,
      { x: bounds.x, y: bounds.y },
      1,
      `Captured freeform lasso snip (${bounds.width} × ${bounds.height} px).`
    );
  };

  // Editor canvas pointer handlers
  const isPointInsideRuler = (pt: Point2D): boolean => isPointInsideRulerState(pt, ruler);

  const getEditorCoords = (
    e: React.PointerEvent<HTMLCanvasElement>,
    canvas: HTMLCanvasElement
  ): Point2D => {
    const rect = canvas.getBoundingClientRect();
    if (!baseCanvas || rect.width === 0 || rect.height === 0) {
      return { x: 0, y: 0 };
    }
    const pad = beautify.enabled ? Math.round(Math.max(8, Math.min(160, beautify.padding))) : 0;
    const fullW = baseCanvas.width + pad * 2;
    const fullH = baseCanvas.height + pad * 2;
    return {
      x: ((e.clientX - rect.left) / rect.width) * fullW - pad,
      y: ((e.clientY - rect.top) / rect.height) * fullH - pad,
    };
  };

  const submitPendingTextCallout = () => {
    const trimmed = pendingTextValue.trim();
    if (!pendingTextAnchor || !trimmed) {
      setPendingTextAnchor(null);
      setPendingTextValue('');
      return;
    }
    const fontSize = textCalloutFontSize(strokeWidth);
    const estW = Math.max(24, Math.round(trimmed.length * fontSize * 0.62));
    const estH = Math.max(18, Math.round(fontSize * 1.25));
    pushUndoSnapshot();
    setAnnotations((prev) => [
      ...prev,
      {
        id: `op-${Date.now()}`,
        tool: AnnotationTool.Text,
        color: inkColor,
        strokeWidth,
        points: [
          pendingTextAnchor,
          { x: pendingTextAnchor.x + estW, y: pendingTextAnchor.y + estH },
        ],
        text: trimmed,
      },
    ]);
    setPendingTextAnchor(null);
    setPendingTextValue('');
    setStatusMessage(`Added text callout "${trimmed}".`);
  };

  const onEditorPointerDown = (e: React.PointerEvent<HTMLCanvasElement>) => {
    const canvas = editorCanvasRef.current;
    if (!canvas || !baseCanvas) return;
    const pt = getEditorCoords(e, canvas);
    e.currentTarget.setPointerCapture(e.pointerId);

    if (isPointInsideRuler(pt)) {
      setDraggingRulerOffset({ x: pt.x - ruler.x, y: pt.y - ruler.y });
      return;
    }

    if (tool === AnnotationTool.Crop) {
      setCropDragStart(pt);
      setCropRect({ x: Math.round(pt.x), y: Math.round(pt.y), width: 1, height: 1 });
      return;
    }

    if (tool === AnnotationTool.Eraser) {
      const hitIdx = [...annotations].reverse().findIndex((op) => hitTestAnnotation(pt, op, 14));
      if (hitIdx !== -1) {
        const actualIdx = annotations.length - 1 - hitIdx;
        pushUndoSnapshot();
        setAnnotations((prev) => prev.filter((_, idx) => idx !== actualIdx));
        setStatusMessage('Erased stroke.');
      }
      return;
    }

    if (tool === AnnotationTool.Step) {
      pushUndoSnapshot();
      const nextNum = stepNumbers.size + 1;
      setAnnotations((prev) => [
        ...prev,
        {
          id: `op-${Date.now()}`,
          tool: AnnotationTool.Step,
          color: inkColor,
          strokeWidth,
          points: [pt],
        },
      ]);
      setStatusMessage(`Placed step badge #${nextNum}.`);
      return;
    }

    if (tool === AnnotationTool.Text) {
      setPendingTextAnchor(pt);
      setPendingTextValue('');
      return;
    }

    const snapped = snapPointToRuler(pt, ruler);
    setActiveOp({
      id: `op-${Date.now()}`,
      tool,
      color: inkColor,
      strokeWidth,
      points: [snapped],
    });
  };

  const onEditorPointerMove = (e: React.PointerEvent<HTMLCanvasElement>) => {
    const canvas = editorCanvasRef.current;
    if (!canvas || !baseCanvas) return;
    const pt = getEditorCoords(e, canvas);

    if (draggingRulerOffset) {
      setRuler((prev) => ({
        ...prev,
        x: pt.x - draggingRulerOffset.x,
        y: pt.y - draggingRulerOffset.y,
      }));
      return;
    }

    if (tool === AnnotationTool.Crop && cropDragStart) {
      setCropRect(normalizeRect(cropDragStart, pt, baseCanvas.width, baseCanvas.height));
      return;
    }

    if (tool === AnnotationTool.Eraser && e.buttons === 1) {
      const hitIdx = [...annotations].reverse().findIndex((op) => hitTestAnnotation(pt, op, 14));
      if (hitIdx !== -1) {
        const actualIdx = annotations.length - 1 - hitIdx;
        pushUndoSnapshot();
        setAnnotations((prev) => prev.filter((_, idx) => idx !== actualIdx));
      }
      return;
    }

    if (!activeOp) return;
    const snapped = snapPointToRuler(pt, ruler);
    if (activeOp.tool === AnnotationTool.Pen || activeOp.tool === AnnotationTool.Highlighter) {
      setActiveOp((prev) => (prev ? { ...prev, points: [...prev.points, snapped] } : null));
    } else {
      setActiveOp((prev) => (prev ? { ...prev, points: [prev.points[0], snapped] } : null));
    }
  };

  const onEditorPointerUp = () => {
    if (draggingRulerOffset) {
      setDraggingRulerOffset(null);
      return;
    }
    if (cropDragStart) {
      setCropDragStart(null);
      return;
    }
    if (activeOp) {
      const validShape =
        activeOp.tool === AnnotationTool.Pen ||
        activeOp.tool === AnnotationTool.Highlighter ||
        activeOp.points.length >= 2;
      if (validShape) {
        pushUndoSnapshot();
        setAnnotations((prev) => [...prev, activeOp]);
      }
      setActiveOp(null);
    }
  };

  const selectTool = (nextTool: AnnotationTool) => {
    setTool(nextTool);
    if (nextTool === AnnotationTool.Crop && baseCanvas) {
      const mx = Math.max(12, Math.round(baseCanvas.width * 0.1));
      const my = Math.max(12, Math.round(baseCanvas.height * 0.1));
      setCropRect({
        x: mx,
        y: my,
        width: Math.max(24, baseCanvas.width - mx * 2),
        height: Math.max(24, baseCanvas.height - my * 2),
      });
    } else {
      setCropRect(null);
    }
  };

  const applyCrop = () => {
    if (!baseCanvas || !cropRect || cropRect.width < 12 || cropRect.height < 12) {
      setStatusMessage('Select a crop region of at least 12 × 12 px.');
      return;
    }
    const flattened = buildUnframedFlattenedCanvas();
    if (!flattened) return;

    pushUndoSnapshot();
    const cropped = extractSubCanvas(
      flattened,
      cropRect.x,
      cropRect.y,
      cropRect.width,
      cropRect.height
    );
    setBaseCanvas(cropped);
    setCaptureOrigin((prev) =>
      prev ? { x: prev.x + cropRect.x, y: prev.y + cropRect.y } : null
    );
    setAnnotations([]);
    setCropRect(null);
    setTool(AnnotationTool.Pen);
    setStatusMessage(`Applied crop — new size ${cropped.width} × ${cropped.height} px.`);
  };

  const handleClearAllInk = () => {
    if (annotations.length === 0) return;
    pushUndoSnapshot();
    setAnnotations([]);
    setStatusMessage('Cleared all annotations.');
  };

  const handleFileUpload = (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = () => {
      const img = new Image();
      img.onload = () => {
        const c = document.createElement('canvas');
        c.width = img.naturalWidth;
        c.height = img.naturalHeight;
        const ctx = c.getContext('2d');
        if (ctx) {
          ctx.drawImage(img, 0, 0);
          setBaseCanvas(c);
          setCaptureOrigin(null);
          setCapturedFromDesktop(false);
          setAnnotations([]);
          setUndoStack([]);
          setRedoStack([]);
          setCropRect(null);
          setPendingTextAnchor(null);
          setQrResult(null);
          setQrCopyStatus(null);
          setOcrFallbackStatus(null);
          setZoom(1);
          setIsSettingsOpen(false);
          setStatusMessage(`Opened ${file.name} (${c.width} × ${c.height} px).`);
        }
      };
      img.src = String(reader.result);
    };
    reader.readAsDataURL(file);
    e.target.value = '';
  };

  const widthPx = baseCanvas?.width ?? 0;
  const heightPx = baseCanvas?.height ?? 0;
  const beautifiedDims = useMemo(
    () => computeBeautifiedDimensions(widthPx, heightPx, beautify),
    [widthPx, heightPx, beautify]
  );
  const editorDims = useMemo(
    () => computeSnipWindowDimensions(beautifiedDims.width, beautifiedDims.height, 1280, 820),
    [beautifiedDims.width, beautifiedDims.height]
  );

  const shortcutHint = printScreenEnabled
    ? `PrintScreen or ${formattedCustomShortcut}`
    : formattedCustomShortcut;

  const renderShortcutSettingsPopover = () => (
    <div
      role="dialog"
      aria-label="Capture keyboard shortcuts"
      className="absolute right-0 top-full mt-1.5 w-76 sm:w-80 rounded-xl bg-white border border-slate-200 shadow-xl p-3.5 z-30 text-xs text-left"
    >
      <div className="flex items-center justify-between gap-2 pb-2 mb-2.5 border-b border-slate-100">
        <div className="inline-flex items-center gap-1.5 font-semibold text-slate-800">
          <Keyboard className="w-3.5 h-3.5 text-blue-600 shrink-0" aria-hidden="true" />
          <span>Capture Shortcuts</span>
        </div>
        <button
          type="button"
          aria-label="Close shortcut settings"
          onClick={() => {
            setIsSettingsOpen(false);
            setIsRecordingShortcut(false);
            setShortcutError(null);
          }}
          className="p-0.5 text-slate-400 hover:text-slate-700 rounded cursor-pointer"
        >
          <X className="w-3.5 h-3.5" aria-hidden="true" />
        </button>
      </div>

      <div className="space-y-2.5">
        <label
          htmlFor="printscreen-shortcut-toggle"
          className="flex items-center justify-between gap-2 text-slate-700 cursor-pointer select-none"
        >
          <span>Bind PrintScreen key</span>
          <input
            id="printscreen-shortcut-toggle"
            type="checkbox"
            checked={printScreenEnabled}
            onChange={(e) => {
              const enabled = e.target.checked;
              setPrintScreenEnabled(enabled);
              setStatusMessage(
                enabled
                  ? 'PrintScreen capture shortcut enabled.'
                  : 'PrintScreen capture shortcut disabled.'
              );
            }}
            className="rounded border-slate-300 text-blue-600 focus:ring-blue-500 cursor-pointer"
          />
        </label>

        <div>
          <label
            htmlFor="custom-shortcut-select"
            className="block text-[11px] font-medium text-slate-500 mb-1"
          >
            Custom Capture Shortcut
          </label>
          <select
            id="custom-shortcut-select"
            aria-label="Custom Capture Shortcut"
            value={formattedCustomShortcut}
            onChange={(e) => {
              const parsed = parseShortcutString(e.target.value);
              if (parsed) {
                setCustomShortcut(parsed);
                setIsRecordingShortcut(false);
                setShortcutError(null);
                setStatusMessage(`Selected capture shortcut: ${formatShortcutBinding(parsed)}.`);
              }
            }}
            className="w-full px-2.5 py-1.5 text-xs font-mono font-medium text-slate-800 bg-slate-50 border border-slate-300 rounded-md hover:bg-slate-100 transition-colors cursor-pointer"
          >
            {!SHORTCUT_PRESETS.some(
              (preset) => formatShortcutBinding(preset.binding) === formattedCustomShortcut
            ) && (
              <option value={formattedCustomShortcut}>
                {formattedCustomShortcut} (Custom)
              </option>
            )}
            {SHORTCUT_PRESETS.map((preset) => {
              const val = formatShortcutBinding(preset.binding);
              return (
                <option key={val} value={val}>
                  {preset.label}
                </option>
              );
            })}
          </select>
        </div>

        <div className="flex items-center justify-between gap-2 pt-0.5">
          <button
            type="button"
            aria-pressed={isRecordingShortcut}
            onClick={() => {
              setShortcutError(null);
              setIsRecordingShortcut((prev) => {
                const next = !prev;
                setStatusMessage(
                  next
                    ? 'Press your desired key combination now (or Esc to cancel)…'
                    : 'Shortcut recording cancelled.'
                );
                return next;
              });
            }}
            className={`px-2.5 py-1 font-medium rounded-md border transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
              isRecordingShortcut
                ? 'bg-blue-600 text-white border-blue-600'
                : 'bg-white text-slate-700 border-slate-300 hover:bg-slate-50'
            }`}
          >
            {isRecordingShortcut ? 'Press keys… (Esc)' : 'Record Shortcut'}
          </button>

          {formattedCustomShortcut !== formatShortcutBinding(DEFAULT_CUSTOM_SHORTCUT) &&
            !isRecordingShortcut && (
              <button
                type="button"
                onClick={() => {
                  setCustomShortcut(DEFAULT_CUSTOM_SHORTCUT);
                  setShortcutError(null);
                  setStatusMessage(
                    `Reset custom shortcut to ${formatShortcutBinding(DEFAULT_CUSTOM_SHORTCUT)}.`
                  );
                }}
                className="text-slate-500 hover:text-slate-900 underline underline-offset-2 whitespace-nowrap shrink-0 cursor-pointer"
              >
                Reset default
              </button>
            )}
        </div>

        <div className="pt-2 border-t border-slate-100 space-y-2">
          <label
            htmlFor="autostart-bg-toggle"
            className="flex items-center justify-between gap-2 text-slate-700 cursor-pointer select-none"
          >
            <span>Start in background at login</span>
            <input
              id="autostart-bg-toggle"
              data-testid="autostart-toggle"
              type="checkbox"
              checked={autostartEnabled}
              onChange={(e) => {
                const enabled = e.target.checked;
                setAutostartEnabled(enabled);
                setStatusMessage(
                  enabled
                    ? 'Enabled XDG autostart (~/.config/autostart/snipclip.desktop).'
                    : 'Removed XDG autostart desktop entry.'
                );
              }}
              className="rounded border-slate-300 text-blue-600 focus:ring-blue-500 cursor-pointer"
            />
          </label>
          <div
            data-testid="autostart-desktop-path"
            className="text-[10px] font-mono text-slate-500 truncate"
          >
            ~/.config/autostart/snipclip.desktop ({autostartEnabled ? 'Exec=snipclip --background' : 'disabled'})
          </div>

          <label
            htmlFor="sni-tray-toggle"
            className="flex items-center justify-between gap-2 text-slate-700 cursor-pointer select-none"
          >
            <span>StatusNotifierItem tray indicator</span>
            <input
              id="sni-tray-toggle"
              data-testid="tray-indicator-toggle"
              type="checkbox"
              checked={trayIndicatorEnabled}
              onChange={(e) => {
                const enabled = e.target.checked;
                setTrayIndicatorEnabled(enabled);
                if (!enabled) setIsTrayMenuOpen(false);
                setStatusMessage(
                  enabled
                    ? 'GDBus StatusNotifierItem tray indicator active.'
                    : 'StatusNotifierItem tray indicator hidden.'
                );
              }}
              className="rounded border-slate-300 text-blue-600 focus:ring-blue-500 cursor-pointer"
            />
          </label>
        </div>

        <div className="pt-2 border-t border-slate-100 font-mono tabular-nums text-[11px] text-slate-500">
          {shortcutError ? (
            <span role="alert" className="font-sans text-red-600 font-medium">
              {shortcutError}
            </span>
          ) : (
            <span>
              Active:{' '}
              {printScreenEnabled
                ? `PrintScreen · ${formattedCustomShortcut}`
                : formattedCustomShortcut}
            </span>
          )}
        </div>
      </div>
    </div>
  );

  const formattedRecordTimer = `${String(Math.floor(recordingSeconds / 60)).padStart(2, '0')}:${String(
    recordingSeconds % 60
  ).padStart(2, '0')}`;

  const renderModeAndCaptureControls = (compact: boolean) => (
    <div className="flex items-center gap-1.5 min-w-0">
      {/* Compact Snip | Record Switch */}
      <div
        role="group"
        aria-label="Capture or record mode"
        className="inline-flex items-center p-0.5 bg-slate-100 border border-slate-200 rounded-md shrink-0"
      >
        <button
          type="button"
          data-testid="mode-toggle-snip"
          aria-pressed={workbenchMode === 'snip'}
          onClick={() => {
            if (!isRecordingScreen) setWorkbenchMode('snip');
          }}
          className={`px-1.5 py-1 text-[11px] font-semibold rounded transition-colors cursor-pointer ${
            workbenchMode === 'snip'
              ? 'bg-white text-blue-700 shadow-xs'
              : 'text-slate-600 hover:text-slate-900'
          }`}
        >
          Snip
        </button>
        <button
          type="button"
          data-testid="mode-toggle-record"
          aria-pressed={workbenchMode === 'record'}
          onClick={() => setWorkbenchMode('record')}
          className={`px-1.5 py-1 text-[11px] font-semibold rounded transition-colors cursor-pointer ${
            workbenchMode === 'record'
              ? 'bg-white text-rose-600 shadow-xs'
              : 'text-slate-600 hover:text-slate-900'
          }`}
        >
          Record
        </button>
      </div>

      {workbenchMode === 'snip' ? (
        <>
          <button
            type="button"
            onClick={startNewSnip}
            disabled={countdownLeft !== null}
            title={`Start a new snip (${shortcutHint})`}
            className="inline-flex items-center gap-1 px-2.5 py-1.5 text-xs font-semibold text-white bg-blue-600 rounded-md hover:bg-blue-700 disabled:opacity-60 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
          >
            <Plus className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
            <span>{countdownLeft !== null ? `${countdownLeft}s…` : 'New'}</span>
          </button>

          <label className="sr-only" htmlFor="snip-mode-select">
            Snipping Mode
          </label>
          <select
            id="snip-mode-select"
            aria-label="Snipping Mode"
            value={snipMode}
            onChange={(e) => setSnipMode(e.target.value as SnipMode)}
            className={`${
              compact ? 'px-1.5' : 'px-2'
            } py-1.5 text-xs font-medium text-slate-800 bg-slate-50 border border-slate-300 rounded-md hover:bg-slate-100 transition-colors cursor-pointer`}
          >
            <option value={SnipMode.Rectangle}>Rectangle</option>
            <option value={SnipMode.Window}>Window</option>
            <option value={SnipMode.Fullscreen}>Fullscreen</option>
            <option value={SnipMode.Freeform}>Freeform</option>
          </select>

          <label className="sr-only" htmlFor="snip-delay-select">
            Delay Timer
          </label>
          <select
            id="snip-delay-select"
            aria-label="Delay Timer"
            value={delaySeconds}
            onChange={(e) => setDelaySeconds(Number(e.target.value))}
            className={`${
              compact ? 'px-1.5' : 'px-2'
            } py-1.5 text-xs font-medium text-slate-800 bg-slate-50 border border-slate-300 rounded-md hover:bg-slate-100 transition-colors cursor-pointer`}
          >
            <option value={0}>No delay</option>
            <option value={3}>3s</option>
            <option value={5}>5s</option>
            <option value={10}>10s</option>
          </select>
        </>
      ) : (
        <>
          <label className="sr-only" htmlFor="record-format-select">
            Recording Format
          </label>
          <select
            id="record-format-select"
            data-testid="record-format-select"
            aria-label="Recording Format"
            disabled={isRecordingScreen}
            value={recordFormat}
            onChange={(e) => setRecordFormat(e.target.value as RecordFormat)}
            className="px-2 py-1.5 text-xs font-mono font-medium text-slate-800 bg-slate-50 border border-slate-300 rounded-md hover:bg-slate-100 disabled:opacity-60 transition-colors cursor-pointer"
          >
            <option value="mp4">.mp4</option>
            <option value="webm">.webm</option>
            <option value="gif">.gif</option>
          </select>

          {!isRecordingScreen ? (
            <button
              type="button"
              data-testid="start-record-button"
              onClick={handleStartRecording}
              className="inline-flex items-center gap-1 px-2.5 py-1.5 text-xs font-semibold text-white bg-rose-600 rounded-md hover:bg-rose-700 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
            >
              <Video className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
              <span>Record</span>
            </button>
          ) : (
            <div className="flex items-center gap-1.5">
              <span
                data-testid="recording-timer"
                className="px-2 py-1 text-xs font-mono font-semibold text-rose-700 bg-rose-50 border border-rose-200 rounded-md tabular-nums"
              >
                {formattedRecordTimer}
              </span>
              <button
                type="button"
                data-testid="stop-record-button"
                onClick={() => void handleStopAndSaveRecording()}
                className="inline-flex items-center gap-1 px-2.5 py-1.5 text-xs font-semibold text-white bg-slate-900 rounded-md hover:bg-slate-800 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
              >
                <SquareDot className="w-3.5 h-3.5 text-rose-400 shrink-0" aria-hidden="true" />
                <span>Stop &amp; Save</span>
              </button>
            </div>
          )}
        </>
      )}
    </div>
  );

  return (
    <section id="studio" className="pt-8 pb-12">
      <div className="max-w-[1280px] mx-auto px-6">
        <input
          ref={fileInputRef}
          type="file"
          accept="image/*"
          onChange={handleFileUpload}
          className="hidden"
          aria-label="Upload local image file"
        />

        {/* Intro Header */}
        <div className="flex flex-col lg:flex-row lg:items-end lg:justify-between gap-4 mb-6">
          <div>
            <h1 className="text-2xl sm:text-3xl font-bold tracking-tight text-slate-900 [text-wrap:balance]">
              Windows Snipping Tool for Debian Linux
            </h1>
            <p className="mt-1.5 text-sm sm:text-base text-slate-600 max-w-2xl">
              Native X11 and Wayland screenshot utility packaged as an installable{' '}
              <code className="font-mono text-xs text-slate-800">{debFilename}</code> release. Test
              all capture modes, delay timers, ruler snapping, redaction, and annotations live below.
            </p>
          </div>

          <div className="flex flex-wrap items-center gap-2 text-xs text-slate-500 font-mono tabular-nums relative">
            <span>Version {version}</span>
            <span aria-hidden="true">·</span>
            <span>Session: {sessionInfo.protocol.toUpperCase()}</span>
            <span aria-hidden="true">·</span>
            <span>{sessionInfo.desktopEnvironment}</span>
            {trayIndicatorEnabled && (
              <div className="relative">
                <button
                  type="button"
                  data-testid="tray-indicator-pill"
                  aria-expanded={isTrayMenuOpen}
                  onClick={() => setIsTrayMenuOpen((prev) => !prev)}
                  className="inline-flex items-center gap-1 px-2 py-0.5 rounded-full bg-slate-900 text-sky-300 text-[11px] font-semibold hover:bg-slate-800 transition-colors cursor-pointer"
                >
                  <Scissors className="w-3 h-3" aria-hidden="true" />
                  <span>SNI Tray</span>
                </button>
                {isTrayMenuOpen && (
                  <div
                    data-testid="tray-indicator-menu"
                    role="menu"
                    aria-label="StatusNotifierItem tray menu"
                    className="absolute right-0 top-full mt-1.5 w-44 rounded-lg bg-white border border-slate-200 shadow-xl py-1 z-40 font-sans text-xs text-slate-700"
                  >
                    <button
                      type="button"
                      role="menuitem"
                      data-testid="tray-action-new-snip"
                      onClick={() => {
                        setIsTrayMenuOpen(false);
                        triggerSnipCapture('StatusNotifierItem');
                      }}
                      className="w-full text-left px-3 py-1.5 hover:bg-slate-100 cursor-pointer"
                    >
                      New Snip
                    </button>
                    <button
                      type="button"
                      role="menuitem"
                      data-testid="tray-action-open-window"
                      onClick={() => {
                        setIsTrayMenuOpen(false);
                        setIsCapturing(false);
                        setStatusMessage('Restored SnipClip window from StatusNotifierItem tray.');
                      }}
                      className="w-full text-left px-3 py-1.5 hover:bg-slate-100 cursor-pointer"
                    >
                      Open Window
                    </button>
                    <button
                      type="button"
                      role="menuitem"
                      data-testid="tray-action-quit"
                      onClick={() => {
                        setIsTrayMenuOpen(false);
                        setTrayIndicatorEnabled(false);
                        handleResetToLauncher();
                        setStatusMessage('Quit background StatusNotifierItem tray session.');
                      }}
                      className="w-full text-left px-3 py-1.5 text-red-600 hover:bg-red-50 cursor-pointer"
                    >
                      Quit SnipClip
                    </button>
                  </div>
                )}
              </div>
            )}
          </div>
        </div>

        {/* Subtle Desktop Workspace Stage */}
        <div className="rounded-2xl border border-slate-200/90 bg-gradient-to-b from-slate-100 to-slate-200/60 px-4 py-8 sm:px-8 sm:py-10">
          {isCapturing ? (
            /* 1. Capture Overlay Mode with 8x Pixel Loupe & #HEX Picker */
            <CaptureOverlay
              simulatedDesktop={simulatedDesktop}
              snipMode={snipMode}
              onChangeMode={setSnipMode}
              onCancel={() => {
                setIsCapturing(false);
                setStatusMessage('Snip cancelled.');
              }}
              onCaptureRect={completeRectCapture}
              onCaptureWindow={completeWindowCapture}
              onCaptureFullscreen={completeFullscreenCapture}
              onCaptureFreeform={completeFreeformCapture}
              onColorCopied={(hex, succeeded) =>
                setStatusMessage(
                  succeeded
                    ? `Copied pixel color ${hex} to clipboard.`
                    : `Clipboard blocked — hovered pixel color is ${hex}.`
                )
              }
            />
          ) : !baseCanvas ? (
            /* 2. Compact Microsoft Snipping Tool Launcher Mode (460 × 200 px) */
            <div
              data-testid="snip-launcher-window"
              style={{
                width: '100%',
                maxWidth: `${LAUNCHER_WINDOW_WIDTH}px`,
                minHeight: `${LAUNCHER_WINDOW_HEIGHT}px`,
              }}
              className="mx-auto bg-white border border-slate-300 rounded-xl shadow-lg flex flex-col relative"
            >
              {/* Compact Title Bar (32px) */}
              <div className="h-8 px-3 bg-slate-100 border-b border-slate-200 rounded-t-xl flex items-center justify-between gap-2 text-xs">
                <div className="flex items-center gap-1.5 min-w-0">
                  <Scissors className="w-3.5 h-3.5 text-blue-600 shrink-0" aria-hidden="true" />
                  <span className="font-semibold text-slate-800 truncate">
                    SnipClip v{version}
                  </span>
                  <span
                    title={`Auto-detected via ${sessionInfo.detectionSource}`}
                    className="px-1.5 py-0.5 rounded bg-slate-200/85 text-[10px] font-mono font-semibold text-slate-700 shrink-0"
                  >
                    {sessionInfo.protocol.toUpperCase()}
                  </span>
                </div>
                <span className="text-[11px] font-mono tabular-nums text-slate-500 shrink-0">
                  {LAUNCHER_WINDOW_WIDTH}×{LAUNCHER_WINDOW_HEIGHT}
                </span>
              </div>

              {/* Compact Single-Row Windows 11 Command Bar (48px) */}
              <div className="h-12 px-2 bg-white border-b border-slate-200 flex items-center justify-between gap-1">
                {renderModeAndCaptureControls(true)}

                <div ref={settingsContainerRef} className="relative flex items-center gap-1 shrink-0">
                  <button
                    type="button"
                    aria-label="Open Image"
                    title="Open local image file"
                    onClick={() => fileInputRef.current?.click()}
                    className="p-1.5 text-slate-700 bg-white border border-slate-200 rounded-md hover:bg-slate-100 transition-colors cursor-pointer"
                  >
                    <FolderOpen className="w-4 h-4" aria-hidden="true" />
                  </button>

                  <button
                    type="button"
                    aria-label="Capture shortcut settings"
                    aria-expanded={isSettingsOpen}
                    title={`Capture shortcuts (${shortcutHint})`}
                    onClick={() => setIsSettingsOpen((prev) => !prev)}
                    className={`p-1.5 border rounded-md transition-colors cursor-pointer ${
                      isSettingsOpen
                        ? 'bg-slate-100 text-blue-600 border-slate-300'
                        : 'bg-white text-slate-700 border-slate-200 hover:bg-slate-100'
                    }`}
                  >
                    <MoreHorizontal className="w-4 h-4" aria-hidden="true" />
                  </button>

                  {isSettingsOpen && renderShortcutSettingsPopover()}
                </div>
              </div>

              {/* Compact Launcher Body (~118px -> 460 × 200 px total window frame) */}
              <div className="flex-1 min-h-[118px] px-4 py-3 flex flex-col items-center justify-center text-center bg-slate-50/70 rounded-b-xl">
                <p className="text-xs font-medium text-slate-700">
                  {isRecordingScreen
                    ? `Recording ${recordFormat.toUpperCase()} (${formattedRecordTimer}) — click Stop & Save`
                    : countdownLeft !== null
                      ? `Capturing ${snipMode} snip in ${countdownLeft}s… (Esc to cancel)`
                      : workbenchMode === 'record'
                        ? `Choose .mp4, .webm, or .gif and click Record`
                        : "Press PrintScreen or click '+ New' to snip"}
                </p>
                <button
                  type="button"
                  onClick={handleLoadSampleWindow}
                  className="mt-2 text-[11px] font-medium text-blue-600 hover:text-blue-800 underline underline-offset-2 cursor-pointer"
                >
                  Load sample window snip
                </button>
              </div>
            </div>
          ) : (
            /* 3. Dynamic Editor Mode (Sized Naturally to Captured Snip) */
            <div
              data-testid="snip-editor-window"
              style={{ width: '100%', maxWidth: `${editorDims.width}px` }}
              className="mx-auto bg-white border border-slate-300 rounded-xl shadow-lg flex flex-col relative transition-[max-width] duration-150"
            >
              {/* Compact Editor Title Bar */}
              <div className="px-3 py-1.5 bg-slate-100 border-b border-slate-200 rounded-t-xl flex items-center justify-between gap-2 text-xs">
                <div className="flex items-center gap-2 min-w-0">
                  <Scissors className="w-3.5 h-3.5 text-blue-600 shrink-0" aria-hidden="true" />
                  <span className="font-semibold text-slate-800 truncate">
                    SnipClip v{version}
                  </span>
                  <span
                    title={`Auto-detected via ${sessionInfo.detectionSource}`}
                    className="px-1.5 py-0.5 rounded bg-slate-200/85 text-[10px] font-mono font-semibold text-slate-700 shrink-0"
                  >
                    {sessionInfo.protocol.toUpperCase()}
                  </span>
                  <span className="hidden sm:inline text-[11px] font-mono tabular-nums text-slate-500">
                    {widthPx}×{heightPx}px
                  </span>
                </div>

                <div className="flex items-center gap-2 shrink-0">
                  <span className="hidden md:inline text-[11px] font-mono tabular-nums text-slate-400">
                    {editorDims.width}×{editorDims.height}
                  </span>
                  <button
                    type="button"
                    aria-label="Close snip"
                    title="Close snip and return to compact 460×200 launcher"
                    onClick={handleResetToLauncher}
                    className="inline-flex items-center gap-1 px-2 py-0.5 text-[11px] font-medium text-slate-600 hover:text-slate-900 bg-white border border-slate-200 rounded hover:bg-slate-50 transition-colors cursor-pointer"
                  >
                    <X className="w-3 h-3" aria-hidden="true" />
                    <span>Close snip</span>
                  </button>
                </div>
              </div>

              {/* Sleek Windows 11 Editor Command & Annotation Header */}
              <div className="flex flex-wrap items-center justify-between gap-1.5 px-2.5 py-2 bg-white border-b border-slate-200">
                {/* Capture & Record Controls */}
                {renderModeAndCaptureControls(false)}

                {/* Annotation Tool Strip */}
                <div
                  role="toolbar"
                  aria-label="Annotation tools"
                  className="flex flex-wrap items-center gap-0.5 p-0.5 bg-slate-100 rounded-lg"
                >
                  {(
                    [
                      { id: AnnotationTool.Pen, label: 'Pen', Icon: PenTool },
                      { id: AnnotationTool.Highlighter, label: 'Highlighter', Icon: Highlighter },
                      { id: AnnotationTool.Eraser, label: 'Eraser', Icon: Eraser },
                      { id: AnnotationTool.Rect, label: 'Rectangle', Icon: Square },
                      { id: AnnotationTool.Ellipse, label: 'Ellipse', Icon: Circle },
                      { id: AnnotationTool.Line, label: 'Line', Icon: Minus },
                      { id: AnnotationTool.Arrow, label: 'Arrow', Icon: ArrowUpRight },
                      { id: AnnotationTool.Text, label: 'Text', Icon: Type, testId: 'tool-text-button' },
                      { id: AnnotationTool.Step, label: 'Step Badge', Icon: ListOrdered, testId: 'tool-step-button' },
                      { id: AnnotationTool.Redact, label: 'Redact', Icon: EyeOff },
                      { id: AnnotationTool.Pixelate, label: 'Pixelate', Icon: Grid },
                      { id: AnnotationTool.Crop, label: 'Crop', Icon: Crop },
                    ] as ReadonlyArray<{
                      id: AnnotationTool;
                      label: string;
                      Icon: React.ComponentType<{ className?: string; 'aria-hidden'?: boolean }>;
                      testId?: string;
                    }>
                  ).map(({ id, label, Icon, testId }) => {
                    const active = !isCapturing && tool === id;
                    return (
                      <button
                        key={id}
                        type="button"
                        data-testid={testId}
                        title={label}
                        aria-label={label}
                        aria-pressed={active}
                        onClick={() => selectTool(id)}
                        className={`inline-flex items-center justify-center p-1.5 text-xs font-medium rounded-md transition-colors shrink-0 cursor-pointer ${
                          active
                            ? 'bg-white text-blue-700 shadow-xs'
                            : 'text-slate-600 hover:text-slate-900'
                        }`}
                      >
                        <Icon className="w-3.5 h-3.5 shrink-0" aria-hidden={true} />
                      </button>
                    );
                  })}

                  <button
                    type="button"
                    title="Toggle Ruler"
                    aria-label="Toggle Ruler"
                    aria-pressed={ruler.visible}
                    onClick={() => setRuler((prev) => ({ ...prev, visible: !prev.visible }))}
                    className={`inline-flex items-center justify-center p-1.5 text-xs font-medium rounded-md transition-colors shrink-0 cursor-pointer ${
                      ruler.visible
                        ? 'bg-white text-blue-700 shadow-xs'
                        : 'text-slate-600 hover:text-slate-900'
                    }`}
                  >
                    <Ruler className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
                  </button>
                </div>

                {/* History, OCR/QR/Pin, Export, & Shortcut Popover Actions */}
                <div ref={settingsContainerRef} className="relative flex flex-wrap items-center gap-1">
                  <button
                    type="button"
                    aria-label="Undo"
                    title="Undo (Ctrl+Z)"
                    disabled={undoStack.length === 0}
                    onClick={handleUndo}
                    className="p-1.5 text-slate-700 bg-white border border-slate-200 rounded-md hover:bg-slate-50 disabled:opacity-40 transition-colors cursor-pointer"
                  >
                    <Undo2 className="w-3.5 h-3.5" aria-hidden="true" />
                  </button>
                  <button
                    type="button"
                    aria-label="Redo"
                    title="Redo (Ctrl+Y)"
                    disabled={redoStack.length === 0}
                    onClick={handleRedo}
                    className="p-1.5 text-slate-700 bg-white border border-slate-200 rounded-md hover:bg-slate-50 disabled:opacity-40 transition-colors cursor-pointer"
                  >
                    <Redo2 className="w-3.5 h-3.5" aria-hidden="true" />
                  </button>

                  {/* Text Actions (Offline OCR + Auto-Redact) */}
                  <div ref={textActionsContainerRef} className="relative">
                    <button
                      type="button"
                      data-testid="text-actions-toggle"
                      aria-expanded={isTextActionsOpen}
                      title="Offline Text Actions (OCR Copy & Sensitive Auto-Redact)"
                      onClick={() => setIsTextActionsOpen((prev) => !prev)}
                      className={`inline-flex items-center gap-1 px-2 py-1.5 text-xs font-medium border rounded-md transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
                        isTextActionsOpen
                          ? 'bg-blue-50 text-blue-700 border-blue-300'
                          : 'bg-white text-slate-700 border-slate-300 hover:bg-slate-50'
                      }`}
                    >
                      <FileText className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
                      <span>Text Actions</span>
                    </button>

                    {isTextActionsOpen && (
                      <div
                        data-testid="text-actions-menu"
                        role="dialog"
                        aria-label="Offline Text Actions"
                        className="absolute right-0 top-full mt-1.5 w-64 rounded-xl bg-white border border-slate-200 shadow-xl p-2.5 z-30 text-xs space-y-1.5"
                      >
                        <button
                          type="button"
                          data-testid="ocr-copy-all-button"
                          onClick={() => void handleOcrCopyAllText()}
                          className="w-full text-left px-2.5 py-1.5 rounded-md font-medium text-slate-800 hover:bg-slate-100 cursor-pointer"
                        >
                          Copy All Text
                        </button>
                        <button
                          type="button"
                          data-testid="ocr-auto-redact-button"
                          onClick={handleOcrAutoRedact}
                          className="w-full text-left px-2.5 py-1.5 rounded-md font-medium text-slate-800 hover:bg-slate-100 cursor-pointer"
                        >
                          Auto-Redact Sensitive Text
                        </button>
                        {ocrFallbackStatus && (
                          <div
                            data-testid="ocr-fallback-status"
                            role="status"
                            className="px-2 py-1.5 rounded bg-slate-50 border border-slate-200 text-[11px] text-slate-700 break-words"
                          >
                            {ocrFallbackStatus}
                          </div>
                        )}
                      </div>
                    )}
                  </div>

                  <button
                    type="button"
                    data-testid="scan-qr-button"
                    title="Scan QR Code"
                    onClick={handleScanQr}
                    className="inline-flex items-center gap-1 px-2 py-1.5 text-xs font-medium text-slate-800 bg-white border border-slate-300 rounded-md hover:bg-slate-50 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
                  >
                    <QrCode className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
                    <span>Scan QR</span>
                  </button>

                  <button
                    type="button"
                    data-testid="pin-snip-button"
                    title="Pin Always-on-Top (Ctrl+P)"
                    onClick={handlePinSnip}
                    className="inline-flex items-center gap-1 px-2 py-1.5 text-xs font-medium text-slate-800 bg-white border border-slate-300 rounded-md hover:bg-slate-50 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
                  >
                    <Pin className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
                    <span>Pin</span>
                  </button>

                  <button
                    type="button"
                    data-testid="copy-snip-button"
                    title="Copy PNG to clipboard (Ctrl+C)"
                    onClick={() => void handleCopySnip()}
                    className="inline-flex items-center gap-1 px-2.5 py-1.5 text-xs font-medium text-slate-800 bg-white border border-slate-300 rounded-md hover:bg-slate-50 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
                  >
                    {copyFeedback ? (
                      <Check className="w-3.5 h-3.5 text-emerald-600 shrink-0" aria-hidden="true" />
                    ) : (
                      <Copy className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
                    )}
                    <span>{copyFeedback ? 'Copied' : 'Copy'}</span>
                  </button>

                  <div
                    role="group"
                    aria-label="Export format"
                    className="inline-flex items-center p-0.5 bg-slate-100 rounded-md text-[11px] font-semibold"
                  >
                    {(
                      [
                        { id: 'png', label: 'PNG' },
                        { id: 'jpeg', label: 'JPEG' },
                      ] as const
                    ).map((fmt) => (
                      <button
                        key={fmt.id}
                        type="button"
                        aria-label={`Export as ${fmt.label}`}
                        aria-pressed={exportFormat === fmt.id}
                        onClick={() => setExportFormat(fmt.id)}
                        className={`px-1.5 py-1 rounded transition-colors cursor-pointer ${
                          exportFormat === fmt.id
                            ? 'bg-white text-blue-700 shadow-xs'
                            : 'text-slate-600 hover:text-slate-900'
                        }`}
                      >
                        {fmt.label}
                      </button>
                    ))}
                  </div>

                  <button
                    type="button"
                    data-testid="save-snip-button"
                    title={`Save ${exportFormat === 'jpeg' ? 'JPEG' : 'PNG'} (Ctrl+S)`}
                    onClick={handleSaveImage}
                    className="inline-flex items-center gap-1 px-2.5 py-1.5 text-xs font-medium text-slate-800 bg-white border border-slate-300 rounded-md hover:bg-slate-50 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
                  >
                    <Download className="w-3.5 h-3.5 shrink-0" aria-hidden="true" />
                    <span>{exportFormat === 'jpeg' ? 'Save JPEG' : 'Save PNG'}</span>
                  </button>

                  <button
                    type="button"
                    aria-label="Open Image"
                    title="Open local image file"
                    onClick={() => fileInputRef.current?.click()}
                    className="p-1.5 text-slate-700 bg-white border border-slate-200 rounded-md hover:bg-slate-50 transition-colors cursor-pointer"
                  >
                    <FolderOpen className="w-3.5 h-3.5" aria-hidden="true" />
                  </button>

                  <button
                    type="button"
                    aria-label="Capture shortcut settings"
                    aria-expanded={isSettingsOpen}
                    title={`Capture shortcuts (${shortcutHint})`}
                    onClick={() => setIsSettingsOpen((prev) => !prev)}
                    className={`p-1.5 border rounded-md transition-colors cursor-pointer ${
                      isSettingsOpen
                        ? 'bg-slate-100 text-blue-600 border-slate-300'
                        : 'bg-white text-slate-700 border-slate-200 hover:bg-slate-50'
                    }`}
                  >
                    <MoreHorizontal className="w-3.5 h-3.5" aria-hidden="true" />
                  </button>

                  {isSettingsOpen && renderShortcutSettingsPopover()}
                </div>
              </div>

              {/* Compact Ink Style, Beautify, Ruler Angle, & Zoom Sub-Strip */}
              <div className="flex flex-wrap items-center justify-between gap-2.5 px-3 py-1.5 bg-slate-50 border-b border-slate-200 text-xs">
                <div className="flex flex-wrap items-center gap-3">
                  {/* Color Swatches */}
                  <div className="flex items-center gap-1.5" role="group" aria-label="Ink color">
                    {INK_COLORS.map((c) => (
                      <button
                        key={c.hex}
                        type="button"
                        aria-label={`Select ${c.name} ink`}
                        onClick={() => setInkColor(c.hex)}
                        className={`w-4 h-4 rounded-full transition-transform cursor-pointer ${c.swatchClass} ${
                          inkColor === c.hex
                            ? 'ring-2 ring-offset-1 ring-blue-600 scale-110'
                            : 'hover:scale-105'
                        }`}
                      />
                    ))}
                  </div>

                  {/* Stroke Width */}
                  <div className="flex items-center gap-1.5">
                    <label htmlFor="stroke-width-range" className="text-slate-500 font-medium">
                      Size
                    </label>
                    <input
                      id="stroke-width-range"
                      type="range"
                      min={1}
                      max={14}
                      value={strokeWidth}
                      onChange={(e) => setStrokeWidth(Number(e.target.value))}
                      className="w-16 accent-blue-600 cursor-pointer"
                    />
                    <span className="font-mono tabular-nums text-slate-700 w-6">
                      {strokeWidth}px
                    </span>
                  </div>

                  {/* Beautify Presentation Frame Controls */}
                  <div className="flex items-center gap-1.5 pl-2 border-l border-slate-200">
                    <button
                      type="button"
                      data-testid="beautify-toggle-button"
                      aria-pressed={beautify.enabled}
                      onClick={() =>
                        setBeautify((prev) => ({ ...prev, enabled: !prev.enabled }))
                      }
                      className={`inline-flex items-center gap-1 px-2 py-0.5 rounded border text-[11px] font-medium transition-colors cursor-pointer ${
                        beautify.enabled
                          ? 'bg-blue-600 text-white border-blue-600'
                          : 'bg-white text-slate-700 border-slate-300 hover:bg-slate-100'
                      }`}
                    >
                      <Sparkles className="w-3 h-3" aria-hidden="true" />
                      <span>Beautify</span>
                    </button>

                    <select
                      data-testid="beautify-style-select"
                      aria-label="Beautify backdrop style"
                      value={beautify.style}
                      onChange={(e) =>
                        setBeautify((prev) => ({
                          ...prev,
                          style: e.target.value as BeautifyStyle,
                        }))
                      }
                      className="px-1.5 py-0.5 text-[11px] bg-white border border-slate-300 rounded text-slate-700 cursor-pointer"
                    >
                      <option value="ocean">Ocean</option>
                      <option value="sunset">Sunset</option>
                      <option value="slate">Slate</option>
                      <option value="mint">Mint</option>
                    </select>

                    <input
                      data-testid="beautify-padding-range"
                      aria-label="Beautify padding"
                      type="range"
                      min={8}
                      max={160}
                      value={beautify.padding}
                      onChange={(e) =>
                        setBeautify((prev) => ({
                          ...prev,
                          padding: Number(e.target.value),
                        }))
                      }
                      className="w-14 accent-blue-600 cursor-pointer"
                    />
                  </div>

                  {/* Ruler Angle Controls when Ruler is active */}
                  {ruler.visible && (
                    <div className="flex items-center gap-1.5 pl-2 border-l border-slate-200">
                      <label htmlFor="ruler-angle-range" className="text-slate-600 font-medium">
                        Angle
                      </label>
                      <input
                        id="ruler-angle-range"
                        type="range"
                        min={0}
                        max={179}
                        value={ruler.angleDeg}
                        onChange={(e) =>
                          setRuler((prev) => ({ ...prev, angleDeg: Number(e.target.value) }))
                        }
                        className="w-20 accent-blue-600 cursor-pointer"
                      />
                      <span className="font-mono tabular-nums text-slate-800 w-8">
                        {ruler.angleDeg}°
                      </span>
                      <button
                        type="button"
                        onClick={() => setRuler((prev) => ({ ...prev, angleDeg: 0 }))}
                        className="px-1.5 py-0.5 text-[11px] text-slate-600 hover:text-slate-900 bg-white border border-slate-200 rounded whitespace-nowrap shrink-0 cursor-pointer"
                      >
                        0°
                      </button>
                    </div>
                  )}

                  {/* Clear All Ink */}
                  {annotations.length > 0 && (
                    <button
                      type="button"
                      onClick={handleClearAllInk}
                      className="inline-flex items-center gap-1 text-slate-600 hover:text-red-600 font-medium transition-colors whitespace-nowrap shrink-0 cursor-pointer"
                    >
                      <Trash2 className="w-3.5 h-3.5" aria-hidden="true" />
                      <span>Clear ({annotations.length})</span>
                    </button>
                  )}
                </div>

                {/* Zoom Controls */}
                <div className="flex items-center gap-1 font-mono tabular-nums">
                  <button
                    type="button"
                    aria-label="Zoom out"
                    onClick={() => setZoom((z) => clampZoom(z - ZOOM_STEP))}
                    disabled={zoom <= MIN_EDITOR_ZOOM}
                    className="p-0.5 text-slate-600 hover:text-slate-900 rounded cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
                  >
                    <ZoomOut className="w-3.5 h-3.5" aria-hidden="true" />
                  </button>
                  <span
                    data-testid="editor-zoom-level"
                    title="Ctrl + Wheel to zoom (25%–400%)"
                    className="text-slate-700 w-10 text-center"
                  >
                    {Math.round(zoom * 100)}%
                  </span>
                  <button
                    type="button"
                    aria-label="Zoom in"
                    onClick={() => setZoom((z) => clampZoom(z + ZOOM_STEP))}
                    disabled={zoom >= MAX_EDITOR_ZOOM}
                    className="p-0.5 text-slate-600 hover:text-slate-900 rounded cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
                  >
                    <ZoomIn className="w-3.5 h-3.5" aria-hidden="true" />
                  </button>
                  {zoom !== 1 && (
                    <button
                      type="button"
                      aria-label="Reset zoom to 100%"
                      onClick={() => setZoom(1)}
                      className="p-0.5 text-slate-500 hover:text-slate-900 rounded cursor-pointer"
                    >
                      <RotateCcw className="w-3.5 h-3.5" aria-hidden="true" />
                    </button>
                  )}
                </div>
              </div>

              {/* Contextual Crop Action Bar */}
              {tool === AnnotationTool.Crop && cropRect && (
                <div className="flex flex-wrap items-center justify-between gap-2 px-3 py-2 bg-blue-50 border-b border-blue-200 text-xs">
                  <div className="text-blue-950 font-medium font-mono tabular-nums">
                    Crop: {cropRect.width} × {cropRect.height} px (at {cropRect.x}, {cropRect.y})
                  </div>
                  <div className="flex items-center gap-1.5">
                    <button
                      type="button"
                      onClick={applyCrop}
                      className="px-2.5 py-1 font-semibold text-white bg-blue-600 rounded hover:bg-blue-700 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
                    >
                      Apply Crop
                    </button>
                    <button
                      type="button"
                      onClick={() => {
                        setCropRect(null);
                        setTool(AnnotationTool.Pen);
                      }}
                      className="px-2.5 py-1 font-medium text-slate-700 bg-white border border-slate-300 rounded hover:bg-slate-50 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
                    >
                      Cancel Crop
                    </button>
                  </div>
                </div>
              )}

              {/* Contextual QR Scan Result Bar */}
              {qrResult && (
                <div
                  data-testid="qr-scan-result"
                  className="flex flex-wrap items-center justify-between gap-2 px-3 py-2 bg-emerald-50 border-b border-emerald-200 text-xs"
                >
                  <div className="flex items-center gap-2 min-w-0">
                    <QrCode className="w-3.5 h-3.5 text-emerald-700 shrink-0" aria-hidden="true" />
                    <span
                      data-testid="qr-decoded-text"
                      className="font-mono text-emerald-950 truncate"
                    >
                      {qrResult.found
                        ? qrResult.payload
                        : 'No QR code detected in the current snip.'}
                    </span>
                  </div>
                  <div className="flex items-center gap-2 shrink-0">
                    {qrResult.found && (
                      <button
                        type="button"
                        data-testid="qr-copy-button"
                        onClick={() => void handleCopyQrPayload()}
                        className="px-2.5 py-1 font-semibold text-white bg-emerald-700 rounded hover:bg-emerald-800 transition-colors cursor-pointer"
                      >
                        Copy QR
                      </button>
                    )}
                    {qrCopyStatus && (
                      <span
                        data-testid="qr-copy-fallback"
                        role="status"
                        className="text-[11px] text-emerald-900"
                      >
                        {qrCopyStatus}
                      </span>
                    )}
                    <button
                      type="button"
                      aria-label="Dismiss QR result"
                      onClick={() => {
                        setQrResult(null);
                        setQrCopyStatus(null);
                      }}
                      className="p-0.5 text-emerald-700 hover:text-emerald-950 cursor-pointer"
                    >
                      <X className="w-3.5 h-3.5" aria-hidden="true" />
                    </button>
                  </div>
                </div>
              )}

              {/* Editor Canvas Viewport */}
              <div
                style={{
                  minHeight: '220px',
                  maxHeight: `${Math.max(260, editorDims.height - 120)}px`,
                }}
                className="bg-slate-100/90 overflow-auto p-4 flex"
              >
                <div className="relative m-auto shrink-0 shadow-sm border border-slate-300 bg-white">
                  <canvas
                    ref={editorCanvasRef}
                    data-testid="snip-editor-canvas"
                    data-width={widthPx}
                    data-height={heightPx}
                    data-annotations={annotations.length}
                    data-zoom={zoom}
                    data-beautify={beautify.enabled ? 'true' : 'false'}
                    onPointerDown={onEditorPointerDown}
                    onPointerMove={onEditorPointerMove}
                    onPointerUp={onEditorPointerUp}
                    className="max-w-none block cursor-crosshair touch-none"
                  />

                  {pendingTextAnchor && (
                    <div
                      data-testid="text-callout-popover"
                      role="dialog"
                      aria-label="Add text callout"
                      className="absolute left-3 top-3 z-20 flex items-center gap-1.5 p-2 rounded-lg bg-white border border-slate-300 shadow-xl text-xs"
                    >
                      <input
                        ref={textCalloutInputRef}
                        data-testid="text-callout-input"
                        type="text"
                        value={pendingTextValue}
                        onChange={(e) => setPendingTextValue(e.target.value)}
                        onKeyDown={(e) => {
                          if (e.key === 'Enter') {
                            e.preventDefault();
                            submitPendingTextCallout();
                          } else if (e.key === 'Escape') {
                            e.preventDefault();
                            setPendingTextAnchor(null);
                            setPendingTextValue('');
                          }
                        }}
                        placeholder="Type callout text…"
                        className="px-2 py-1 text-xs border border-slate-300 rounded text-slate-900 w-44 focus:outline-2 focus:outline-blue-600"
                      />
                      <button
                        type="button"
                        data-testid="text-callout-submit"
                        onClick={submitPendingTextCallout}
                        className="px-2 py-1 font-semibold text-white bg-blue-600 rounded hover:bg-blue-700 cursor-pointer"
                      >
                        Add
                      </button>
                      <button
                        type="button"
                        data-testid="text-callout-cancel"
                        onClick={() => {
                          setPendingTextAnchor(null);
                          setPendingTextValue('');
                        }}
                        className="px-2 py-1 font-medium text-slate-600 bg-slate-100 rounded hover:bg-slate-200 cursor-pointer"
                      >
                        Cancel
                      </button>
                    </div>
                  )}
                </div>
              </div>

              {/* Slim Editor Status Footer */}
              <div className="flex flex-wrap items-center justify-between gap-2 px-3 py-1.5 bg-white border-t border-slate-200 rounded-b-xl text-[11px] text-slate-500">
                <span className="truncate max-w-[65%]">{statusMessage}</span>
                <div className="flex items-center gap-1.5 font-mono tabular-nums shrink-0">
                  <span>
                    {widthPx} × {heightPx} px
                  </span>
                  <span aria-hidden="true">·</span>
                  <span>{annotations.length} ink</span>
                </div>
              </div>
            </div>
          )}

          {pinnedSnip && (
            <PinnedSnipCard
              pinned={pinnedSnip}
              onUpdate={(updater) => setPinnedSnip((prev) => (prev ? updater(prev) : null))}
              onCopy={handleCopySnip}
              onClose={() => {
                setPinnedSnip(null);
                setStatusMessage('Unpinned floating reference card.');
              }}
            />
          )}
        </div>
      </div>
    </section>
  );
};
