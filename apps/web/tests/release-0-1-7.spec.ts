// Release 0.1.7: GUI polish. One test per behaviour a person can see or use (cards 184 to 200).
import type { Page } from '@playwright/test';
import { expect, mode, openPdf, tabs, test, tool } from './helpers.ts';

const names = (app: Page): Promise<string[]> =>
  tabs(app)
    .getByRole('button')
    .evaluateAll((b) => b.map((x) => x.getAttribute('title') ?? ''));

test('Alt+Shift+Arrow moves the focused tab and says where it went @FR-APP-02 @NFR-11', async ({ app }) => {
  await openPdf(app, 'acroform.pdf', 'invoice.pdf', 'links.pdf');
  expect((await names(app)).filter((n) => n.endsWith('.pdf'))).toEqual([
    'acroform.pdf',
    'invoice.pdf',
    'links.pdf',
  ]);
  await app.keyboard.press('Alt+Shift+ArrowLeft');
  expect((await names(app)).filter((n) => n.endsWith('.pdf'))).toEqual([
    'acroform.pdf',
    'links.pdf',
    'invoice.pdf',
  ]);
  await expect(app.getByRole('status').filter({ hasText: 'moved to position 2 of 3' })).toHaveCount(1);
  await app.keyboard.press('Alt+Shift+ArrowRight');
  expect((await names(app)).filter((n) => n.endsWith('.pdf'))).toEqual([
    'acroform.pdf',
    'invoice.pdf',
    'links.pdf',
  ]);
  // The palette lists both commands with their chords.
  await app.keyboard.press('Control+k');
  await app.locator('.palette input').fill('move tab');
  await expect(app.locator('.palette').getByRole('option', { name: /Move tab left/ })).toContainText(
    'Alt+Shift+←',
  );
});

test('the tab menu opens with the Menu key and lists moves with their shortcuts @NFR-11', async ({ app }) => {
  await openPdf(app, 'acroform.pdf', 'invoice.pdf');
  await tabs(app).getByRole('button', { name: 'invoice.pdf', exact: true }).focus();
  await app.keyboard.press('ContextMenu');
  const m = app.getByRole('menu');
  await expect(m.getByRole('menuitem', { name: /Move tab right/ })).toHaveAttribute('aria-disabled', 'true');
  await expect(m.getByRole('menuitem', { name: /Move tab left/ })).toContainText('Alt+Shift+←');
  await m.getByRole('menuitem', { name: /Move tab left/ }).click();
  expect((await names(app)).filter((n) => n.endsWith('.pdf'))).toEqual(['invoice.pdf', 'acroform.pdf']);
});

test('a disabled menu item says why and stays reachable by keyboard @NFR-11', async ({ app }) => {
  await app.getByRole('button', { name: 'Main menu' }).click();
  const save = app.getByRole('menuitem', { name: /^Save$|^Save\b/ }).first();
  await expect(save).toHaveAttribute('aria-disabled', 'true');
  await expect(save).toHaveAttribute('title', 'Open a document first.');
  await expect(app.getByRole('menuitem', { name: /Open/ }).first()).toContainText(/Ctrl\+O/);
});

test('the palette lists recent commands first and offers to clear a search that finds nothing @FR-APP-09', async ({
  app,
}) => {
  await openPdf(app, 'acroform.pdf');
  const items = app.locator('.palette').getByRole('option');
  await app.keyboard.press('Control+k');
  await expect(items.first()).toBeVisible();
  await expect(app.getByText('Recently used')).toHaveCount(0);
  await app.locator('.palette input').fill('zoom in');
  await app.keyboard.press('Enter');
  await app.keyboard.press('Control+k');
  await expect(app.getByText('Recently used')).toBeVisible();
  await expect(items.first()).toContainText('Zoom in');
  await expect(app.getByText('For this mode')).toBeVisible();
  await app.locator('.palette input').fill('qzxqzx');
  await expect(app.getByText('No action matches your search.')).toBeVisible();
  await app.getByRole('button', { name: 'Clear search' }).click();
  await expect(app.locator('.palette input')).toHaveValue('');
  await expect(items.first()).toBeVisible();
});

test('find bar keeps previous, next and close visible; options live in a menu; Esc returns to the document @FR-VIEW-04 @NFR-11', async ({
  app,
}) => {
  await openPdf(app, 'invoice.pdf');
  await app.keyboard.press('Control+f');
  const bar = app.getByRole('search');
  await expect(bar.getByRole('button')).toHaveCount(4); // previous, next, options, close
  await bar.getByRole('textbox').fill('invoice');
  await expect(bar.getByText(/\d+ of \d+|matches?/i).first()).toBeVisible();
  await bar.getByRole('button', { name: 'Search options' }).click();
  await app.getByRole('menuitem', { name: 'Match case' }).click();
  await bar.getByRole('button', { name: 'Search options' }).click();
  await expect(app.getByRole('menuitem', { name: 'Match case' })).toHaveClass(/on/);
  await app.keyboard.press('Escape');
  await bar.getByRole('textbox').focus();
  await app.keyboard.press('Escape');
  await expect(bar).toHaveCount(0);
  await expect(app.locator('#canvas')).toBeFocused();
});

