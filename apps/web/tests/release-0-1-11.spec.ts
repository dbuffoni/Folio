// Release 0.1.11: Fill & Sign panel usability. Field editing is always announced and ends with Esc or a mode
// change, the document type is a suggestion to confirm, the panel needs no scroll for a typical form, Add field is
// obvious on a document with no fields, the narrow drawer leaves the page free while a field is placed, and the
// Auto-fill profile is one click away.
import type { Page } from '@playwright/test';
import { addField, expect, mode, openPdf, test } from './helpers.ts';

const panel = (app: Page) => app.getByRole('complementary', { name: 'Inspector' });
const SIZES = [
  { width: 800, height: 600 },
  { width: 1024, height: 700 },
  { width: 1360, height: 860 },
  { width: 1920, height: 1080 },
];

async function openPanel(app: Page): Promise<void> {
  if (!(await panel(app).isVisible())) await app.getByRole('button', { name: 'Toggle inspector' }).first().click();
  await expect(panel(app)).toBeVisible();
}
/** True when `el` is inside the part of the window the user sees, without scrolling anything. */
const inView = (app: Page, selector: string) =>
  app.evaluate((s) => {
    const el = document.querySelector(s) as HTMLElement | null;
    if (!el) return false;
    const host = document.querySelector('#inspector') as HTMLElement;
    const r = el.getBoundingClientRect();
    const h = host.getBoundingClientRect();
    return r.width > 0 && r.top >= h.top - 1 && r.bottom <= Math.min(h.bottom, window.innerHeight) + 1;
  }, selector);

test('field editing: an indicator is always shown, Esc and changing mode end it @FR-FRM-08', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await openPanel(app);
  await expect(app.getByTestId('editstrip')).toHaveCount(0);
  await addField(app, 'Text');
  const strip = app.getByTestId('editstrip');
  await expect(strip).toBeVisible();
  await expect(strip).toContainText('Editing fields');
  await expect(strip).toContainText('Text: draw the field on the page');
  // Esc lets go of the armed tool first, the strip stays; a second Esc leaves editing.
  await app.keyboard.press('Escape');
  await expect(strip).toBeVisible();
  await expect(strip).not.toContainText('draw the field');
  await app.keyboard.press('Escape');
  await expect(strip).toHaveCount(0);
  // Leaving Fill & Sign switches the overlay off by itself.
  await addField(app, 'Check box');
  await expect(strip).toBeVisible();
  await mode(app, 'View');
  await mode(app, 'Fill & Sign');
  await expect(app.getByTestId('editstrip')).toHaveCount(0);
  // The strip's own button is the visible way out.
  await addField(app, 'Text');
  await panel(app).getByTestId('done-editing').getByRole('button', { name: 'Done editing fields' }).click();
  await expect(app.getByTestId('editstrip')).toHaveCount(0);
});

test('document type: guessed, shown as a suggestion, confirmed or changed, never blocking @FR-FRM-15', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await openPanel(app);
  const kind = panel(app).getByTestId('doctype');
  await expect(kind).toContainText('Plain document');
  await expect(kind).toContainText('Is that right?');
  // Nothing waits for the answer: the panel works at once.
  await expect(panel(app).getByRole('button', { name: 'Add field', exact: true })).toBeEnabled();
  await kind.getByRole('button', { name: 'Yes' }).click();
  await expect(kind).not.toContainText('Is that right?');
  await expect(kind).toContainText('Plain document');
  // Change it: the choice is taken at once and the panel follows (scanned pages offer text recognition).
  await kind.getByRole('button', { name: 'Change' }).click();
  await expect(kind.getByRole('radio')).toHaveCount(3);
  await kind.getByRole('radio', { name: 'Scanned pages' }).click();
  await expect(kind).toContainText('Scanned pages');
  await expect(panel(app).getByTestId('tools')).toContainText('Recognise the text');
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await expect(panel(app).getByTestId('doctype')).toContainText('Form with fields');
});

