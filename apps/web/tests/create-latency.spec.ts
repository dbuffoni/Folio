// Click-to-visible latency of everything a click places on a page (field tools of the field editor, and the Fill &
// Sign / Annotate tools). The timer starts at the pointerup that ends the gesture and stops at the first animation
// frame whose DOM shows the new object, so it is what the user feels, not what the model reports.
import { appendFileSync, mkdirSync } from 'node:fs';
import type { Page } from '@playwright/test';
import { expect, mode, openPdf, test } from './helpers.ts';

const results: Record<string, number> = {};
// Workers restart after a failure, so each result is also appended to a file the report can collect.
function record(key: string, ms: number): void {
  results[key] = ms;
  const dir = process.env.FOLIO_LATENCY_OUT;
  if (!dir) return;
  mkdirSync(dir, { recursive: true });
  appendFileSync(`${dir}/latency.jsonl`, JSON.stringify({ key, ms }) + '\n');
}

/** Arms a probe: next pointerup on the page overlay starts the clock; `selector` appearing (count grows) stops it. */
async function arm(app: Page, selector: string): Promise<void> {
  await app.evaluate((sel) => {
    const w = window as unknown as { __lat?: Promise<number> };
    const before = document.querySelectorAll(sel).length;
    w.__lat = new Promise<number>((resolve) => {
      window.addEventListener(
        'pointerup',
        () => {
          const t0 = performance.now();
          const tick = (): void => {
            if (document.querySelectorAll(sel).length > before) {
              requestAnimationFrame(() => resolve(performance.now() - t0));
              return;
            }
            if (performance.now() - t0 > 15_000) return resolve(-1);
            requestAnimationFrame(tick);
          };
          tick();
        },
        { capture: true, once: true },
      );
    });
  }, selector);
}
const read = (app: Page): Promise<number> => app.evaluate(() => (window as unknown as { __lat: Promise<number> }).__lat);

async function click(app: Page, dx: number, dy: number, drag?: [number, number]): Promise<void> {
  const box = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(box.x + dx, box.y + dy);
  await app.mouse.down();
  if (drag) await app.mouse.move(box.x + dx + drag[0], box.y + dy + drag[1], { steps: 3 });
  await app.mouse.up();
}

const FIELD_TOOLS = ['Text', 'Text, several lines', 'Check box', 'Radio button', 'Dropdown', 'List box', 'Button', 'Signature'];

test.describe('click to visible @NFR-02', () => {
  test.afterAll(() => {
    console.log('LATENCY ms\n' + Object.entries(results).map(([k, v]) => `${k.padEnd(28)} ${v.toFixed(0)}`).join('\n'));
  });

  for (const name of FIELD_TOOLS) {
    test(`field tool ${name}`, async ({ app }) => {
      await openPdf(app, process.env.FOLIO_LAT_FILE ?? 'invoice.pdf');
      await mode(app, 'Fill & Sign');
      await app.locator('#inspector').getByRole('button', { name: 'Draw fields by hand', exact: true }).click();
      await app.getByRole('button', { name, exact: true }).click();
      await arm(app, '.afld');
      await click(app, 140, 330);
      const ms = await read(app);
      record(`field: ${name}`, ms);
      expect(ms, 'the new field appears').toBeGreaterThan(0);
    });
  }
});