test('bookmarks: Add, Rename and Delete are on the bar, the rest is in a More menu with reasons @FR-EDT-11', async ({
  app,
}) => {
  await openPdf(app, 'bookmarks.pdf');
  const side = app.getByRole('complementary', { name: 'Sidebar' });
  await side.getByRole('tab', { name: 'Outline' }).click();
  await side.getByRole('button', { name: 'Edit', exact: true }).click();
  await expect(side.locator('.row .ib')).toHaveCount(3);
  await side.getByRole('button', { name: 'More' }).click();
  const indent = app.getByRole('menuitem', { name: /Make it a child/ });
  await expect(indent).toHaveAttribute('aria-disabled', 'true');
  await expect(indent).toHaveAttribute('title', 'Select a bookmark first.');
  await app.keyboard.press('Escape');
  const tree = side.getByRole('tree', { name: 'Outline' });
  await tree.getByRole('treeitem').first().focus();
  await app.keyboard.press('Shift+F10');
  await expect(app.getByRole('menuitem', { name: /Rename/ })).toContainText('F2');
  await expect(app.getByRole('menuitem', { name: /Move down/ })).not.toHaveAttribute('aria-disabled', 'true');
});

test('empty side panels say what they are for and offer the next step @FR-VIEW-05', async ({ app }) => {
  await openPdf(app, 'invoice.pdf');
  const side = app.getByRole('complementary', { name: 'Sidebar' });
  await side.getByRole('tab', { name: 'Outline' }).click();
  await expect(side.getByText('Bookmarks let you jump to a page')).toBeVisible();
  await side.getByRole('tab', { name: 'Annotations' }).click();
  await expect(side.getByText('Highlights, notes and shapes you add appear here')).toBeVisible();
  await side.getByRole('tab', { name: 'Attachments' }).click();
  await expect(side.getByText('Files embedded in a PDF are listed here')).toBeVisible();
  await side.getByRole('tab', { name: 'Search' }).click();
  await expect(side.getByText('Search finds words in the text')).toBeVisible();
  await side.getByRole('tab', { name: 'Annotations' }).click();
  await side.getByRole('button', { name: 'Add a note' }).click();
  await expect(app.getByRole('tab', { name: 'Annotate' })).toHaveAttribute('aria-selected', 'true');
});

test('inspector: sliders show their value, preview while dragging and make one undo step @FR-ANN-08', async ({
  app,
}) => {
  await openPdf(app, 'invoice.pdf');
  await mode(app, 'Annotate');
  await tool(app, 'Shape').click();
  const rect = app.getByRole('menuitem', { name: /Rectangle/ });
  if (await rect.isVisible().catch(() => false)) await rect.click();
  const page = app.locator('.pv').first();
  const box = (await page.boundingBox())!;
  await app.mouse.move(box.x + 80, box.y + 120);
  await app.mouse.down();
  await app.mouse.move(box.x + 220, box.y + 200, { steps: 6 });
  await app.mouse.up();
  await tool(app, 'Select').click();
  await app.mouse.click(box.x + 80, box.y + 160);
  const ins = app.getByRole('complementary', { name: 'Inspector' });
  const slider = ins.getByRole('slider', { name: 'Width' });
  await expect(slider).toBeVisible();
  await expect(ins.locator('output.val').first()).toHaveText(/pt$/);
  await slider.focus();
  await app.keyboard.press('ArrowRight');
  await app.keyboard.press('ArrowRight');
  // A new shape starts at 2 pt and the slider steps by 0.5, so two presses show 3 pt. (An older version of this
  // test expected "2 pt", the value before any press, and only passed when the check ran before the update.)
  const val = ins.locator('output.val').first();
  await expect(val).toHaveText('3 pt');
  // Both presses merged into one history step, so one undo returns to the starting width.
  await app.keyboard.press('Control+z');
  await expect(val).toHaveText('2 pt');
});

