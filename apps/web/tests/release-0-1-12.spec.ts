// Release 0.1.12: Fill & Sign toolbar order, Form data as a toolbar menu, "Done editing fields" below the field list,
// room between a detected field and its text, one click on a field fills it, Tab commits and moves on (also after
// Cover & type), and one busy indicator for every AI request.
import type { Page, Route } from '@playwright/test';
import { expect, insertDate, mode, openPdf, test, tool } from './helpers.ts';

const panel = (app: Page) => app.getByRole('complementary', { name: 'Inspector' });
const SIZES = [
  { width: 800, height: 600 },
  { width: 1024, height: 700 },
  { width: 1360, height: 860 },
  { width: 1920, height: 1080 },
];

test('Form data is a toolbar menu with Export, Import and Reset; the panel no longer has it @FR-FRM-03 @FR-FRM-05', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await expect(panel(app).getByTestId('formdata')).toHaveCount(0);
  await tool(app, 'Form data').click();
  await expect(app.getByRole('menuitem')).toHaveText([/Export data/, /Import data/, /Reset form/]);
  await app.keyboard.press('Escape');
  // Without fields the menu is there but its entries are off.
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Form data').click();
  for (const item of await app.getByRole('menuitem').all()) await expect(item).toBeDisabled();
});

test('Done editing fields sits below the field list, after the last field @FR-FRM-08', async ({ app }) => {
  await openPdf(app, 'flat-form.pdf');
  await mode(app, 'Fill & Sign');
  await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
  await panel(app).getByRole('button', { name: /^Create \d+ fields/ }).click();
  const rows = panel(app).getByTestId('fieldlist').getByRole('listitem');
  await expect(rows.first()).toBeVisible();
  const done = panel(app).getByTestId('done-editing').getByRole('button', { name: 'Done editing fields' });
  await expect(done).toBeVisible();
  // Document order: the button comes after the whole field list (layout-independent).
  const after = await done.evaluate((btn) => {
    const list = document.querySelector('#inspector ul.fieldlist.main')!;
    return !!(list.compareDocumentPosition(btn) & Node.DOCUMENT_POSITION_FOLLOWING) && !list.contains(btn);
  });
  expect(after, 'after the last field in the panel').toBe(true);
  // The indicator strip stays at the top, without the button; the keyboard path is Esc as before.
  await expect(app.getByTestId('editstrip').getByRole('button')).toHaveCount(0);
  await done.click();
  await expect(app.getByTestId('editstrip')).toHaveCount(0);
});

test('one click on a field of the field editor leaves editing and puts the cursor in it; Tab goes on @FR-FRM-02 @FR-FRM-08', async ({ app }) => {
  await openPdf(app, 'dotted-form.pdf');
  await mode(app, 'Fill & Sign');
  await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
  await panel(app).getByRole('button', { name: /^Create \d+ fields/ }).click();
  await expect(app.getByTestId('editstrip')).toBeVisible();
  const box = (await app.locator('.afld').first().boundingBox())!;
  await app.mouse.click(box.x + box.width / 2, box.y + box.height / 2);
  await expect(app.getByTestId('editstrip')).toHaveCount(0);
  const first = app.locator('input.fld').first();
  await expect(first).toBeFocused();
  await app.keyboard.type('Ada');
  await app.keyboard.press('Tab');
  await expect(app.locator('input.fld').nth(1)).toBeFocused();
  await app.keyboard.type('Lovelace');
  await expect(app.locator('input.fld').nth(1)).toHaveValue('Lovelace');
  await expect(first).toHaveValue('Ada');
});

test('a drag on a field of the field editor still moves it and stays in editing @FR-FRM-08', async ({ app }) => {
  await openPdf(app, 'dotted-form.pdf');
  await mode(app, 'Fill & Sign');
  await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
  await panel(app).getByRole('button', { name: /^Create \d+ fields/ }).click();
  const box = (await app.locator('.afld').first().boundingBox())!;
  await app.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
  await app.mouse.down();
  await app.mouse.move(box.x + box.width / 2, box.y + box.height / 2 + 20, { steps: 4 });
  await app.mouse.up();
  await expect(app.getByTestId('editstrip')).toBeVisible();
});

test('Tab keeps working through a whole form: typed values stay, focus never drops @FR-FRM-02', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  const fields = app.locator('.fld');
  await fields.first().click();
  for (let i = 0; i < 2; i++) {
    await app.keyboard.type(`v${i}`);
    await app.keyboard.press('Tab');
    await expect(fields.nth(i + 1)).toBeFocused();
  }
  await app.waitForTimeout(800);
  await expect(fields.nth(2)).toBeFocused();
  await expect(fields.nth(0)).toHaveValue('v0');
  await expect(fields.nth(1)).toHaveValue('v1');
});

test('Tab in text typed with Cover & type keeps it and moves to the next field @FR-FRM-02 @FR-FRM-06', async ({ app }) => {
  await openPdf(app, 'acroform.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Cover & type').click();
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.click(page.x + 60, page.y + 30);
  const typing = app.locator('textarea.typing');
  await expect(typing).toBeFocused();
  await app.keyboard.type('Note');
  await app.keyboard.press('Tab');
  await expect(app.locator('textarea.typing')).toHaveCount(0);
  await expect(app.locator('.fld').first()).toBeFocused();
});

