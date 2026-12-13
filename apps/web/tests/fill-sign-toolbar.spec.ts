// Fill & Sign toolbar and panel (release 0.1.5 cards 174-180): Tab into the form, one name for Auto-fill,
// grouped toolbar, one Date control, certificate signing apart from signature images, signature library.
import { expect, mode, openPdf, test, tool } from './helpers.ts';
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

test('Fill & Sign toolbar has no group titles, only fills, and ends with the Highlight fields toggle @FR-FRM-01 @FR-FRM-02 @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  const bar = app.getByRole('toolbar');
  for (const title of ['On flat PDFs', 'Finish']) await expect(bar.getByText(title, { exact: true })).toHaveCount(0);
  await expect(bar.locator('.glbl')).toHaveCount(0);
  await expect(bar.getByRole('group')).toHaveCount(0);
  // Field editing belongs to Edit mode now.
  await expect(bar.getByRole('button', { name: 'Create or edit fields' })).toHaveCount(0);
  await expect(bar.getByRole('button', { name: 'Edit form' })).toHaveCount(0);
  await expect(bar.getByRole('button', { name: 'Digital signature' })).toBeVisible();
  await expect(bar.getByRole('button', { name: 'Form data' })).toBeVisible();
  // Highlight fields is the last control: an on/off toggle that shares its state with the page.
  const hl = bar.getByRole('button').last();
  await expect(hl).toHaveAccessibleName('Highlight fields');
  const was = (await hl.getAttribute('aria-pressed')) === 'true';
  await hl.click();
  await expect(hl).toHaveAttribute('aria-pressed', String(!was));
  await hl.click();
  await expect(hl).toHaveAttribute('aria-pressed', String(was));
});

test('Edit mode owns field creation: Create or edit fields opens the field tools and Done returns @FR-FRM-17', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Edit');
  const bar = app.getByRole('toolbar');
  await bar.getByRole('button', { name: 'Create or edit fields' }).click();
  await expect(bar.getByRole('button', { name: 'Done editing fields' })).toBeVisible();
  await expect(bar.getByRole('button', { name: 'Text', exact: true })).toBeVisible();
  // Leaving Edit ends field editing.
  await mode(app, 'Fill & Sign');
  await expect(bar.getByRole('button', { name: 'Done editing fields' })).toHaveCount(0);
  await mode(app, 'Edit');
  await expect(bar.getByRole('button', { name: 'Create or edit fields' })).toBeVisible();
});

test('the side panel appears only after Auto-fill and has no button the toolbar already has @FR-AIF-03', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  const panel = app.getByRole('complementary', { name: 'Inspector' });
  await expect(panel).toHaveCount(0);
  await expect(tool(app, 'Auto-fill')).toBeVisible();
  await tool(app, 'Auto-fill').hover();
  await expect(app.getByText('Fills fields, signature and date from your profile')).toBeVisible();
  // Highlight fields is a toggle on the toolbar; it is not repeated anywhere else on the page.
  await expect(app.getByRole('button', { name: 'Highlight fields' })).toHaveCount(1);
  await expect(app.getByRole('button', { name: 'Auto-fill', exact: true })).toHaveCount(1);
  // Without a profile nothing runs, so there is still nothing to list: no panel (the results panel is covered in ai.spec).
  await tool(app, 'Auto-fill').click();
  await expect(panel).toHaveCount(0);
  await expect(app.getByRole('button', { name: /Smart Fill|Auto-fill with my data/ })).toHaveCount(0);
});

test('the Form data menu exports, imports and resets the values @FR-FRM-05', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await app.getByRole('toolbar').getByRole('button', { name: 'Form data' }).click();
  for (const item of ['Export data…', 'Import data…', 'Reset form'])
    await expect(app.getByRole('menuitem', { name: item })).toBeVisible();
});

test('the Date button places today at once; its arrow lists the formats; Stamp and Sign menus do not repeat it @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Sign').click();
  await expect(app.getByRole('menuitem', { name: 'Insert date' })).toHaveCount(0);
  await app.keyboard.press('Escape');
  await tool(app, 'Date formats').click();
  await expect(app.getByRole('menuitem').first()).toBeVisible();
  expect(await app.getByRole('menuitem').count()).toBeGreaterThan(1);
  await app.keyboard.press('Escape');
  await tool(app, 'Insert date').click();
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(page.x + 200, page.y + 300);
  await expect(app.locator('.pghost')).toBeVisible();
});

test('saved signatures are listed in the Sign menu and placed from there; the panel has no library @FR-STM-01 @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await expect(app.getByRole('group', { name: 'Signature library' })).toHaveCount(0);
  await drawSignature(app);
  await tool(app, 'Sign').click();
  const saved = app.getByRole('menu').getByRole('button').filter({ has: app.locator('img') });
  await expect(saved).toHaveCount(1);
  await saved.click();
  await expect(app.getByRole('status').filter({ hasText: 'Click the page to place it' })).toBeVisible();
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(page.x + 200, page.y + 300);
  await expect(app.locator('.pghost')).toBeVisible();
});
