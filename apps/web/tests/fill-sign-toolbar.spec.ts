// Fill & Sign toolbar and panel (release 0.1.5 cards 174-180): Tab into the form, one name for Auto-fill,
// grouped toolbar, one Date control, certificate signing apart from signature images, signature library.
import { autoFillButton, expect, mode, openPdf, test, tool, insertDate } from './helpers.ts';
import type { Page } from '@playwright/test';

async function drawSignature(app: Page): Promise<void> {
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
}

test('Tab goes from the mode switch straight into the form fields, not to the toolbar @FR-FRM-02', async ({ app }) => {
  await openPdf(app, 'acroform-multipage.pdf');
  await mode(app, 'Fill & Sign');
  await expect(app.locator('.fld').first()).toBeVisible();
  const field = (name: string) => app.locator(`.fld[aria-label="${name}"]`);
  await app.keyboard.press('Tab');
  await expect(field('p1.first')).toBeFocused();
  await app.keyboard.press('Tab');
  await expect(field('p1.second')).toBeFocused();
  await app.keyboard.press('Shift+Tab');
  await expect(field('p1.first')).toBeFocused();
});

test('Fill & Sign toolbar order: Cover & type, marks, Image, Date, Sign, Stamp, Form data, Finish @FR-FRM-01 @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  const bar = app.getByRole('toolbar');
  const names = await bar.getByRole('button').evaluateAll((b) => b.map((n) => n.getAttribute('aria-label')));
  expect(names).toEqual(['Cover & type', 'Check mark', 'Cross mark', 'Image', 'Date', 'Sign', 'Stamp', 'Form data', 'Finish']);
  for (const gone of ['Fill fields', 'Highlight fields', 'Auto-fill', 'More', 'Add', 'Create or edit fields', 'Digital signature'])
    await expect(bar.getByRole('button', { name: gone, exact: true })).toHaveCount(0);
  // Finish lists the steps that change the file, then the certificate steps.
  await tool(app, 'Finish').click();
  await expect(app.getByRole('menuitem')).toHaveText([/Flatten form/, /Flatten annotations/, /Sign with a certificate|Digital signature/, /Check digital signatures/]);
  await app.keyboard.press('Escape');
  // Fields are always highlighted.
  await expect(app.locator('.fld.hl').first()).toBeVisible();
});

test('Auto-fill is one step of the panel, with one name; the form banner is gone @FR-AIF-03', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await expect(autoFillButton(app)).toBeVisible();
  await expect(app.getByRole('button', { name: 'Auto-fill', exact: true })).toHaveCount(1);
  await expect(app.locator('#banner')).toHaveCount(0);
  await expect(app.getByRole('button', { name: /Smart Fill|Auto-fill with my data/ })).toHaveCount(0);
});

test('the Date menu lists the formats and places the default one; Stamp and Sign menus do not repeat it @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Sign').click();
  await expect(app.getByRole('menuitem', { name: 'Insert date' })).toHaveCount(0);
  await app.keyboard.press('Escape');
  await tool(app, 'Stamp').click();
  await expect(app.getByRole('menuitem', { name: /Date stamp/ })).toHaveCount(0);
  await expect(app.getByRole('menuitem', { name: 'Manage stamps…' })).toBeVisible();
  await app.keyboard.press('Escape');
  await tool(app, 'Date').click();
  await expect(app.getByRole('menuitem').first()).toBeVisible();
  expect(await app.getByRole('menuitem').count()).toBeGreaterThan(1);
  await app.keyboard.press('Escape');
  await insertDate(app);
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(page.x + 200, page.y + 300);
  await expect(app.locator('.pghost')).toBeVisible();
});

test('saved signatures are listed in the Sign menu and placed from there @FR-STM-01 @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Sign').click();
  await expect(app.getByRole('menuitem', { name: 'No signature yet' })).toBeVisible();
  await app.keyboard.press('Escape');
  await drawSignature(app);
  await tool(app, 'Sign').click();
  await app.locator('.sigprev').first().click();
  await expect(app.getByRole('status').filter({ hasText: 'Click the page to place it' })).toBeVisible();
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(page.x + 200, page.y + 300);
  await expect(app.locator('.pghost')).toBeVisible();
});
