// Card 190: the main screens at the four window sizes people use, in both themes. Each screen is captured and
// attached to the report (set FOLIO_SHOTS_DIR to also write the PNGs to a folder), and checked for the layout
// faults that only show at small sizes: horizontal overflow, a toolbar that grows past two rows, clipped controls.
// Pixel baselines for these captures wait for card 87 (portable visual baselines).
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import type { Page, TestInfo } from '@playwright/test';
import { dismissCoach, expect, mode, openPdf, test } from './helpers.ts';

test.skip(({ browserName }) => browserName !== 'chromium', 'one browser is enough for layout checks');

const SIZES = [
  { w: 800, h: 600 },
  { w: 1024, h: 700 },
  { w: 1360, h: 860 },
  { w: 1920, h: 1080 },
] as const;

async function capture(
  page: Page,
  info: TestInfo,
  name: string,
  size: { w: number; h: number },
  theme: string,
): Promise<void> {
  await page.waitForTimeout(350); // thumbnails and pages paint asynchronously
  const file = `${name}-${size.w}x${size.h}-${theme}.png`;
  const body = await page.screenshot({ animations: 'disabled' });
  await info.attach(file, { body, contentType: 'image/png' });
  if (process.env.FOLIO_SHOTS_DIR) {
    mkdirSync(process.env.FOLIO_SHOTS_DIR, { recursive: true });
    await page.screenshot({ path: join(process.env.FOLIO_SHOTS_DIR, file), animations: 'disabled' });
  }
}

/** Nothing scrolls sideways, and nothing the user needs is pushed off the right edge of the window. */
async function noOverflow(page: Page, label: string): Promise<void> {
  const over = await page.evaluate(() => {
    const vw = window.innerWidth;
    const bad: string[] = [];
    for (const sel of ['#titlebar', '#modebar', '#toolbar', '#statusbar', '#main', '#home']) {
      const el = document.querySelector<HTMLElement>(sel);
      if (!el || el.offsetParent === null) continue;
      const r = el.getBoundingClientRect();
      if (r.right > vw + 1 || r.left < -1)
        bad.push(`${sel} spans ${Math.round(r.left)}..${Math.round(r.right)} of ${vw}`);
    }
    if (document.documentElement.scrollWidth > vw + 1)
      bad.push(`page scrolls sideways (${document.documentElement.scrollWidth} > ${vw})`);
    return bad;
  });
  expect(over, `${label}: horizontal overflow`).toEqual([]);
}

for (const theme of ['light', 'dark'] as const) {
  for (const size of SIZES) {
    test(`main screens at ${size.w}x${size.h} in the ${theme} theme @NFR-11`, async ({ app }, info) => {
      await app.emulateMedia({ colorScheme: theme, reducedMotion: 'reduce' });
      await app.setViewportSize({ width: size.w, height: size.h });
      await dismissCoach(app);

      // Home
      await expect(app.getByRole('heading', { name: 'Recent files' })).toBeVisible();
      await noOverflow(app, 'Home');
      await capture(app, info, 'home', size, theme);

      // A document in View
      await openPdf(app, 'acroform.pdf');
      await dismissCoach(app);
      await noOverflow(app, 'View');
      expect(
        (await app.locator('#toolbar').boundingBox())!.height,
        'View toolbar stays on at most two rows',
      ).toBeLessThanOrEqual(100);
      await capture(app, info, 'view', size, theme);

      // Fill & Sign
      await mode(app, 'Fill & Sign');
      await expect(app.getByRole('toolbar', { name: 'Fill & Sign' })).toBeVisible();
      await noOverflow(app, 'Fill & Sign');
      expect(
        (await app.locator('#toolbar').boundingBox())!.height,
        'Fill & Sign toolbar stays on at most two rows',
      ).toBeLessThanOrEqual(100);
      await capture(app, info, 'fill-sign', size, theme);

      // Edit with the field tools open (release 0.1.8: field editing moved here from Fill & Sign)
      await mode(app, 'Edit');
      await app.getByRole('button', { name: 'Create or edit fields' }).click();
      await expect(app.getByRole('button', { name: 'Done editing fields' })).toBeVisible();
      await noOverflow(app, 'Edit fields');
      await capture(app, info, 'edit-fields', size, theme);
    });
  }
}
