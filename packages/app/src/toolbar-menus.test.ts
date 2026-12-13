import { describe, expect, it, vi } from 'vitest';
import {
  dateMenu,
  digitalMenu,
  fillMoreMenu,
  formDataMenu,
  insertMenu,
  layoutMenu,
  saveMenu,
  shapeMenu,
  signMenu,
  stampMenu,
  type FillMoreHost,
  type MenuEntry,
} from './toolbar-menus.ts';

function host(over: Partial<FillMoreHost> = {}): FillMoreHost & { calls: string[] } {
  const calls: string[] = [];
  const h: FillMoreHost = {
    t: (k) => k,
    chord: (s) => (s ? `<${s}>` : undefined),
    view: () => ({ layout: 'continuous', theme: 'normal' }),
    setLayout: (l) => calls.push(`layout:${l}`),
    setTheme: (t) => calls.push(`theme:${t}`),
    pickTool: (id) => calls.push(`tool:${id}`),
    insertBlank: (w) => calls.push(`blank:${w}`),
    openDialog: (id) => calls.push(`dialog:${id}`),
    run: (id) => calls.push(`run:${id}`),
    sign: {
      signatures: () => [{ id: 's1' }],
      initials: () => [],
      builtinStamps: () => [{ id: 'approved' }],
      customStamps: () => [],
      dateChoices: () => [
        { format: 'iso', text: '2026-12-09', isDefault: false },
        { format: 'dmy', text: '09/12/2026', isDefault: true },
      ],
      placeDate: (f) => calls.push(`date:${f}`),
      openCreate: (k) => calls.push(`create:${k}`),
    },
    activeTool: () => 'select',
    canFlatten: () => true,
    addImage: () => calls.push('image'),
    flattenForm: () => calls.push('flatten'),
    hasFields: () => true,
    exportForm: () => calls.push('exportForm'),
    importForm: () => calls.push('importForm'),
    resetForm: () => calls.push('resetForm'),
    ...over,
  };
  return Object.assign(h, { calls });
}
const items = (m: MenuEntry[]) =>
  m.filter((e): e is Extract<MenuEntry, { label: string; run: () => void }> => (e.kind ?? 'item') === 'item');

