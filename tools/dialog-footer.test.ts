import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { describe, expect, it } from 'vitest';
import { fileURLToPath } from 'node:url';

// Card 197: every dialog footer reads Cancel, then the primary action on the right; a destructive primary is `danger`.
const ui = fileURLToPath(new URL('../apps/web/src/lib/ui/', import.meta.url));
const files = [
  ...readdirSync(join(ui, 'dialogs')).map((f) => join(ui, 'dialogs', f)),
  join(ui, 'PromptHost.svelte'),
  join(ui, 'Tutorial.svelte'),
].filter((f) => f.endsWith('.svelte'));

interface Btn {
  cls: string;
  text: string;
  aside: boolean;
}

/** Buttons of each branch of a footer snippet ({#if}/{:else} at line start split branches). */
function branches(src: string): Btn[][] {
  const out: Btn[][] = [];
  for (const m of src.matchAll(/\{#snippet footer\(\)\}([\s\S]*?)\{\/snippet\}/g)) {
    let cur: Btn[] = [];
    for (const line of m[1]!.split('\n')) {
      if (/^\s*\{(#if|:else|\/if)/.test(line)) {
        if (cur.length) out.push(cur);
        cur = [];
        continue;
      }
      for (const b of line.matchAll(/<button\b([^>]*)>/g)) {
        const cls = /class=(?:"([^"]*)"|\{([^}]*)\})/.exec(b[1]!);
        cur.push({ cls: cls?.[1] ?? cls?.[2] ?? '', text: line, aside: /margin-right:auto/.test(b[1]!) });
      }
    }
    if (cur.length) out.push(cur);
  }
  return out;
}

describe('dialog footers @NFR-11', () => {
  it('end with the primary or destructive action, after Cancel', () => {
    const bad: string[] = [];
    for (const f of files) {
      for (const group of branches(readFileSync(f, 'utf8'))) {
        const row = group.filter((b) => !b.aside && !/\bdot\b/.test(b.cls));
        if (row.length < 2) continue;
        const last = row[row.length - 1]!;
        if (!/\b(primary|danger)\b/.test(last.cls) && !/p\.danger/.test(last.cls))
          bad.push(`${f.replace(ui, '')}: last button is "${last.cls}"`);
        const cancel = row.findIndex((b) => /action\.(cancel|close)/.test(b.text));
        if (cancel > row.length - 2 && cancel >= 0)
          bad.push(`${f.replace(ui, '')}: Cancel after the primary action`);
      }
    }
    expect(bad).toEqual([]);
  });
});
