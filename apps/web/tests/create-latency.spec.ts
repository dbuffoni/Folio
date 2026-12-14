// Click-to-visible latency of everything a click places on a page (field tools of the field editor, and the Fill &
// Sign / Annotate tools). The timer starts at the pointerup that ends the gesture and stops at the first animation
// frame whose DOM shows the new object, so it is what the user feels, not what the model reports.
import { appendFileSync, mkdirSync } from 'node:fs';
import type { Page } from '@playwright/test';
import { choose, expect, mode, openPdf, test, tool } from './helpers.ts';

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
async function arm(app: Page, selector: string, pixels = false): Promise<void> {
  await app.evaluate(([sel, watchPixels]) => {
    const w = window as unknown as { __lat?: Promise<number> };
    const before = document.querySelectorAll(sel).length;
    // Cheap fingerprint of the page bitmap around the middle of the page: placed annotations are drawn into it.
    const canvas = document.querySelector<HTMLCanvasElement>('.pv canvas');
    const scratch = document.createElement('canvas');
    const print = (): string => {
      if (!canvas) return '';
      const w = Math.min(canvas.width, 600);
      const h = Math.min(canvas.height, 400);
      scratch.width = w;
      scratch.height = h;
      const ctx = scratch.getContext('2d', { willReadFrequently: true })!;
      ctx.drawImage(canvas, Math.max(0, (canvas.width - w) / 2), Math.round(canvas.height * 0.15), w, h, 0, 0, w, h);
      const d = ctx.getImageData(0, 0, w, h).data;
      let x = 0;
      for (let i = 0; i < d.length; i += 97) x = (x * 31 + d[i]!) | 0;
      return String(x);
    };
    const was = watchPixels ? print() : '';
    w.__lat = new Promise<number>((resolve) => {
      window.addEventListener(
        'pointerup',
        () => {
          const t0 = performance.now();
          const tick = (): void => {
            if (document.querySelectorAll(sel).length > before || (watchPixels && print() !== was)) {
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
  }, [selector, pixels] as const);
}
const read = (app: Page): Promise<number> => app.evaluate(() => (window as unknown as { __lat: Promise<number> }).__lat);

async function click(app: Page, dx: number, dy: number, drag?: [number, number]): Promise<void> {
  const box = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(box.x + dx - 10, box.y + dy - 10);
  await app.mouse.move(box.x + dx, box.y + dy);
  await app.mouse.down();
  if (drag) await app.mouse.move(box.x + dx + drag[0], box.y + dy + drag[1], { steps: 3 });
  await app.mouse.up();
}

const FIELD_TOOLS = ['Text', 'Text, several lines', 'Check box', 'Radio button', 'Dropdown', 'List box', 'Button', 'Signature'];

test.describe('click to visible @NFR-02', () => {
  test.afterAll(() => {
    // eslint-disable-next-line no-console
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
      // Not a timing benchmark (CI machines vary): it catches a return of the whole-file rewrite before the field shows.
      expect(ms, 'the field appears without waiting for the document rewrite').toBeLessThan(250);
    });
  }

  const open = async (app: Page, m: 'Fill & Sign' | 'Annotate' | 'Edit' = 'Fill & Sign'): Promise<void> => {
    await openPdf(app, process.env.FOLIO_LAT_FILE ?? 'invoice.pdf');
    await mode(app, m);
  };
  const addItem = async (app: Page, name: string | RegExp): Promise<void> => {
    await tool(app, 'Add').click();
    await app.getByRole('menuitem', typeof name === 'string' ? { name, exact: true } : { name }).click();
  };
  const measure = async (app: Page, key: string, selector: string, at: [number, number] = [200, 300]): Promise<void> => {
    await arm(app, selector, true);
    await click(app, ...at);
    const ms = await read(app);
    record(key, ms);
    expect(ms, `${key} appears`).toBeGreaterThan(0);
  };

  test('Cover & type', async ({ app }) => {
    await open(app);
    await addItem(app, /Cover & type/);
    await measure(app, 'Cover & type', '.typing');
  });
  for (const [label, key] of [[/Check mark/, 'Check'], [/Cross mark/, 'Cross']] as const) {
    test(`mark ${key}`, async ({ app }) => {
      await open(app);
      await addItem(app, label);
      await measure(app, key, '.never');
    });
  }
  test('Date', async ({ app }) => {
    await open(app);
    await tool(app, 'Insert date').click();
    await app.mouse.move(400, 400);
    await measure(app, 'Date', '.abox');
  });
  test('Stamp', async ({ app }) => {
    await open(app);
    await addItem(app, 'APPROVED');
    await measure(app, 'Stamp', '.abox');
  });
  test('Image', async ({ app }) => {
    await open(app);
    await choose(app, () => addItem(app, /^Image/), 'photo-1.jpg');
    await measure(app, 'Image', '.abox');
  });
  test('Add text', async ({ app }) => {
    await open(app, 'Edit');
    await tool(app, 'Add text').click();
    await measure(app, 'Add text', '.typing');
  });
  test('Note', async ({ app }) => {
    await open(app, 'Annotate');
    await tool(app, 'Note').click();
    await measure(app, 'Note', '.selr, .abox');
  });
  test('Text box', async ({ app }) => {
    await open(app, 'Annotate');
    await tool(app, 'Text box').click();
    await measure(app, 'Text box', '.typing');
  });
  test('Sign', async ({ app }) => {
    await open(app);
    await tool(app, 'Sign').click();
    await app.getByRole('menuitem', { name: 'Create new signature…' }).click();
    const dialog = app.getByRole('dialog');
    const box = (await dialog.locator('canvas').first().boundingBox())!;
    await app.mouse.move(box.x + 40, box.y + box.height / 2);
    await app.mouse.down();
    for (let i = 1; i <= 12; i++) await app.mouse.move(box.x + 40 + i * 18, box.y + box.height / 2 + Math.sin(i) * 25);
    await app.mouse.up();
    await dialog.getByRole('button', { name: 'Use now' }).click();
    await expect(app.getByRole('dialog', { name: 'Create signature' })).toBeHidden();
    const note = app.getByRole('dialog', { name: 'Sign' });
    if (await note.isVisible().catch(() => false)) await note.getByRole('button').last().click();
    await app.keyboard.press('Escape');
    await tool(app, 'Sign').click();
    await app.locator('.sigprev').first().click();
    await expect(app.locator('.pghost').or(app.getByRole('status').filter({ hasText: 'Click the page to place it' })).first()).toBeVisible();
    await measure(app, 'Sign', '.abox');
  });
});
