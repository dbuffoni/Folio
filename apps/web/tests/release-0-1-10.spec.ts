// Release 0.1.10: the Fill & Sign panel manages the fields (Add field, one list, rename, edit, delete),
// shows a plain set of tools, highlights the selected candidate, and never clips its content.
import type { Page } from '@playwright/test';
import { addField, autoFillButton, expect, mode, openPdf, test } from './helpers.ts';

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

/** Elements of the panel whose box leaves the panel's own box, or whose content is cut off by its box. */
async function clipped(app: Page): Promise<string[]> {
  return app.evaluate(() => {
    const root = document.querySelector('#inspector') as HTMLElement;
    const box = root.getBoundingClientRect();
    const out: string[] = [];
    if (root.scrollWidth > root.clientWidth + 1) out.push(`panel scrolls sideways (${root.scrollWidth} > ${root.clientWidth})`);
    for (const el of root.querySelectorAll<HTMLElement>('*')) {
      const r = el.getBoundingClientRect();
      if (r.width === 0 || r.height === 0) continue;
      if (r.right > box.right + 1 || r.left < box.left - 1) out.push(`${el.tagName}.${el.className} ${el.textContent?.slice(0, 30)} leaves the panel`);
      else if (['BUTTON', 'LABEL', 'SPAN', 'P', 'B'].includes(el.tagName) && el.scrollWidth > el.clientWidth + 1 && getComputedStyle(el).textOverflow !== 'ellipsis' && getComputedStyle(el).display !== 'inline')
        out.push(`${el.tagName}.${el.className} ${el.textContent?.slice(0, 30)} is cut (${el.scrollWidth} > ${el.clientWidth})`);
    }
    return out;
  });
}

for (const size of SIZES) {
  test(`panel: nothing is clipped at ${size.width}x${size.height}, flat PDF, candidates and details @NFR-11`, async ({ app }) => {
    await app.setViewportSize(size);
    await openPdf(app, 'flat-form.pdf');
    await mode(app, 'Fill & Sign');
    await openPanel(app);
    expect(await clipped(app)).toEqual([]);
    await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
    await expect(panel(app).getByText('6 fields proposed')).toBeVisible();
    expect(await clipped(app)).toEqual([]);
    await panel(app).getByRole('button', { name: 'Create 6 fields' }).click();
    await expect(panel(app).getByTestId('fieldlist').getByRole('listitem')).toHaveCount(6);
    await panel(app).getByRole('button', { name: /^Edit properties of/ }).first().click();
    await expect(panel(app).getByLabel('Name', { exact: true })).toBeVisible();
    expect(await clipped(app)).toEqual([]);
    await panel(app).getByRole('button', { name: 'Back' }).click();
    expect(await clipped(app)).toEqual([]);
  });
}

test('panel: a plain set of tools per document type, no steps, no numbers @FR-FRM-15', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await expect(panel(app).getByText('From document to form')).toHaveCount(0);
  await expect(panel(app).locator('ol')).toHaveCount(0);
  await expect(panel(app).getByTestId('tools').getByRole('heading', { name: 'Tools' })).toBeVisible();
  await expect(autoFillButton(app)).toBeVisible();
  await expect(panel(app).getByText('Sign and finish')).toHaveCount(0);
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await expect(autoFillButton(app)).toBeVisible();
  await expect(panel(app).getByTestId('tools').locator('ul').getByRole('button')).toHaveCount(1);
});