describe('toolbar menu view-models @NFR-13', () => {
  it('marks the current layout and page theme as checked and applies a pick', () => {
    const h = host({ view: () => ({ layout: 'two-page', theme: 'sepia' }) });
    const m = items(layoutMenu(h));
    expect(m.filter((e) => e.checked).map((e) => e.label)).toEqual(['cmd.layoutTwoPage', 'cmd.pageSepia']);
    m.find((e) => e.label === 'cmd.layoutSingle')!.run();
    m.find((e) => e.label === 'cmd.pageDark')!.run();
    expect(h.calls).toEqual(['layout:single', 'theme:dark']);
  });

  it('lists the shapes with the rectangle shortcut and picks the tool @NFR-11', () => {
    const h = host();
    const m = items(shapeMenu(h));
    expect(m.map((e) => e.label)).toEqual([
      'ui.rectangle',
      'ui.ellipse',
      'ui.line',
      'ui.arrow',
      'ui.polyline',
    ]);
    expect(m[0]!.shortcut).toBe('<Alt+S>');
    m[3]!.run();
    expect(h.calls).toEqual(['tool:arrow']);
  });

  it('inserts blank pages before, after or through the dialog, or from a file', () => {
    const h = host();
    items(insertMenu(h)).forEach((e) => e.run());
    expect(h.calls).toEqual(['blank:before', 'blank:after', 'dialog:insertBlank', 'run:pages.insertFile']);
  });

  it('offers saved signatures, says when there are none, and opens the creation dialog @FR-STM-01', () => {
    const h = host();
    const m = signMenu(h);
    expect(m.filter((e) => e.kind === 'custom')).toEqual([{ kind: 'custom', id: 's1' }]);
    expect(m.some((e) => e.kind === 'head' && e.label === 'sign.savedInitials')).toBe(false);
    items(m)
      .find((e) => e.label === 'sign.createInitials')!
      .run();
    expect(h.calls).toEqual(['create:initials', 'dialog:signature']);

    const empty = host({ sign: { ...host().sign, signatures: () => [] } });
    const none = items(signMenu(empty)).find((e) => e.label === 'sign.none')!;
    expect(none.disabled).toBe(true);
  });

  it('lists date formats with today written in each and the default checked @FR-STM-05', () => {
    const h = host();
    const m = items(dateMenu(h));
    expect(m.map((e) => [e.label, !!e.checked])).toEqual([
      ['2026-12-09', false],
      ['09/12/2026', true],
    ]);
    m[0]!.run();
    expect(h.calls).toEqual(['date:iso']);
  });

  it('lists built-in stamps, custom ones only when there are some, and the manager', () => {
    const plain = stampMenu(host());
    expect(plain.some((e) => e.kind === 'head' && e.label === 'stamp.custom')).toBe(false);
    const withCustom = stampMenu(host({ sign: { ...host().sign, customStamps: () => [{ id: 'c1' }] } }));
    expect(withCustom.filter((e) => e.kind === 'custom').map((e) => (e as { id: string }).id)).toEqual([
      'approved',
      'c1',
    ]);
    const h = host();
    items(stampMenu(h)).at(-1)!.run();
    expect(h.calls).toEqual(['dialog:stampEditor']);
  });

  it('keeps certificate signing apart from placing a signature image', () => {
    const h = host();
    items(digitalMenu(h)).forEach((e) => e.run());
    expect(h.calls).toEqual(['run:sign.digital', 'run:sign.verify']);
  });

  it('puts Save first with its shortcut, then Save As and the exports', () => {
    const h = host();
    const m = items(saveMenu(h));
    expect(m[0]).toMatchObject({ label: 'cmd.save', shortcut: '<Mod+S>' });
    expect(m[1]).toMatchObject({ label: 'cmd.saveAs', shortcut: '<Mod+Shift+S>' });
    m.find((e) => e.label === 'cmd.compress')!.run();
    expect(h.calls).toEqual(['run:export.compress']);
  });

  it('collects the lower-priority Fill & Sign groups in the More menu, with the active mark checked and flatten off without fields @NFR-11', () => {
    const h = host({ activeTool: () => 'check', canFlatten: () => false });
    const m = items(fillMoreMenu(h));
    expect(m.find((e) => e.label === 'tool.check')!.checked).toBe(true);
    expect(m.find((e) => e.label === 'tool.flattenForm')!.disabled).toBe(true);
    const spy = vi.fn();
    h.addImage = spy;
    m.find((e) => e.label === 'tool.image')!.run();
    expect(spy).toHaveBeenCalledOnce();
    expect(m.some((e) => e.label === 'author.editForm')).toBe(false);
  });

  it('lists export, import and reset of the form data, off when there are no fields @FR-FRM-10', () => {
    const h = host();
    const m = items(formDataMenu(h));
    m.forEach((e) => e.run());
    expect(h.calls).toEqual(['exportForm', 'importForm', 'resetForm']);
    const none = items(formDataMenu(host({ hasFields: () => false })));
    expect(none.every((e) => e.disabled)).toBe(true);
  });
});

describe('menu shortcut hints @NFR-11', () => {
  it('shows the registry shortcut of a command whenever the menu entry does not state one', () => {
    const h = host({ commandChord: (id) => (id === 'export.images' ? '<Alt+I>' : undefined) });
    const m = items(saveMenu(h));
    expect(m.find((e) => e.label === 'cmd.exportImages')!.shortcut).toBe('<Alt+I>');
    expect(m.find((e) => e.label === 'cmd.compress')!.shortcut).toBeUndefined();
    expect(m[0]!.shortcut).toBe('<Mod+S>'); // an explicit chord wins
  });
});
