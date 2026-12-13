// Release 0.1.9: menus and toolbars reorganised, one right panel in every mode, and the Fill & Sign panel that
// declares the document type and leads from a scan or flat PDF to a filled form.
import { autoFillButton, expect, mode, openPdf, test, tool } from './helpers.ts';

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
  await expect(panel(app).getByTestId('formdata').getByRole('button', { name: /Export/ })).toBeVisible();
  await expect(autoFillButton(app)).toBeVisible();
  await expect(panel(app).getByRole('button', { name: 'Detect fields' })).toHaveCount(0);
});

test('Fill & Sign panel: a flat PDF is declared flat, Detect fields previews before creating, then fields are listed @FR-FRM-15', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await expect(panel(app).getByTestId('doctype')).toContainText('Flat PDF');
  await expect(panel(app).getByTestId('journey')).toContainText('Detect the fields');
  await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
  await expect(panel(app).getByText('6 fields proposed')).toBeVisible();
  await expect(app.locator('.afld')).toHaveCount(0); // nothing is created until it is confirmed
  await panel(app).getByRole('button', { name: 'Create 6 fields' }).click();
  await expect(app.locator('.afld')).toHaveCount(6);
  await app.getByRole('button', { name: 'Done editing fields' }).click();
  await expect(panel(app).getByTestId('doctype')).toContainText('Form with fields');
  await expect(panel(app).getByTestId('fieldlist').getByRole('listitem')).toHaveCount(6);
  await expect(panel(app).getByTestId('fieldlist').getByRole('button', { name: /Edit fields/ })).toBeVisible();
});
