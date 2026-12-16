// Input-latency (responsiveness) guard for the whole application (card 233, @NFR-02). The probe in
// tests/perf/latency/probe.js drives the real DOM in every mode, the panels, menus, a text field and the page, and
// reports how long each reaction takes to reach the screen: the handler itself, and the time until two animation
// frames have been drawn after it. The same probe runs in WebKitGTK (tests/perf/latency/run-webkitgtk.py), the
// engine of the AppImage, where the budget below is reported as well.
//
// The budgets are not tight benchmarks (CI machines vary); they catch a return of work done on the main thread for
// every click or key, such as a database read per keystroke.
import { appendFileSync, mkdirSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import type { Page } from '@playwright/test';
import { expect, mode, openPdf, test } from './helpers.ts';

const probe = readFileSync(join(dirname(fileURLToPath(import.meta.url)), '../../../tests/perf/latency/probe.js'), 'utf8');

/** Milliseconds. `handler` is the synchronous part (what blocks the next input), `painted` includes two frames. */
export const BUDGET = { handler: 100, painted: 250, typing: 150 };

interface Step {
  name: string;
  ms: number;
  handler: number;
}

async function measure(app: Page): Promise<Step[]> {
  return app.evaluate(async (code) => {
    new Function(code)();
    return (window as unknown as { __lat: { run(): Promise<Step[]> } }).__lat.run();
  }, probe);
}

function record(file: string, steps: Step[]): void {
  const dir = process.env.FOLIO_LATENCY_OUT;
  if (!dir) return;
  mkdirSync(dir, { recursive: true });
  appendFileSync(`${dir}/responsiveness.jsonl`, JSON.stringify({ file, steps }) + '\n');
}

for (const file of ['acroform.pdf', 'text-25.pdf']) {
  test(`every mode, panel, menu and field answers within the latency budget on ${file} @NFR-02`, async ({ app }) => {
    await openPdf(app, file);
    await mode(app, 'View');
    await app.waitForTimeout(500);
    const steps = await measure(app);
    record(file, steps);
    // eslint-disable-next-line no-console
    console.log(`${file}\n` + steps.map((s) => `  ${s.name.padEnd(26)} ${String(s.ms).padStart(4)} ms painted, ${String(s.handler).padStart(3)} ms handler`).join('\n'));
    expect(steps.length, 'the probe visited every mode and menu').toBeGreaterThan(15);
    for (const s of steps) {
      const typing = s.name === 'type char';
      expect.soft(s.handler, `${s.name}: handler`).toBeLessThanOrEqual(BUDGET.handler);
      expect.soft(s.ms, `${s.name}: until painted`).toBeLessThanOrEqual(typing ? BUDGET.typing : BUDGET.painted);
    }
    // A field in the form was clicked and typed in on the form fixture.
    if (file === 'acroform.pdf') expect(steps.some((s) => s.name === 'type char')).toBe(true);
  });
}
