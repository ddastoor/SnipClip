import type { RectBounds } from './snipEngine';

export interface OcrWordBox {
  pageNum: number;
  blockNum: number;
  parNum: number;
  lineNum: number;
  wordNum: number;
  conf: number;
  x: number;
  y: number;
  width: number;
  height: number;
  text: string;
}

export type SensitivePatternKind = 'email' | 'phone' | 'ipv4' | 'token';

export interface SensitiveOcrMatch {
  kind: SensitivePatternKind;
  text: string;
  bounds: RectBounds;
}

export interface QrScanResult {
  found: boolean;
  payload: string;
  isUrl: boolean;
}

function parseIntField(s: string): number | null {
  if (!/^-?\d+$/.test(s)) return null;
  const v = Number(s);
  if (!Number.isSafeInteger(v) || v < -1000000 || v > 1000000) return null;
  return v;
}

function trimTokenPunct(src: string): string {
  return src
    .replace(/^[\s,;(\[{<"']+/, '')
    .replace(/[\s,;:.!?\)\]}>"']+$/, '');
}

function sameLine(a: OcrWordBox, b: OcrWordBox): boolean {
  return (
    a.pageNum === b.pageNum &&
    a.blockNum === b.blockNum &&
    a.parNum === b.parNum &&
    a.lineNum === b.lineNum
  );
}

export function parseOcrTsv(tsv: string): OcrWordBox[] {
  if (!tsv) return [];
  const words: OcrWordBox[] = [];
  const lines = tsv.split(/\r?\n/);

  for (const line of lines) {
    if (!line) continue;
    const cols = line.split('\t');
    if (cols.length !== 12 || cols[0] === 'level') continue;

    const level = parseIntField(cols[0]);
    const pageNum = parseIntField(cols[1]);
    const blockNum = parseIntField(cols[2]);
    const parNum = parseIntField(cols[3]);
    const lineNum = parseIntField(cols[4]);
    const wordNum = parseIntField(cols[5]);
    const left = parseIntField(cols[6]);
    const top = parseIntField(cols[7]);
    const width = parseIntField(cols[8]);
    const height = parseIntField(cols[9]);
    const conf = parseIntField(cols[10]);

    if (
      level !== 5 ||
      pageNum === null ||
      blockNum === null ||
      parNum === null ||
      lineNum === null ||
      wordNum === null ||
      left === null ||
      top === null ||
      width === null ||
      height === null ||
      conf === null ||
      conf < 0 ||
      width <= 0 ||
      height <= 0
    ) {
      continue;
    }

    const text = cols[11].trim();
    if (!text) continue;

    words.push({
      pageNum,
      blockNum,
      parNum,
      lineNum,
      wordNum,
      conf,
      x: left,
      y: top,
      width,
      height,
      text,
    });
  }

  return words;
}

export function joinOcrWords(words: ReadonlyArray<OcrWordBox>): string {
  if (words.length === 0) return '';
  let out = '';
  for (let i = 0; i < words.length; i++) {
    if (i > 0) {
      out += sameLine(words[i - 1], words[i]) ? ' ' : '\n';
    }
    out += words[i].text;
  }
  return out;
}

export function isSensitiveEmail(s: string): boolean {
  const tok = trimTokenPunct(s);
  if (!tok) return false;
  const parts = tok.split('@');
  if (parts.length !== 2) return false;
  const [local, dom] = parts;
  if (!local || !dom) return false;
  if (!/^[A-Za-z0-9._%+-]+$/.test(local)) return false;
  const lastDot = dom.lastIndexOf('.');
  if (lastDot <= 0 || lastDot === dom.length - 1) return false;
  const host = dom.slice(0, lastDot);
  const tld = dom.slice(lastDot + 1);
  if (tld.length < 2 || tld.length > 12 || !/^[A-Za-z]+$/.test(tld)) return false;
  return /^[A-Za-z0-9.-]+$/.test(host);
}

export function isSensitiveIpv4(s: string): boolean {
  const tok = trimTokenPunct(s);
  if (!tok) return false;
  const octets = tok.split('.');
  if (octets.length !== 4) return false;
  for (const oct of octets) {
    if (!/^\d{1,3}$/.test(oct)) return false;
    const val = Number(oct);
    if (val < 0 || val > 255) return false;
  }
  return true;
}

export function isSensitivePhone(s: string): boolean {
  const tok = trimTokenPunct(s);
  if (!tok) return false;
  if (!/^\+?[\d.\-() ]+$/.test(tok)) return false;
  if (tok.includes('+') && tok.indexOf('+') !== 0) return false;
  const digits = tok.replace(/\D/g, '').length;
  const hasSepOrPlus = /[+.\-() ]/.test(tok);
  if (digits < 7 || digits > 15) return false;
  if (!hasSepOrPlus && digits < 10) return false;
  const dots = (tok.match(/\./g) || []).length;
  if (dots === 3 && isSensitiveIpv4(tok)) return false;
  return true;
}

const API_TOKEN_PREFIXES = [
  'sk-',
  'pk_',
  'sk_live_',
  'sk_test_',
  'rk_live_',
  'ghp_',
  'gho_',
  'ghu_',
  'ghs_',
  'github_pat_',
  'AKIA',
  'ASIA',
  'xoxb-',
  'xoxp-',
  'xoxa-',
  'AIza',
  'Bearer_',
  'glpat-',
];

export function isSensitiveApiToken(s: string): boolean {
  const tok = trimTokenPunct(s);
  if (!tok) return false;
  const eqIdx = tok.indexOf('=');
  const candidate = eqIdx >= 0 && eqIdx + 1 < tok.length ? tok.slice(eqIdx + 1) : tok;
  if (candidate.length < 12) return false;

  if (
    candidate.startsWith('eyJ') &&
    candidate.length >= 20 &&
    /^[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+$/.test(candidate)
  ) {
    return true;
  }

  for (const prefix of API_TOKEN_PREFIXES) {
    if (candidate.startsWith(prefix) && candidate.length >= prefix.length + 8) {
      return true;
    }
  }

  if (candidate.length >= 20 && /^[A-Za-z0-9_.-]+$/.test(candidate)) {
    const letters = (candidate.match(/[A-Za-z]/g) || []).length;
    const digits = (candidate.match(/\d/g) || []).length;
    if (letters >= 4 && digits >= 4) return true;
  }

  return false;
}

function clampBox(b: RectBounds, maxWidth: number, maxHeight: number): RectBounds {
  const x = Math.max(0, Math.min(maxWidth, Math.round(b.x)));
  const y = Math.max(0, Math.min(maxHeight, Math.round(b.y)));
  const x2 = Math.max(x, Math.min(maxWidth, Math.round(b.x + b.width)));
  const y2 = Math.max(y, Math.min(maxHeight, Math.round(b.y + b.height)));
  return { x, y, width: x2 - x, height: y2 - y };
}

function unionBox(a: RectBounds, b: RectBounds): RectBounds {
  const x1 = Math.min(a.x, b.x);
  const y1 = Math.min(a.y, b.y);
  const x2 = Math.max(a.x + a.width, b.x + b.width);
  const y2 = Math.max(a.y + a.height, b.y + b.height);
  return { x: x1, y: y1, width: x2 - x1, height: y2 - y1 };
}

export function findSensitiveOcrRegions(
  words: ReadonlyArray<OcrWordBox>,
  maxWidth: number,
  maxHeight: number
): SensitiveOcrMatch[] {
  const matches: SensitiveOcrMatch[] = [];

  for (let i = 0; i < words.length; i++) {
    const w = words[i];
    const clean = trimTokenPunct(w.text);

    if (
      clean.toLowerCase() === 'bearer' &&
      i + 1 < words.length &&
      sameLine(w, words[i + 1])
    ) {
      const nextClean = trimTokenPunct(words[i + 1].text);
      if (nextClean.length >= 8) {
        const bounds = clampBox(unionBox(w, words[i + 1]), maxWidth, maxHeight);
        if (bounds.width > 0 && bounds.height > 0) {
          matches.push({ kind: 'token', text: nextClean, bounds });
          i++;
          continue;
        }
      }
    }

    if (i + 1 < words.length && sameLine(w, words[i + 1])) {
      if (i + 2 < words.length && sameLine(w, words[i + 2])) {
        const combo3 = `${w.text} ${words[i + 1].text} ${words[i + 2].text}`;
        if (isSensitivePhone(combo3) && !isSensitivePhone(w.text)) {
          const bounds = clampBox(
            unionBox(unionBox(w, words[i + 1]), words[i + 2]),
            maxWidth,
            maxHeight
          );
          if (bounds.width > 0 && bounds.height > 0) {
            matches.push({ kind: 'phone', text: combo3, bounds });
            i += 2;
            continue;
          }
        }
      }

      const combo2 = `${w.text} ${words[i + 1].text}`;
      if (isSensitivePhone(combo2) && !isSensitivePhone(w.text)) {
        const bounds = clampBox(unionBox(w, words[i + 1]), maxWidth, maxHeight);
        if (bounds.width > 0 && bounds.height > 0) {
          matches.push({ kind: 'phone', text: combo2, bounds });
          i += 1;
          continue;
        }
      }
    }

    let kind: SensitivePatternKind | null = null;
    if (isSensitiveEmail(w.text)) {
      kind = 'email';
    } else if (isSensitiveIpv4(w.text)) {
      kind = 'ipv4';
    } else if (isSensitiveApiToken(w.text)) {
      kind = 'token';
    } else if (isSensitivePhone(w.text)) {
      kind = 'phone';
    }

    if (kind) {
      const bounds = clampBox(w, maxWidth, maxHeight);
      if (bounds.width > 0 && bounds.height > 0) {
        matches.push({ kind, text: clean || w.text, bounds });
      }
    }
  }

  return matches;
}

export function parseQrPayload(rawOutput: string): QrScanResult {
  if (!rawOutput) {
    return { found: false, payload: '', isUrl: false };
  }
  const lines = rawOutput
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter((line) => line.length > 0);
  const payload = lines.join('\n');
  if (!payload) {
    return { found: false, payload: '', isUrl: false };
  }
  return {
    found: true,
    payload,
    isUrl: /^https?:\/\//i.test(payload),
  };
}
