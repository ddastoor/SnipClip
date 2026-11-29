import {
  AnnotationOperation,
  BeautifyConfig,
  BeautifyStyle,
  computeBeautifiedDimensions,
  formatHexRgb,
  getContrastingTextColor,
  stepBadgeRadius,
  textCalloutFontSize,
} from './snipEngine';

export type RecordFormat = 'mp4' | 'webm' | 'gif';

const BEAUTIFY_GRADIENTS: Record<BeautifyStyle, [string, string, string]> = {
  ocean: ['#0ea5e9', '#2563eb', '#1e1b4b'],
  sunset: ['#f97316', '#ec4899', '#6d28d9'],
  slate: ['#334155', '#1e293b', '#0f172a'],
  mint: ['#10b981', '#06b6d4', '#0f766e'],
};

function traceRoundedRect(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  w: number,
  h: number,
  radius: number
): void {
  const r = Math.max(0, Math.min(radius, Math.min(w, h) / 2));
  ctx.beginPath();
  ctx.moveTo(x + r, y);
  ctx.lineTo(x + w - r, y);
  ctx.quadraticCurveTo(x + w, y, x + w, y + r);
  ctx.lineTo(x + w, y + h - r);
  ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h);
  ctx.lineTo(x + r, y + h);
  ctx.quadraticCurveTo(x, y + h, x, y + h - r);
  ctx.lineTo(x, y + r);
  ctx.quadraticCurveTo(x, y, x + r, y);
  ctx.closePath();
}

export function drawTextAnnotation(
  ctx: CanvasRenderingContext2D,
  op: AnnotationOperation
): void {
  const text = op.text?.trim();
  if (!text || op.points.length === 0) return;

  const anchor = op.points[0];
  const fontSize = textCalloutFontSize(op.strokeWidth);

  ctx.save();
  ctx.font = `600 ${fontSize}px "Plus Jakarta Sans", system-ui, sans-serif`;
  ctx.textBaseline = 'top';
  ctx.textAlign = 'left';

  // Subtle contrast outline so text stays crisp over light or dark regions
  ctx.lineWidth = Math.max(2, Math.round(fontSize * 0.16));
  ctx.lineJoin = 'round';
  ctx.strokeStyle =
    getContrastingTextColor(op.color) === '#0f172a'
      ? 'rgba(15, 23, 42, 0.72)'
      : 'rgba(255, 255, 255, 0.85)';
  ctx.strokeText(text, anchor.x, anchor.y);

  ctx.fillStyle = op.color;
  ctx.fillText(text, anchor.x, anchor.y);
  ctx.restore();
}

export function drawStepBadgeAnnotation(
  ctx: CanvasRenderingContext2D,
  op: AnnotationOperation,
  stepNumber: number
): void {
  if (op.points.length === 0) return;

  const center = op.points[0];
  const radius = stepBadgeRadius(op.strokeWidth);
  const label = String(Math.max(1, stepNumber));
  const textColor = getContrastingTextColor(op.color);

  ctx.save();
  ctx.shadowColor = 'rgba(15, 23, 42, 0.25)';
  ctx.shadowBlur = 6;
  ctx.shadowOffsetY = 2;

  ctx.beginPath();
  ctx.arc(center.x, center.y, radius, 0, Math.PI * 2);
  ctx.fillStyle = op.color;
  ctx.fill();

  ctx.shadowColor = 'transparent';
  ctx.lineWidth = 2;
  ctx.strokeStyle = textColor === '#0f172a' ? 'rgba(15, 23, 42, 0.28)' : 'rgba(255, 255, 255, 0.9)';
  ctx.stroke();

  const fontSize = Math.max(11, Math.round(radius * 1.05));
  ctx.font = `700 ${fontSize}px "Plus Jakarta Sans", system-ui, sans-serif`;
  ctx.fillStyle = textColor;
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillText(label, center.x, center.y + 0.5);
  ctx.restore();
}

export function renderBeautifiedCanvas(
  source: HTMLCanvasElement,
  cfg: BeautifyConfig
): HTMLCanvasElement {
  const dims = computeBeautifiedDimensions(source.width, source.height, cfg);
  const out = document.createElement('canvas');
  out.width = Math.max(1, dims.width);
  out.height = Math.max(1, dims.height);
  const ctx = out.getContext('2d');
  if (!ctx) return out;

  if (!cfg.enabled) {
    ctx.drawImage(source, 0, 0);
    return out;
  }

  const pad = Math.round(Math.max(8, Math.min(160, cfg.padding)));
  const radius = Math.max(0, Math.min(36, cfg.cornerRadius));
  const [c0, c1, c2] = BEAUTIFY_GRADIENTS[cfg.style] ?? BEAUTIFY_GRADIENTS.ocean;

  const grad = ctx.createLinearGradient(0, 0, out.width, out.height);
  grad.addColorStop(0, c0);
  grad.addColorStop(0.52, c1);
  grad.addColorStop(1, c2);
  ctx.fillStyle = grad;
  ctx.fillRect(0, 0, out.width, out.height);

  // Soft outer drop shadow beneath the rounded snip frame
  ctx.save();
  ctx.shadowColor = 'rgba(15, 23, 42, 0.42)';
  ctx.shadowBlur = Math.max(16, Math.round(pad * 0.7));
  ctx.shadowOffsetX = 0;
  ctx.shadowOffsetY = Math.max(6, Math.round(pad * 0.25));
  traceRoundedRect(ctx, pad, pad, source.width, source.height, radius);
  ctx.fillStyle = '#ffffff';
  ctx.fill();
  ctx.restore();

  // Clip inner snip with rounded corners
  ctx.save();
  traceRoundedRect(ctx, pad, pad, source.width, source.height, radius);
  ctx.clip();
  ctx.drawImage(source, pad, pad);
  ctx.restore();

  // Crisp hairline highlight border
  ctx.save();
  traceRoundedRect(ctx, pad, pad, source.width, source.height, radius);
  ctx.strokeStyle = 'rgba(255, 255, 255, 0.35)';
  ctx.lineWidth = 1;
  ctx.stroke();
  ctx.restore();

  return out;
}

