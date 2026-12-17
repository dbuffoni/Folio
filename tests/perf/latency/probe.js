/* eslint-disable no-undef -- runs inside the page, where the browser globals exist */
// Interaction-latency probe, plain JS evaluated inside the page (Chromium via Playwright, WebKitGTK via the GTK
// runner). Each step drives the real DOM with synthetic events and reports how long until the browser has painted
// the reaction: handler time plus the wait for two animation frames, so it is what the user sees, not the model.
(() => {
  const frame = () => new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(r, 0))));
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const q = (s) => document.querySelector(s);
  const byName = (root, role, name) => [...root.querySelectorAll(role)].find((n) => (n.getAttribute('aria-label') || n.textContent || '').trim().startsWith(name));
  const click = (el) => {
    const r = el.getBoundingClientRect();
    const o = { bubbles: true, cancelable: true, clientX: r.left + r.width / 2, clientY: r.top + r.height / 2, button: 0, pointerId: 1, pointerType: 'mouse', isPrimary: true };
    el.dispatchEvent(new PointerEvent('pointerdown', o));
    el.dispatchEvent(new MouseEvent('mousedown', o));
    el.dispatchEvent(new PointerEvent('pointerup', o));
    el.dispatchEvent(new MouseEvent('mouseup', o));
    el.dispatchEvent(new MouseEvent('click', o));
  };
  const key = (el, k, extra = {}) => {
    el.dispatchEvent(new KeyboardEvent('keydown', { key: k, bubbles: true, cancelable: true, ...extra }));
    el.dispatchEvent(new KeyboardEvent('keyup', { key: k, bubbles: true, cancelable: true, ...extra }));
  };
  const type = (el, ch) => {
    key(el, ch);
    el.value += ch;
    el.dispatchEvent(new InputEvent('input', { bubbles: true, data: ch, inputType: 'insertText' }));
  };
  async function measure(name, act) {
    await frame();
    const t0 = performance.now();
    await act();
    const handler = performance.now() - t0;
    await frame();
    return { name, ms: Math.round(performance.now() - t0), handler: Math.round(handler) };
  }
  const tab = (name) => byName(q('#modes'), 'button', name);
  async function run() {
    const out = [];
    const step = async (name, act) => out.push(await measure(name, act));
    for (const m of ['Annotate', 'Edit', 'Organise', 'Fill & Sign', 'View']) await step('mode ' + m, async () => click(tab(m)));
    await step('mode Fill & Sign', async () => click(tab('Fill & Sign')));
    await sleep(300);
    const tb = q('#toolbar');
    for (const label of ['Sign', 'Date', 'Stamp', 'Form data']) {
      const b = byName(tb, 'button', label);
      if (!b) continue;
      await step('menu ' + label, async () => click(b));
      await sleep(100);
      await step('menu ' + label + ' close', async () => key(document.activeElement || document.body, 'Escape'));
      await sleep(100);
    }
    const fld = q('input.fld[type=text]');
    if (fld) {
      await step('click field', async () => (click(fld), fld.focus()));
      for (let i = 0; i < 6; i++) await step('type char', async () => type(fld, 'abcdef'[i]));
      await step('tab to next', async () => key(fld, 'Tab'));
    }
    await step('mode View', async () => click(tab('View')));
    await sleep(200);
    const pv = q('.pv');
    if (pv) await step('click page', async () => click(pv));
    const insp = byName(document, 'button', 'Toggle inspector') || q('[aria-label*="nspector"]');
    if (insp) {
      await step('toggle panel', async () => click(insp));
      await step('toggle panel back', async () => click(insp));
    }
    return out;
  }
  window.__lat = { run, frame };
})();