test('sections fold and the choice is kept @NFR-11', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await openPanel(app);
  const tools = panel(app).getByTestId('tools');
  const head = tools.getByRole('button', { name: 'Tools' });
  await expect(head).toHaveAttribute('aria-expanded', 'true');
  await head.click();
  await expect(head).toHaveAttribute('aria-expanded', 'false');
  await expect(tools.getByRole('button', { name: 'Auto-fill' })).toHaveCount(0);
  expect(await app.evaluate(() => localStorage.getItem('folio.panel.sections'))).toContain('"tools":false');
  await mode(app, 'View');
  await mode(app, 'Fill & Sign');
  await expect(head).toHaveAttribute('aria-expanded', 'false');
  await head.click();
  await expect(tools.getByRole('button', { name: 'Auto-fill' })).toBeVisible();
});

for (const size of SIZES) {
  test(`panel: ${size.width}x${size.height} a typical form needs no scrolling at 1360x860 and up, Add field always in view @NFR-11`, async ({ app }) => {
    await app.setViewportSize(size);
    await openPdf(app, 'acroform.pdf');
    await mode(app, 'Fill & Sign');
    await openPanel(app);
    const add = '#inspector [data-testid=fieldlist] .btn.primary';
    expect(await inView(app, add), 'Add field in view').toBe(true);
    if (size.width >= 1360) {
      const overflow = await app.evaluate(() => {
        const el = document.querySelector('#inspector') as HTMLElement;
        return el.scrollHeight - el.clientHeight;
      });
      expect(overflow, 'the panel scrolls').toBeLessThanOrEqual(1);
    }
  });
}

test('no fields: Add field is the first, primary control and the empty state points to it @FR-FRM-08', async ({ app }) => {
  await app.setViewportSize({ width: 1024, height: 700 });
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await openPanel(app);
  const list = panel(app).getByTestId('fieldlist');
  const add = list.getByRole('button', { name: 'Add field', exact: true });
  await expect(add).toBeVisible();
  expect(await inView(app, '#inspector [data-testid=fieldlist] .btn.primary')).toBe(true);
  await expect(add).toHaveClass(/primary/);
  await expect(list.locator('#sec-fields button').first()).toHaveText(/Add field/);
  await expect(list.getByTestId('nofields')).toContainText('Add field');
  // Reachable by keyboard.
  await add.focus();
  await expect(add).toBeFocused();
  await app.keyboard.press('Enter');
  await expect(app.getByRole('menuitem')).toHaveCount(8);
});

for (const size of [SIZES[0]!, SIZES[1]!]) {
  test(`drawer at ${size.width}x${size.height}: choosing a field type frees the page, a click on it creates the field @FR-FRM-08`, async ({ app }) => {
    await app.setViewportSize(size);
    await openPdf(app, 'text.pdf');
    await mode(app, 'Fill & Sign');
    await openPanel(app);
    await addField(app, 'Text');
    // The drawer closes by itself; the page stays free and says what is armed.
    await expect(panel(app)).toBeHidden();
    await expect(app.getByTestId('editstrip-page')).toContainText('draw the field on the page');
    const box = (await app.locator('.pv').first().boundingBox())!;
    // The right edge of the page, where the drawer was.
    const x = Math.min(box.x + box.width - 60, size.width - 60);
    await app.mouse.click(x, box.y + 200);
    await expect(app.getByTestId('editstrip-page')).toBeVisible();
    await app.getByRole('button', { name: 'Toggle inspector' }).first().click();
    await expect(panel(app).getByTestId('fieldlist').getByRole('listitem').or(panel(app).getByLabel('Name', { exact: true }))).toHaveCount(1);
  });
}

test('Auto-fill: the profile is chosen next to the action and remembered @FR-AIF-01', async ({ app }) => {
  await app.getByRole('button', { name: 'Settings' }).click();
  const settings = app.getByRole('dialog', { name: 'Settings' });
  await settings.getByRole('button', { name: 'Profiles' }).click();
  for (const name of ['Personal', 'Work']) {
    await settings.getByRole('textbox', { name: 'New profile' }).fill(name);
    await settings.getByRole('button', { name: 'Add', exact: true }).click();
    await settings.getByRole('button', { name: 'Back', exact: true }).click();
  }
  await settings.getByRole('button', { name: 'Close' }).click();
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await openPanel(app);
  const pick = panel(app).getByRole('combobox', { name: 'Profile' });
  await expect(pick).toBeVisible();
  await pick.selectOption({ label: 'Work' });
  const chosen = await pick.inputValue();
  expect(await app.evaluate(() => localStorage.getItem('folio.autofill.profile'))).toBeTruthy();
  await panel(app).getByRole('button', { name: 'Auto-fill', exact: true }).click();
  // Auto-fill runs with the chosen profile.
  await expect(app.locator('#sfp')).toHaveValue(chosen);
});

