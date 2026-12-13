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

test('the status bar panel toggle and F5 do nothing in Fill & Sign until Auto-fill has results; other modes keep them @FR-VIEW-01 @FR-AIF-03', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  const toggle = app.locator('#statusbar').getByRole('button', { name: 'Toggle inspector' });
  // Annotate has a panel: the toggle is live and F5 closes it.
  await mode(app, 'Annotate');
  await expect(toggle).not.toHaveAttribute('aria-disabled', 'true');
  await expect(toggle).toHaveAttribute('aria-pressed', 'true');
  await toggle.click();
  await expect(toggle).toHaveAttribute('aria-pressed', 'false');
  await app.keyboard.press('F5');
  await expect(toggle).toHaveAttribute('aria-pressed', 'true');
  // Fill & Sign without Auto-fill results: nothing to show, so the toggle says so and neither it nor F5 changes anything.
  await mode(app, 'Fill & Sign');
  await expect(toggle).toHaveAttribute('aria-disabled', 'true');
  await expect(toggle).toHaveAttribute('aria-pressed', 'false');
  await toggle.hover();
  await expect(app.getByText('Appears after Auto-fill')).toBeVisible();
  await toggle.click({ force: true });
  await app.keyboard.press('F5');
  await expect(app.getByRole('complementary', { name: 'Inspector' })).toHaveCount(0);
  await expect(toggle).toHaveAttribute('aria-disabled', 'true');
  // Back in Annotate the panel is still open: the clicks above did not touch it.
  await mode(app, 'Annotate');
  await expect(toggle).toHaveAttribute('aria-pressed', 'true');
});

test('Fill & Sign keeps its main button labels at 1360 px in one row and folds the secondary ones to icons @FR-FRM-01 @NFR-11', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  const bar = app.getByRole('toolbar');
  const shown = (name: string) =>
    bar.getByRole('button', { name, exact: true }).locator('.lbl').evaluate((el) => {
      const r = el.getBoundingClientRect();
      return r.width > 8 && r.height > 8;
    });
  for (const [w, h] of [[1360, 860], [1280, 800], [1181, 800]] as const) {
    await app.setViewportSize({ width: w, height: h });
    for (const name of ['Fill fields', 'Auto-fill', 'Cover & type', 'Check mark', 'Cross mark', 'Sign'])
      expect(await shown(name), `${name} at ${w}px`).toBe(true);
    // Secondary buttons are icons (their names stay for screen readers).
    for (const name of ['Stamp', 'Form data', 'Highlight fields'])
      expect(await shown(name), `${name} at ${w}px`).toBe(false);
    expect((await bar.boundingBox())!.height, `one row at ${w}px`).toBeLessThan(60);
  }
  // Wide windows have room for every label.
  await app.setViewportSize({ width: 1600, height: 900 });
  for (const name of ['Stamp', 'Form data', 'Highlight fields']) expect(await shown(name)).toBe(true);
  expect((await bar.boundingBox())!.height).toBeLessThan(60);
});
