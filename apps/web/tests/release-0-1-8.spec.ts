// Release 0.1.8 (cards 204, 206, 207, 209): Fill & Sign toolbar clean-up, side panel after Auto-fill only,
// Tab through Cover & type.
import { expect, mode, openPdf, test, tool } from './helpers.ts';

test('Cover & type puts the cursor in the first area; Tab and Shift+Tab walk the areas without leaving the form @FR-FRM-06 @FR-FRM-02', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Cover & type').click();
  const editor = app.getByRole('textbox', { name: 'Type here' });
  await expect(editor).toBeFocused();
  const first = (await editor.boundingBox())!;
  await app.keyboard.type('Rossi');
  await app.keyboard.press('Tab');
  await expect(editor).toBeFocused();
  const second = (await editor.boundingBox())!;
  // Reading order: the next area is lower on the page, or further right on the same line.
  expect(second.y > first.y + 2 || second.x > first.x).toBe(true);
  await expect(editor).toHaveValue('');
  await app.keyboard.press('Shift+Tab');
  await expect(editor).toBeFocused();
  const back = (await editor.boundingBox())!;
  expect(Math.round(back.y)).toBe(Math.round(first.y));
  await expect(editor).toHaveValue('');
  // Shift+Tab on the first area stays on it.
  await app.keyboard.press('Shift+Tab');
  await expect(editor).toBeFocused();
});

test('a click on the page while the first area is still empty places as usual @FR-FRM-06', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Cover & type').click();
  const editor = app.getByRole('textbox', { name: 'Type here' });
  await expect(editor).toBeFocused();
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.click(page.x + page.width / 2, page.y + 300);
  await expect(editor).toBeVisible();
  await expect(editor).toBeFocused();
});
