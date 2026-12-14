import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { describe, expect, it } from 'vitest';
import { fileURLToPath } from 'node:url';

// Card 188: a hex colour in a component is either a theme token or marked `fixed:` with the reason.
const ui = fileURLToPath(new URL('../apps/web/src/lib/ui/', import.meta.url));
const routes = fileURLToPath(new URL('../apps/web/src/routes/', import.meta.url));

function files(dir: string): string[] {
  return readdirSync(dir, { withFileTypes: true }).flatMap((e) =>
    e.isDirectory() ? files(join(dir, e.name)) : /\.svelte$/.test(e.name) ? [join(dir, e.name)] : [],
  );
}

describe('colours in components @NFR-11', () => {
  it('every hard-coded hex colour is explained as fixed (user-chosen, or white paper) or comes from a token', () => {
    const bad: string[] = [];
    for (const f of [...files(ui), ...files(routes)]) {
      const lines = readFileSync(f, 'utf8').split('\n');
      lines.forEach((line, i) => {
        if (!/#[0-9a-fA-F]{6}\b|#[0-9a-fA-F]{3}\b(?![\w-])/.test(line.replace(/&#\d+;/g, ''))) return;
        const near = [line, lines[i - 1] ?? '', lines[i - 2] ?? ''].join('\n');
        if (!/fixed:/.test(near)) bad.push(`${f.replace(ui, '')}:${i + 1}`);
      });
    }
    expect(bad).toEqual([]);
  });
});
