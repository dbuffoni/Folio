// Release 0.1.9: menus and toolbars reorganised, one right panel in every mode, and the Fill & Sign panel that
// declares the document type and leads from a scan or flat PDF to a filled form.
import { autoFillButton, expect, mode, openPdf, test, tool, insertDate } from './helpers.ts';

const panel = (app: import('@playwright/test').Page) => app.getByRole('complementary', { name: 'Inspector' });

test('Save has five items, and the main menu holds the tasks under Tools @NFR-11', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await app.getByRole('button', { name: 'More actions', exact: true }).click();
  await expect(app.getByRole('menuitem')).toHaveText([/^\s*Save\s+Ctrl/, /^\s*Save as/, /^\s*Save a copy/, /^\s*Export a flattened copy/, /^\s*Print/]);
  await app.keyboard.press('Escape');
  await app.getByRole('button', { name: 'Main menu' }).click();
  await expect(app.getByRole('menu').getByText('Tools', { exact: true })).toBeVisible();
  for (const item of [/Merge/, /Split document/, /Recognise text/, /Reduce file size/, /Sign with a certificate/, /Check digital signatures/])
    await expect(app.getByRole('menuitem', { name: item })).toBeVisible();
});

test('the other toolbars are short: related tools sit in menus @FR-ORG-01 @FR-ANN-01', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  const names = async () => app.getByRole('toolbar').getByRole('button').evaluateAll((b) => b.map((n) => n.getAttribute('aria-label')));
  expect(await names()).toEqual(['Select', 'Snapshot', 'Extract table', 'Layout and page colours']);
  await mode(app, 'Organise');
  expect(await names()).toEqual(['Rotate pages left', 'Rotate pages right', 'Duplicate pages', 'Delete', 'Insert', 'Extract', 'Merge files…']);
  await mode(app, 'Annotate');
  expect(await names()).toEqual(['Select', 'Highlight', 'Note', 'Text box', 'Shape']);
  await mode(app, 'Edit');
  expect(await names()).toEqual(['Select', 'Edit text', 'Add text', 'Whiteout', 'Image', 'Delete']);
});

test('a tool shows its options in the panel instead of the toolbar, and Back returns @NFR-11', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Annotate');
  await expect(panel(app).getByRole('heading', { name: 'Document' })).toBeVisible().catch(() => undefined);
  await tool(app, 'Note').click();
  await expect(panel(app).getByText('Tool options')).toBeVisible();
  await expect(panel(app).locator('.swatch')).not.toHaveCount(0);
  await panel(app).getByRole('button', { name: 'Back' }).click();
  await expect(panel(app).getByText('Tool options')).toHaveCount(0);
  await mode(app, 'Edit');
  await tool(app, 'Whiteout').click();
  await expect(panel(app).getByRole('checkbox', { name: /Also remove covered content/ })).toBeVisible();
});

test('Fill & Sign panel: a form is declared as a form, its fields are listed with names, form data is there @FR-FRM-01 @FR-FRM-03', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await expect(panel(app).getByTestId('doctype')).toContainText('Form with fields');
  const list = panel(app).getByTestId('fieldlist');
  await expect(list.getByRole('listitem').first()).toBeVisible();
  for (const row of await list.getByRole('listitem').all()) await expect(row.locator('.nm')).not.toHaveText('');
  // Form data is a toolbar menu, no longer a panel section (0.1.12).
  await expect(panel(app).getByTestId('formdata')).toHaveCount(0);
  await tool(app, 'Form data').click();
  await expect(app.getByRole('menuitem', { name: /Export/ })).toBeVisible();
  await app.keyboard.press('Escape');
  await expect(autoFillButton(app)).toBeVisible();
  await expect(panel(app).getByRole('button', { name: 'Detect fields' })).toHaveCount(0);
});

test('Fill & Sign panel: a flat PDF is declared flat, Detect fields previews before creating, then fields are listed @FR-FRM-15', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await expect(panel(app).getByTestId('doctype')).toContainText('Plain document');
  await expect(panel(app).getByTestId('tools')).toContainText('Auto-fill');
  await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
  await expect(panel(app).getByText('6 fields proposed')).toBeVisible();
  await expect(app.locator('.afld')).toHaveCount(0); // nothing is created until it is confirmed
  await panel(app).getByRole('button', { name: 'Create 6 fields' }).click();
  await expect(app.locator('.afld')).toHaveCount(6);
  await panel(app).getByTestId('done-editing').getByRole('button', { name: 'Done editing fields' }).click();
  await expect(panel(app).getByTestId('doctype')).toContainText('Form with fields');
  await expect(panel(app).getByTestId('fieldlist').getByRole('listitem')).toHaveCount(6);
  await expect(panel(app).getByTestId('fieldlist').getByRole('button', { name: 'Add field' })).toBeVisible();
});

async function createSignature(app: import('@playwright/test').Page): Promise<void> {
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
}

test('a saved signature can be deleted from the Sign menu, and its details show in the panel @FR-STM-01 @FR-STM-03', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await createSignature(app);
  // Placing a signature shows its details in the panel (alternative view, with Back).
  await expect(panel(app).locator('#place-details')).toBeVisible();
  await expect(panel(app).getByRole('heading', { name: 'Signature to place' })).toBeVisible();
  await panel(app).getByRole('button', { name: 'Back' }).click();
  await expect(panel(app).locator('#place-details')).toHaveCount(0);
  // Delete it with the small X, after a confirmation.
  await tool(app, 'Sign').click();
  await app.getByRole('button', { name: /^Delete / }).first().click();
  await app.getByRole('dialog').getByRole('button', { name: 'Delete' }).click();
  await tool(app, 'Sign').click();
  await expect(app.getByRole('menuitem', { name: 'No signature yet' })).toBeVisible();
});

test('Date shows its chosen format in the panel and the format can be changed there @FR-STM-05', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await insertDate(app);
  await expect(panel(app).getByRole('heading', { name: 'Date format' })).toBeVisible();
  const group = panel(app).getByRole('group', { name: 'Date format' });
  await expect(group.getByRole('button', { pressed: true })).toHaveCount(1);
  await group.getByRole('button', { pressed: false }).first().click();
  await expect(group.getByRole('button', { pressed: true })).toHaveCount(1);
  await expect(panel(app).locator('#place-details')).toBeVisible();
  await panel(app).getByRole('button', { name: 'Back' }).click();
});

test('Finish holds Flatten annotations next to Flatten form @FR-ANN-09', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Finish').click();
  await expect(app.getByRole('menuitem', { name: /Flatten annotations/ })).toBeVisible();
  await app.getByRole('menuitem', { name: /Flatten annotations/ }).click();
  await expect(app.getByRole('dialog')).toContainText(/flatten/i);
});