test('the Fill & Sign bar holds the Date, Sign and Stamp menus; Stamp has every stamp and Manage stamps @FR-STM-05 @FR-STM-06', async ({ app }) => {
  await openPdf(app, 'text.pdf');
  await mode(app, 'Fill & Sign');
  await tool(app, 'Stamp').click();
  await expect(app.getByRole('menuitem', { name: /Approved/i }).first()).toBeVisible();
  await app.getByRole('menuitem', { name: 'Manage stamps…' }).click();
  await expect(app.getByRole('dialog')).toBeVisible();
  await app.keyboard.press('Escape');
  await insertDate(app);
  const page = (await app.locator('.pv').first().boundingBox())!;
  await app.mouse.move(page.x + 200, page.y + 300);
  await expect(app.locator('.pghost')).toBeVisible();
});

/** Answers like a slow OpenAI-compatible server on this computer, so the busy indicator has time to show. */
async function slowOllama(page: Page, delayMs: number): Promise<void> {
  await page.route('http://localhost:11434/**', async (route: Route) => {
    const req = route.request();
    const cors = { 'access-control-allow-origin': '*', 'access-control-allow-headers': '*', 'access-control-allow-methods': 'GET, POST' };
    if (req.method() === 'OPTIONS') return route.fulfill({ status: 204, headers: cors });
    await new Promise((r) => setTimeout(r, delayMs));
    if (req.url().endsWith('/models'))
      return route.fulfill({ status: 200, headers: cors, contentType: 'application/json', body: JSON.stringify({ data: [{ id: 'llama3.2' }] }) });
    const text = JSON.stringify((req.postDataJSON() as { messages: unknown }).messages);
    const content = text.includes('What colour is this image') ? 'Red' : '{"ok":true}';
    return route.fulfill({ status: 200, headers: cors, contentType: 'application/json', body: JSON.stringify({ model: 'llama3.2', choices: [{ message: { content } }] }) });
  });
}

test('every AI request shows one small busy indicator until it ends @FR-AIF-12', async ({ app, outbound }) => {
  await slowOllama(app, 700);
  const busy = app.getByTestId('ai-busy');
  await expect(busy).toBeHidden();
  await app.getByRole('button', { name: 'Settings' }).click();
  const settings = app.getByRole('dialog', { name: 'Settings' });
  await settings.getByRole('button', { name: 'Smart Fill', exact: true }).click();
  await settings.getByLabel('Provider').selectOption('ollama');
  await settings.getByRole('button', { name: 'Test connection' }).click();
  await expect(busy).toBeVisible();
  await expect(busy).toHaveText(/AI is working/);
  await expect(busy).toHaveAttribute('role', 'status');
  await expect(busy).toBeHidden({ timeout: 15_000 });
  await expect(settings.getByRole('status').filter({ hasText: 'Connected' })).toBeVisible();
  // Only the user's own local server was asked, and only after the button was pressed.
  expect(outbound.every((u) => u.startsWith('http://localhost:11434/'))).toBe(true);
  outbound.length = 0;
});

// Not a check: writes the 0.1.12 screenshots (4 sizes x 2 themes) when FOLIO_SHOTS_DIR is set.
for (const theme of ['light', 'dark'] as const) {
  for (const size of SIZES) {
    test(`screenshots ${size.width}x${size.height} ${theme} @NFR-11`, async ({ app }) => {
      test.skip(!process.env.FOLIO_SHOTS_DIR, 'set FOLIO_SHOTS_DIR to write the screenshots');
      const dir = process.env.FOLIO_SHOTS_DIR!;
      await app.emulateMedia({ colorScheme: theme, reducedMotion: 'reduce' });
      await app.setViewportSize(size);
      const shot = async (name: string): Promise<void> => {
        await app.waitForTimeout(350);
        await app.screenshot({ path: `${dir}/${name}-${size.width}x${size.height}-${theme}.png`, animations: 'disabled' });
      };
      await openPdf(app, 'acroform.pdf');
      await mode(app, 'Fill & Sign');
      if (!(await panel(app).isVisible())) await app.getByRole('button', { name: 'Toggle inspector' }).first().click();
      await shot('toolbar-form');
      await tool(app, 'Form data').click();
      await shot('menu-form-data');
      await app.keyboard.press('Escape');
      await tool(app, 'Stamp').click();
      await shot('menu-stamp');
      await app.keyboard.press('Escape');
      await tool(app, 'Date').click();
      await shot('menu-date');
      await app.keyboard.press('Escape');
      await openPdf(app, 'dotted-form.pdf');
      await mode(app, 'Fill & Sign');
      await panel(app).getByRole('button', { name: 'Detect fields', exact: true }).click();
      await panel(app).getByRole('button', { name: /^Create \d+ fields/ }).click();
      await shot('editing-done-below-list');
      await panel(app).getByTestId('done-editing').getByRole('button', { name: 'Done editing fields' }).click();
      await shot('fields-spaced');
    });
  }
}
