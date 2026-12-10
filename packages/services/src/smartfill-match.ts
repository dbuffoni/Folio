import { formatDate } from '@folio/core';
import type { FormField, RasterImage, Rect, SmartFieldType, TextLayer, TransformId } from '@folio/ports';
import type { Confidence, SmartProfile, Suggestion } from './smartfill-types.ts';

// ---- fuzzy matching (FR-AIF-07) ----------------------------------------------------------------

/** Lower-case, accent-free tokens without punctuation or filler words. */
export function tokens(s: string): string[] {
  const STOP = new Set([
    'the',
    'of',
    'your',
    'di',
    'del',
    'della',
    'il',
    'la',
    'lo',
    'e',
    'and',
    'no',
    'n',
    'nr',
    'num',
    'numero',
    'number',
    'please',
    'enter',
    'inserire',
  ]);
  return s
    .normalize('NFD')
    .replace(/[̀-ͯ]/g, '')
    .replace(/([a-z])([A-Z])/g, '$1 $2')
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, ' ')
    .split(' ')
    .filter((t) => t && (t.length > 1 || /\d/.test(t)))
    .filter((t, _i, all) => !STOP.has(t) || all.length === 1);
}
function editDistance(a: string, b: string): number {
  const prev = Array.from({ length: b.length + 1 }, (_, i) => i);
  for (let i = 1; i <= a.length; i++) {
    let last = prev[0]!;
    prev[0] = i;
    for (let j = 1; j <= b.length; j++) {
      const cur = prev[j]!;
      prev[j] = Math.min(prev[j]! + 1, prev[j - 1]! + 1, last + (a[i - 1] === b[j - 1] ? 0 : 1));
      last = cur;
    }
  }
  return prev[b.length]!;
}
const tokenMatch = (a: string, b: string): number => {
  if (a === b) return 1;
  if (a.length >= 4 && b.length >= 4) {
    if (a.startsWith(b) || b.startsWith(a)) return 0.85;
    if (editDistance(a, b) <= 1) return 0.8;
  }
  return 0;
};
/** Token-set ratio in 0–1: how well two short labels agree regardless of word order. */
export function tokenSetRatio(a: string, b: string): number {
  const ta = tokens(a);
  const tb = tokens(b);
  if (ta.length === 0 || tb.length === 0) return 0;
  const cover = (xs: string[], ys: string[]): number =>
    xs.reduce((sum, x) => sum + Math.max(...ys.map((y) => tokenMatch(x, y))), 0) / xs.length;
  const ab = cover(ta, tb);
  const ba = cover(tb, ta);
  // Harmonic-style blend: both labels must be mostly explained by the other.
  return ab === 0 || ba === 0 ? 0 : (2 * ab * ba) / (ab + ba);
}

/**
 * A printed label often wraps a profile name in a longer phrase ("genitore o tutore legale dell'alunno/a" for the
 * alias "tutore legale di"). When every token of a multi-word name is present in the label, that is a match
 * even though the label has more words than the name. A single word is too weak to count (FR-AIF-07).
 */
export function containsPhrase(label: string, name: string): number {
  const tn = tokens(name);
  if (tn.length < 2) return 0;
  const tl = tokens(label);
  return tn.every((t) => tl.some((l) => tokenMatch(t, l) >= 0.85)) ? 0.8 : 0;
}

export interface SignatureData {
  kind: 'signature' | 'initials';
  svg?: string | null;
  raster: RasterImage;
  width: number;
  height: number;
}
/** A detected line or box that is printed as a signature place ("Firma", "Signature of the parent"). */
export const SIGNATURE_LABEL = /\b(firma|firme|signature|sign here|sottoscrizione)\b/i;
export const isSignatureTarget = (s: Pick<Suggestion, 'fieldType' | 'label' | 'kind' | 'value'>): boolean =>
  s.fieldType === 'signature' || (s.kind === 'detected' && s.value === '' && SIGNATURE_LABEL.test(s.label));

/** A place to write the date of signing: a line or field whose whole label is "Data", "Date" or "Luogo e data". */
export const DATE_LABEL = /^\s*(luogo\s+e\s+)?(data|date)\s*[:.]?\s*$/i;
export const isDateTarget = (s: Pick<Suggestion, 'fieldType' | 'label' | 'value'>): boolean =>
  s.fieldType !== 'checkbox' && s.value === '' && DATE_LABEL.test(s.label);

export const HEURISTIC_THRESHOLD = 0.72;
export const level = (score: number): Confidence =>
  score >= 0.85 ? 'high' : score >= 0.6 ? 'medium' : 'low';

// ---- transforms (FR-AIF-09) --------------------------------------------------------------------