export function sampleCanvasPixelHex(
  canvas: HTMLCanvasElement,
  x: number,
  y: number
): string {
  const ctx = canvas.getContext('2d');
  if (!ctx || canvas.width <= 0 || canvas.height <= 0) {
    return '#000000';
  }
  const px = Math.max(0, Math.min(canvas.width - 1, Math.floor(x)));
  const py = Math.max(0, Math.min(canvas.height - 1, Math.floor(y)));
  try {
    const data = ctx.getImageData(px, py, 1, 1).data;
    return formatHexRgb(data[0] ?? 0, data[1] ?? 0, data[2] ?? 0);
  } catch {
    return '#000000';
  }
}

export function drawLoupeMagnifierPatch(
  targetCanvas: HTMLCanvasElement,
  sourceCanvas: HTMLCanvasElement,
  pxX: number,
  pxY: number,
  zoomFactor = 8
): void {
  const ctx = targetCanvas.getContext('2d');
  if (!ctx) return;

  const w = targetCanvas.width;
  const h = targetCanvas.height;
  const safeZoom = Math.max(2, zoomFactor);
  const sampleW = Math.max(3, w / safeZoom);
  const sampleH = Math.max(3, h / safeZoom);
  const srcX = Math.max(0, Math.min(sourceCanvas.width - sampleW, pxX - sampleW / 2));
  const srcY = Math.max(0, Math.min(sourceCanvas.height - sampleH, pxY - sampleH / 2));

  ctx.save();
  ctx.fillStyle = '#0f172a';
  ctx.fillRect(0, 0, w, h);
  ctx.imageSmoothingEnabled = false;
  ctx.drawImage(sourceCanvas, srcX, srcY, sampleW, sampleH, 0, 0, w, h);

  // Subtle pixel crosshair reticle
  const cx = Math.round(w / 2);
  const cy = Math.round(h / 2);
  ctx.strokeStyle = 'rgba(56, 189, 248, 0.85)';
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(cx, 0);
  ctx.lineTo(cx, h);
  ctx.moveTo(0, cy);
  ctx.lineTo(w, cy);
  ctx.stroke();

  ctx.strokeStyle = '#ffffff';
  ctx.strokeRect(cx - safeZoom / 2, cy - safeZoom / 2, safeZoom, safeZoom);
  ctx.restore();
}

const RECORD_MIME_TYPES: Record<RecordFormat, string> = {
  mp4: 'video/mp4',
  webm: 'video/webm',
  gif: 'image/gif',
};

export async function createSimulatedRecordingBlob(
  canvas: HTMLCanvasElement | null,
  format: RecordFormat
): Promise<{ blob: Blob; filenameExt: string; mimeType: string }> {
  const targetMime = RECORD_MIME_TYPES[format] ?? 'video/webm';

  if (
    canvas &&
    typeof MediaRecorder !== 'undefined' &&
    typeof (canvas as HTMLCanvasElement & { captureStream?: (fps?: number) => MediaStream })
      .captureStream === 'function'
  ) {
    try {
      const candidateMime =
        typeof MediaRecorder.isTypeSupported === 'function' &&
        MediaRecorder.isTypeSupported(targetMime)
          ? targetMime
          : 'video/webm';
      const canUseCandidate =
        typeof MediaRecorder.isTypeSupported !== 'function' ||
        MediaRecorder.isTypeSupported(candidateMime);

      if (canUseCandidate) {
        const stream = (
          canvas as HTMLCanvasElement & { captureStream: (fps?: number) => MediaStream }
        ).captureStream(15);
        const chunks: BlobPart[] = [];
        const recorder = new MediaRecorder(stream, { mimeType: candidateMime });
        const recorded = await new Promise<Blob>((resolve) => {
          const timer = window.setTimeout(() => {
            if (recorder.state !== 'inactive') {
              recorder.stop();
            }
          }, 120);
          recorder.ondataavailable = (ev) => {
            if (ev.data && ev.data.size > 0) chunks.push(ev.data);
          };
          recorder.onstop = () => {
            window.clearTimeout(timer);
            stream.getTracks().forEach((t) => t.stop());
            resolve(new Blob(chunks, { type: candidateMime }));
          };
          recorder.onerror = () => {
            window.clearTimeout(timer);
            stream.getTracks().forEach((t) => t.stop());
            resolve(new Blob([], { type: candidateMime }));
          };
          recorder.start();
        });
        if (recorded.size > 0) {
          return {
            blob: recorded,
            filenameExt: format,
            mimeType: candidateMime,
          };
        }
      }
    } catch {
      // Fall through cleanly to deterministic jsdom-safe fallback
    }
  }

  const headerText = `SNIPCLIP_RECORDING_FORMAT=${format.toUpperCase()};WIDTH=${canvas?.width ?? 1120};HEIGHT=${canvas?.height ?? 620}\n`;
  const payload = new TextEncoder().encode(headerText);
  return {
    blob: new Blob([payload], { type: targetMime }),
    filenameExt: format,
    mimeType: targetMime,
  };
}
