import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { describe, expect, it } from 'vitest';
import { fileURLToPath } from 'node:url';

// Card 189: every suppressed Svelte warning says why it stays; decorative images are hidden from assistive technology.
const web = fileURLToPath(new URL('../apps/web/src/', import.meta.url));
const svelte = (dir: string): string[] =>
  readdirSync(dir, { withFileTypes: true }).flatMap((e) =>
    e.isDirectory() ? svelte(join(dir, e.name)) : e.name.endsWith('.svelte') ? [join(dir, e.name)] : [],
  );

describe('accessibility in the UI source @NFR-11', () => {
  it('explains each svelte-ignore in parentheses', () => {
    const bare: string[] = [];
    for (const f of svelte(web)) {
      readFileSync(f, 'utf8')
        .split('\n')
        .forEach((line, i) => {
          if (/svelte-ignore/.test(line) && !/svelte-ignore [^(]+\(.{8,}\)/.test(line))
            bare.push(`${f.replace(web, '')}:${i + 1}`);
        });
    }
    expect(bare).toEqual([]);
  });

  it('hides the logo and the page thumbnail, which carry no information of their own', () => {
    const logo = readFileSync(join(web, 'lib/ui/Logo.svelte'), 'utf8');
    expect(
      logo.match(/<img[^>]*>/g)!.every((tag) => /alt=""/.test(tag) && /aria-hidden="true"/.test(tag)),
    ).toBe(true);
    expect(readFileSync(join(web, 'lib/ui/Thumb.svelte'), 'utf8')).toMatch(/<div[^>]*aria-hidden="true"/);
  });
});
