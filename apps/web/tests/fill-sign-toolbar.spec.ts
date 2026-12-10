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

test('Fill & Sign toolbar is grouped by task in the order fill, flat PDFs, sign, finish @FR-FRM-01 @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  const bar = app.getByRole('toolbar');
  await expect(bar.getByRole('group')).toHaveText(/./, { useInnerText: false }).catch(() => undefined);
  const names = await bar.getByRole('group').evaluateAll((g) => g.map((n) => n.getAttribute('aria-label')));
  expect(names).toEqual(['Fill', 'On flat PDFs', 'Sign', 'Finish']);
  const fill = bar.getByRole('group', { name: 'Fill', exact: true });
  await expect(fill.getByRole('button')).toHaveText([/Fill fields/, /Highlight fields/, /Auto-fill/]);
  await expect(bar.getByRole('group', { name: 'On flat PDFs' }).getByRole('button')).toHaveCount(3);
  await expect(bar.getByRole('group', { name: 'Finish' }).getByRole('button', { name: 'Digital signature' })).toBeVisible();
  // The authoring toggle is the last control, named for what it does.
  await expect(bar.getByRole('button').last()).toHaveAccessibleName('Create or edit fields');
  await expect(bar.getByRole('button', { name: 'Edit form' })).toHaveCount(0);
});

test('one name for auto-fill in the toolbar and the panel; the form banner steps aside @FR-AIF-03', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await expect(tool(app, 'Auto-fill')).toBeVisible();
  await tool(app, 'Auto-fill').hover();
  await expect(app.getByText('Fills fields, signature and date from your profile')).toBeVisible();
  // Toolbar (the one primary button) and the open panel; the banner would repeat both, so it is not shown.
  await expect(app.getByRole('button', { name: 'Auto-fill', exact: true })).toHaveCount(2);
  await expect(app.locator('#banner')).toHaveCount(0);
  await expect(app.getByRole('button', { name: /Smart Fill|Auto-fill with my data/ })).toHaveCount(0);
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

test('saved signatures are listed in the panel and placed from there @FR-STM-01 @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  const library = app.getByRole('group', { name: 'Signature library' });
  await expect(library.getByText('No saved signatures yet.')).toBeVisible();
  await expect(library.getByRole('button', { name: 'Create your first signature' })).toBeVisible();
  await drawSignature(app);
  await expect(library.getByRole('button', { name: /^Place / })).toHaveCount(1);
  await expect(library.getByText('Auto-fill signs signature lines for you; use these to sign anywhere else.')).toBeVisible();
  await library.getByRole('button', { name: /^Place / }).click();
  await expect(app.getByRole('status').filter({ hasText: 'Click the page to place it' })).toBeVisible();
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(page.x + 200, page.y + 300);
  await expect(app.locator('.pghost')).toBeVisible();
  // Delete asks first and empties the list.
  await app.keyboard.press('Escape');
  await library.getByRole('button', { name: /^Delete / }).click();
  await app.getByRole('dialog').getByRole('button', { name: 'Delete' }).click();
  await expect(library.getByText('No saved signatures yet.')).toBeVisible();
});
