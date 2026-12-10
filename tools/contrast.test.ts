import { readFileSync } from 'node:fs';
import { describe, expect, it } from 'vitest';

// Card 187: the theme tokens behind buttons, text and status colours meet WCAG 2.2 AA (4.5:1 for text).
const css = readFileSync(new URL('../apps/web/src/app.css', import.meta.url), 'utf8');

function tokens(block: string): Record<string, string> {
  const out: Record<string, string> = {};
  for (const m of block.matchAll(/--color-([a-z0-9-]+):\s*(#[0-9a-fA-F]{6})/g)) out[m[1]!] = m[2]!;
  return out;
}
/** Token blocks, in source order: light root, dark by system preference, dark by the explicit setting. */
function themes(): {
  light: Record<string, string>;
  dark: Record<string, string>;
  darkExplicit: Record<string, string>;
} {
  const light = css.slice(css.indexOf(':root{'), css.indexOf('@media (prefers-color-scheme:dark)'));
  const dark = css.slice(
    css.indexOf('@media (prefers-color-scheme:dark)'),
    css.indexOf(':root[data-theme="dark"]'),
  );
  const explicit = css.slice(css.indexOf(':root[data-theme="dark"]'), css.indexOf('*{box-sizing'));
  return { light: tokens(light), dark: tokens(dark), darkExplicit: tokens(explicit) };
}
function channel(v: number): number {
  const c = v / 255;
  return c <= 0.03928 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
}
function lum(hex: string): number {
  const n = parseInt(hex.slice(1), 16);
  return 0.2126 * channel((n >> 16) & 255) + 0.7152 * channel((n >> 8) & 255) + 0.0722 * channel(n & 255);
}
export function ratio(a: string, b: string): number {
  const [hi, lo] = [lum(a), lum(b)].sort((x, y) => y - x) as [number, number];
  return (hi + 0.05) / (lo + 0.05);
}
/** `color-mix(in srgb, base, #fff 7%)`, which the primary and accent buttons use on hover. */
function lighten(hex: string, pct: number): string {
  const n = parseInt(hex.slice(1), 16);
  const mix = (c: number): number => Math.round(c * (1 - pct) + 255 * pct);
  return `#${[(n >> 16) & 255, (n >> 8) & 255, n & 255].map((c) => mix(c).toString(16).padStart(2, '0')).join('')}`;
}

describe('theme contrast @NFR-11', () => {
  const { light, dark, darkExplicit } = themes();
  for (const [name, t] of [
    ['light', light],
    ['dark', dark],
    ['dark (explicit setting)', darkExplicit],
  ] as const) {
    it(`${name}: text, accent buttons and status colours reach 4.5:1`, () => {
      const pairs: Array<[string, string, string]> = [
        ['accent button', t.accent!, t['accent-fg']!],
        ['accent button on hover', lighten(t.accent!, 0.07), t['accent-fg']!],
        ['accent text on surface', t.surface!, t['accent-text']!],
        ['accent text on accent-soft (selected tool)', t['accent-soft']!, t['accent-text']!],
        ['text on surface', t.surface!, t.fg!],
        ['secondary text on surface', t.surface!, t['fg-2']!],
        ['tertiary text on surface', t.surface!, t['fg-3']!],
        ['tertiary text on bg', t.bg!, t['fg-3']!],
        ['filled danger button', t.danger!, t['danger-fg']!],
        ['danger on surface', t.surface!, t.danger!],
        ['ok on surface', t.surface!, t.ok!],
        ['warn on surface', t.surface!, t.warn!],
        ['warn on warn-soft', t['warn-soft']!, t.warn!],
      ];
      const low = pairs
        .filter(([, a, b]) => ratio(a, b) < 4.5)
        .map(([n, a, b]) => `${n}: ${ratio(a, b).toFixed(2)}`);
      expect(low).toEqual([]);
    });
  }

  it('the two dark blocks hold the same tokens', () => {
    expect(darkExplicit).toEqual(dark);
  });
});