test('Add field: the panel adds, renames, edits and deletes fields; the toolbar has no field tools @FR-FRM-08 @FR-FRM-11', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  const toolbar = app.getByRole('toolbar');
  for (const name of ['Check box', 'Radio button', 'Dropdown', 'List box', 'Done editing fields']) await expect(toolbar.getByRole('button', { name })).toHaveCount(0);
  // Always there, even though the document has no field yet; the menu offers the eight types.
  await panel(app).getByRole('button', { name: 'Add field', exact: true }).click();
  await expect(app.getByRole('menuitem')).toHaveCount(8);
  await app.keyboard.press('Escape');

  const page = app.locator('.pv').first();
  const box = (await page.boundingBox())!;
  await addField(app, 'Text');
  await expect(panel(app).getByText(/draw the field on the page/i)).toBeVisible();
  await app.mouse.move(box.x + 120, box.y + 200);
  await app.mouse.down();
  await app.mouse.move(box.x + 320, box.y + 232, { steps: 4 });
  await app.mouse.up();
  // The new field is selected, its name ready to type.
  const name = panel(app).getByLabel('Name', { exact: true });
  await expect(name).toBeFocused();
  await name.fill('Customer');
  await name.press('Enter');
  await panel(app).getByRole('button', { name: 'Back' }).click();
  const list = panel(app).getByTestId('fieldlist');
  await expect(list.getByRole('listitem')).toHaveCount(1);
  await expect(list.getByText('Customer')).toBeVisible();

  // Inline rename from the list: Esc cancels, Enter confirms.
  await list.getByRole('button', { name: 'Rename Customer' }).click();
  await list.getByRole('textbox', { name: 'Rename' }).fill('Ignored');
  await app.keyboard.press('Escape');
  await expect(list.getByText('Customer')).toBeVisible();
  await list.getByRole('button', { name: 'Rename Customer' }).click();
  await list.getByRole('textbox', { name: 'Rename' }).fill('Client');
  await app.keyboard.press('Enter');
  await expect(list.getByText('Client', { exact: true })).toBeVisible();

  // Edit properties of that field, from its row.
  await list.getByRole('button', { name: 'Edit properties of Client' }).click();
  await panel(app).getByRole('checkbox', { name: 'Required' }).check();
  await panel(app).getByRole('button', { name: 'Back' }).click();

  // Delete from the row; undo brings it back.
  await list.getByRole('button', { name: 'Delete Client' }).click();
  await expect(list.getByRole('listitem')).toHaveCount(0);
  await app.getByRole('button', { name: 'Undo', exact: true }).click();
  await expect(list.getByRole('listitem')).toHaveCount(1);
});

test('candidates: rename before creating, the selected one stands out on the page and the link works both ways @FR-FRM-15', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
  await expect(panel(app).getByText('6 fields proposed')).toBeVisible();
  const cands = panel(app).getByTestId('proposals');
  const rows = cands.getByRole('listitem');
  await expect(rows).toHaveCount(6);
  await expect(app.locator('.aprop.sel')).toHaveCount(0);

  // Select a row: that one candidate is drawn differently (thicker outline), the others are not.
  await rows.nth(2).getByRole('button', { name: /·/ }).click();
  const sel = app.locator('.aprop.sel');
  await expect(sel).toHaveCount(1);
  const other = app.locator('.aprop:not(.sel)').first();
  const width = (l: import('@playwright/test').Locator) => l.evaluate((e) => getComputedStyle(e).borderTopWidth);
  expect(parseFloat(await width(sel))).toBeGreaterThan(parseFloat(await width(other)));
  expect(await sel.evaluate((e) => getComputedStyle(e).borderTopColor)).not.toBe(await other.evaluate((e) => getComputedStyle(e).borderTopColor));

  // Click another one on the page: its row is the selected one.
  await app.locator('.aprop').nth(4).click();
  await expect(rows.nth(4)).toHaveClass(/sel/);
  await expect(rows.nth(2)).not.toHaveClass(/sel/);

  // Rename the first one, then create: that is the field name.
  await rows.nth(0).getByRole('button', { name: /^Rename / }).click();
  await rows.nth(0).getByRole('textbox', { name: 'Rename' }).fill('Surname');
  await app.keyboard.press('Enter');
  await expect(rows.nth(0)).toContainText('Surname');
  await cands.getByRole('button', { name: /^Create \d+ fields?$/ }).click();
  await expect(panel(app).getByTestId('fieldlist').getByText('Surname', { exact: true })).toBeVisible();
});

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
      await openPdf(app, 'flat-form.pdf');
      await mode(app, 'Fill & Sign');
      await openPanel(app);
      await shot('panel-flat');
      await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
      await expect(panel(app).getByText('6 fields proposed')).toBeVisible();
      await panel(app).getByTestId('proposals').getByRole('listitem').nth(1).getByRole('button', { name: /·/ }).click();
      await shot('panel-candidates-selected');
      await panel(app).getByRole('button', { name: 'Create 6 fields' }).click();
      await expect(panel(app).getByTestId('fieldlist').getByRole('listitem')).toHaveCount(6);
      await panel(app).getByTestId('fieldlist').getByRole('button', { name: /^Rename / }).first().click();
      await shot('panel-rename');
      await app.keyboard.press('Escape');
      await panel(app).getByRole('button', { name: /^Edit properties of/ }).first().click();
      await shot('panel-field-details');
    });
  }
}