/** A real calendar date or null: 31/02/2026 must not quietly become 3 March. */
function calendarDate(year: number, month: number, day: number): Date | null {
  const d = new Date(year, month - 1, day);
  return d.getFullYear() === year && d.getMonth() === month - 1 && d.getDate() === day ? d : null;
}
function parseDate(v: string): Date | null {
  let m = /^(\d{4})-(\d{1,2})-(\d{1,2})/.exec(v.trim());
  if (m) return calendarDate(Number(m[1]), Number(m[2]), Number(m[3]));
  m = /^(\d{1,2})[/.-](\d{1,2})[/.-](\d{4})$/.exec(v.trim());
  if (m) return calendarDate(Number(m[3]), Number(m[2]), Number(m[1]));
  return null;
}
/** Applies a transform id to a stored value. Unknown or inapplicable transforms leave the value alone. */
export function applyTransform(value: string, transform: TransformId, profile?: SmartProfile): string {
  const get = (key: string): string => profile?.fields.find((f) => f.key === key)?.value ?? '';
  switch (transform) {
    case 'upper':
      return value.toLocaleUpperCase();
    case 'lower':
      return value.toLocaleLowerCase();
    case 'date_dmy':
    case 'date_mdy':
    case 'date_iso': {
      const d = parseDate(value);
      return d
        ? formatDate(d, transform === 'date_dmy' ? 'dmy' : transform === 'date_mdy' ? 'mdy' : 'iso')
        : value;
    }
    case 'first_name':
      return get('first_name') || value.trim().split(/\s+/)[0] || value;
    case 'last_name':
      return get('last_name') || value.trim().split(/\s+/).slice(1).join(' ') || value;
    case 'full_name':
      return get('full_name') || [get('first_name'), get('last_name')].filter(Boolean).join(' ') || value;
    case 'phone_e164': {
      const digits = value.replace(/[^\d+]/g, '');
      return digits.startsWith('+') ? digits : digits.startsWith('00') ? `+${digits.slice(2)}` : digits;
    }
    case 'phone_national': {
      const digits = value.replace(/[^\d+]/g, '');
      return digits.replace(/^\+\d{1,3}?(?=\d{9,10}$)/, '').replace(/^\+/, '');
    }
    case 'checkbox_true':
      return 'true';
    case 'checkbox_false':
      return 'false';
    default:
      return value;
  }
}
export const truthy = (v: string): boolean => /^(true|yes|y|si|sì|x|1|on)$/i.test(v.trim());

export function typeOfCandidate(field: FormField): SmartFieldType {
  switch (field.type) {
    case 'checkbox':
      return 'checkbox';
    case 'radio':
      return 'radio';
    case 'dropdown':
    case 'listbox':
      return 'choice';
    case 'signature':
      return 'signature';
    default:
      return field.multiline
        ? 'multiline'
        : field.format?.kind === 'date'
          ? 'date'
          : field.format?.kind === 'number'
            ? 'number'
            : 'text';
  }
}
/** "person.firstName" / "txt_first_name" → "first name". */
/** Largest rectangle with the aspect of `size` that fits in `box` minus `margin`, centred in it. */
export function fitInside(size: { width: number; height: number }, box: Rect, margin = 0): Rect {
  const scale = Math.min(
    Math.max(1, box.width - 2 * margin) / size.width,
    Math.max(1, box.height - 2 * margin) / size.height,
  );
  const width = size.width * scale;
  const height = size.height * scale;
  return { x: box.x + (box.width - width) / 2, y: box.y + (box.height - height) / 2, width, height };
}
export const humanize = (name: string): string => tokens(name.split('.').pop() ?? name).join(' ');

/** Nearest label to the left of or above a rectangle (same rule family as the area detector). */
export function labelNear(rect: Rect, layer: TextLayer): string | undefined {
  let best: { text: string; d: number } | undefined;
  for (const line of layer.lines) {
    const text = line.text.replace(/[:\s]+$/g, '').trim();
    if (!text) continue;
    const r = line.rect;
    const sameRow = r.y < rect.y + rect.height && r.y + r.height > rect.y;
    let d = Infinity;
    if (sameRow && r.x + r.width <= rect.x + 4) d = rect.x - (r.x + r.width);
    else if (sameRow && r.x >= rect.x + rect.width - 2 && rect.width <= 22)
      d = r.x - (rect.x + rect.width); // text after a check box
    else if (
      r.y >= rect.y + rect.height - 2 &&
      r.y - (rect.y + rect.height) < 18 &&
      r.x < rect.x + rect.width &&
      r.x + r.width > rect.x - 4
    )
      d = 30 + (r.y - (rect.y + rect.height));
    if (d < 200 && (!best || d < best.d)) best = { text, d };
  }
  return best?.text;
}

/** Smart Fill: collect → limit → request → validate → resolve → review → apply (FR-AIF-03…10, SPEC §10.3). */