/** Elements of the panel that leave it, or whose text is cut off. */
async function clipped(app: Page): Promise<string[]> {
  return app.evaluate(() => {
    const root = document.querySelector('#inspector') as HTMLElement | null;
    if (!root) return [];
    const box = root.getBoundingClientRect();
    const out: string[] = [];
    if (root.scrollWidth > root.clientWidth + 1) out.push(`panel scrolls sideways (${root.scrollWidth} > ${root.clientWidth})`);
    for (const el of root.querySelectorAll<HTMLElement>('*')) {
      const r = el.getBoundingClientRect();
      if (r.width === 0 || r.height === 0) continue;
      if (getComputedStyle(el).opacity === '0') continue;
      if (r.right > box.right + 1 || r.left < box.left - 1) out.push(`${el.tagName}.${el.className} ${el.textContent?.slice(0, 30)} leaves the panel`);
    }
    return out;
  });
}

// Not a check: writes the panel screenshots (4 sizes x 2 themes) when FOLIO_SHOTS_DIR is set.
for (const theme of ['light', 'dark'] as const) {
  for (const size of SIZES) {
    test(`panel screenshots ${size.width}x${size.height} ${theme} @NFR-11`, async ({ app }) => {
      test.skip(!process.env.FOLIO_SHOTS_DIR, 'set FOLIO_SHOTS_DIR to write the screenshots');
      const dir = process.env.FOLIO_SHOTS_DIR!;
      await app.emulateMedia({ colorScheme: theme, reducedMotion: 'reduce' });
      await app.setViewportSize(size);
      const shot = async (name: string): Promise<void> => {
        expect(await clipped(app), `${name} is not clipped`).toEqual([]);
        await app.waitForTimeout(350);
        await app.screenshot({ path: `${dir}/${name}-${size.width}x${size.height}-${theme}.png`, animations: 'disabled' });
      };
      await app.getByRole('button', { name: 'Settings' }).click();
      const settings = app.getByRole('dialog', { name: 'Settings' });
      await settings.getByRole('button', { name: 'Profiles' }).click();
      for (const name of ['Personal', 'Work']) {
        await settings.getByRole('textbox', { name: 'New profile' }).fill(name);
        await settings.getByRole('button', { name: 'Add', exact: true }).click();
        await settings.getByRole('button', { name: 'Back', exact: true }).click();
      }
      await settings.getByRole('button', { name: 'Close' }).click();
      await openPdf(app, 'acroform.pdf');
      await mode(app, 'Fill & Sign');
      await openPanel(app);
      await shot('main-form');
      await openPdf(app, 'flat-form.pdf');
      await mode(app, 'Fill & Sign');
      await openPanel(app);
      await shot('main-no-fields');
      await panel(app).getByTestId('doctype').getByRole('button', { name: 'Yes' }).click();
      await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
      await expect(panel(app).getByText('6 fields proposed')).toBeVisible();
      await shot('candidates');
      await panel(app).getByRole('button', { name: 'Create 6 fields' }).click();
      await expect(panel(app).getByTestId('fieldlist').getByRole('listitem')).toHaveCount(6);
      await shot('main-with-fields');
      await panel(app).getByTestId('fieldlist').getByRole('listitem').nth(1).hover();
      await shot('main-row-hover');
      await panel(app).getByRole('button', { name: /^Edit properties of/ }).first().click();
      await shot('details');
      await panel(app).getByRole('button', { name: 'Back' }).click();
      // Field editing is off again after Back; arm a tool and look at the page and the panel.
      await addField(app, 'Text');
      await shot('armed-panel-open');
      if (size.width < 1100) {
        await expect(panel(app)).toBeHidden();
        await shot('armed-drawer-closed');
        await app.getByRole('button', { name: 'Toggle inspector' }).first().click();
        await shot('drawer-open');
      }
    });
  }
}