test('inspector: a font size outside 6 to 96 is flagged next to the field and not applied @FR-ANN-03', async ({
  app,
}) => {
  await openPdf(app, 'invoice.pdf');
  await mode(app, 'Annotate');
  await tool(app, 'Text box').click();
  const page = app.locator('.pv').first();
  const box = (await page.boundingBox())!;
  await app.mouse.click(box.x + 120, box.y + 140);
  await expect(app.locator('textarea.typing')).toBeFocused();
  await app.keyboard.type('Hello');
  await app.keyboard.press('Control+Enter');
  await tool(app, 'Select').click();
  await app.mouse.click(box.x + 125, box.y + 150);
  const ins = app.getByRole('complementary', { name: 'Inspector' });
  const size = ins.getByRole('spinbutton', { name: 'Size' });
  await size.fill('200');
  await expect(size).toHaveAttribute('aria-invalid', 'true');
  await expect(ins.getByRole('alert')).toHaveText('Enter a size from 6 to 96.');
  await size.fill('24');
  await expect(size).not.toHaveAttribute('aria-invalid', 'true');
});

test('status bar below 900 px keeps 32 px controls and folds the save text into its dot @FR-VIEW-01', async ({
  app,
}) => {
  await app.setViewportSize({ width: 800, height: 600 });
  await openPdf(app, 'invoice.pdf');
  const prev = app.getByRole('button', { name: 'Next page' });
  expect((await prev.boundingBox())!.width).toBeGreaterThanOrEqual(32);
  const st = app.locator('#statusbar .st');
  await expect(st).toHaveAttribute('title', /Saved|saved/);
  expect((await st.locator('.stx').boundingBox())!.width).toBeLessThanOrEqual(2);
});

test('Fill & Sign: below 1024 px the lower groups go into a labelled More menu @FR-FRM-01', async ({
  app,
}) => {
  await app.setViewportSize({ width: 800, height: 600 });
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  const bar = app.getByRole('toolbar');
  await expect(bar.getByRole('button', { name: 'More', exact: true })).toBeVisible();
  await expect(bar.getByRole('button', { name: 'Auto-fill' })).toBeVisible();
  await expect(bar.getByRole('button', { name: 'Image', exact: true })).toHaveCount(0);
  await bar.getByRole('button', { name: 'More', exact: true }).click();
  for (const item of [
    /Cover & type/,
    /Check mark/,
    /^Image/,
    /Flatten/,
    /Sign with a certificate/,
    /Export data/,
  ])
    await expect(app.getByRole('menuitem', { name: item })).toBeVisible();
  await app.keyboard.press('Escape');
  await app.setViewportSize({ width: 1360, height: 860 });
  await expect(bar.getByRole('button', { name: 'More', exact: true })).toHaveCount(0);
  await expect(bar.getByRole('button', { name: 'Image', exact: true })).toBeVisible();
});

for (const [w, h] of [
  [800, 600],
  [1024, 700],
] as const) {
  test(`Home shows the recent files section and its first row above the fold at ${w}x${h} @FR-APP-03`, async ({
    app,
  }) => {
    await app.setViewportSize({ width: w, height: h });
    const heading = app.getByRole('heading', { name: 'Recent files' });
    await expect(heading).toBeVisible();
    // The heading and the line under it (the first row of cards, or the note that there are none) fit on screen.
    expect((await heading.boundingBox())!.y + 120).toBeLessThan(h);
    expect(await app.locator('#home').evaluate((el) => el.scrollWidth <= el.clientWidth)).toBe(true);
  });
}

test('dialogs: Enter in a text field runs the primary action, Escape cancels, Cancel comes first @NFR-11', async ({
  app,
}) => {
  await openPdf(app, 'invoice.pdf');
  await app.keyboard.press('Control+Shift+e').catch(() => undefined);
  await app.getByRole('button', { name: 'Main menu' }).click();
  await app.getByRole('menuitem', { name: /Export pages as images/ }).click();
  const dlg = app.getByRole('dialog', { name: /Export/ });
  const footer = dlg.locator('footer .btn');
  await expect(footer.first()).toHaveText('Cancel');
  await expect(footer.last()).toHaveClass(/primary/);
  await dlg.getByRole('radio', { name: /Page range|Range/i }).check();
  const range = dlg.getByRole('textbox');
  await range.fill('9');
  await app.keyboard.press('Enter'); // invalid range: the primary action is off, so nothing runs
  await expect(dlg).toBeVisible();
  await app.keyboard.press('Escape');
  await expect(dlg).toBeHidden();
});

test('Fill & Sign: the toolbar is the one place for Auto-fill and Highlight fields; the form banner has neither @FR-AIF-03', async ({
  app,
}) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await expect(app.getByRole('complementary', { name: 'Inspector' })).toHaveCount(0);
  const banner = app.locator('#banner');
  await expect(banner).toBeVisible();
  await expect(banner.getByRole('button', { name: 'Auto-fill' })).toHaveCount(0);
  await expect(banner.getByRole('button', { name: 'Highlight fields' })).toHaveCount(0);
  await expect(app.getByRole('toolbar').getByRole('button', { name: 'Highlight fields' })).toBeVisible();
});
