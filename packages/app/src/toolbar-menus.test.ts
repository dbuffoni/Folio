import { describe, expect, it, vi } from 'vitest';
import {
  dateMenu,
  fillStampMenu,
  formDataMenu,
  FILL_BAR_TOOLS,
  extractMenu,
  finishMenu,
  imageMenu,
  insertMenu,
  markupMenu,
  layoutMenu,
  saveMenu,
  shapeMenu,
  signMenu,
  stampMenu,
  type FillMenuHost,
  type MenuEntry,
} from './toolbar-menus.ts';

function host(over: Partial<FillMenuHost> = {}): FillMenuHost & { calls: string[] } {
  const calls: string[] = [];
  const h: FillMenuHost = {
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
    expect(h.calls).toEqual([
      'blank:before',
      'blank:after',
      'dialog:insertBlank',
      'run:pages.insertFile',
      'run:pages.replace',
    ]);
  });

  it('extracts pages to a new file or splits the document from one menu', () => {
    const h = host();
    items(extractMenu(h)).forEach((e) => e.run());
    expect(h.calls).toEqual(['run:pages.extract', 'run:task.split']);
  });

  it('puts the four text markers behind one menu and checks the active one', () => {
    const h = { ...host(), activeTool: () => 'underline' as const };
    const m = items(markupMenu(h));
    expect(m.map((e) => e.label)).toEqual(['tool.highlight', 'tool.underline', 'tool.strikeout', 'tool.squiggly']);
    expect(m.filter((e) => e.checked).map((e) => e.label)).toEqual(['tool.underline']);
    expect(m[0]!.shortcut).toBe('<Alt+H>');
    m[2]!.run();
    expect(h.calls).toEqual(['tool:strikeout']);
  });

  it('adds an image or replaces the selected one from the Edit image menu', () => {
    const add = vi.fn();
    const rep = vi.fn();
    const none = items(imageMenu({ ...host(), addImage: add, replaceImage: rep, imageSelected: () => false }));
    expect(none[1]!.disabled).toBe(true);
    const sel = items(imageMenu({ ...host(), addImage: add, replaceImage: rep, imageSelected: () => true }));
    sel.forEach((e) => e.run());
    expect(add).toHaveBeenCalledOnce();
    expect(rep).toHaveBeenCalledOnce();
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


  it('keeps Save to the save family and printing; tasks live in the main menu @NFR-11', () => {
    const h = host();
    const m = items(saveMenu(h));
    expect(m[0]).toMatchObject({ label: 'cmd.save', shortcut: '<Mod+S>' });
    expect(m[1]).toMatchObject({ label: 'cmd.saveAs', shortcut: '<Mod+Shift+S>' });
    expect(m.map((e) => e.label)).toEqual([
      'cmd.save',
      'cmd.saveAs',
      'cmd.exportCopy',
      'cmd.flattenedCopy',
      'cmd.print',
    ]);
    m.at(-1)!.run();
    expect(h.calls).toEqual(['run:file.print']);
  });

  it('the bar has Cover & type, the two marks and Image as buttons; the Stamp menu keeps every stamp and Manage stamps @NFR-11', () => {
    expect(FILL_BAR_TOOLS).toEqual(['cover-type', 'check', 'cross']);
    const h = host();
    const m = fillStampMenu(h);
    // The check and cross stamps are the marks of the bar, not offered twice.
    expect(m.some((e) => e.kind === 'custom' && (e.id === 'builtin:check' || e.id === 'builtin:cross'))).toBe(false);
    expect(m.some((e) => e.kind === 'custom' && e.id === 'approved')).toBe(true);
    expect(items(m).at(-1)!.label).toBe('stamp.manage');
  });

  it('Form data lists export, import and reset (reset marked as dangerous); all are off without fields @FR-FRM-03', () => {
    const calls: string[] = [];
    const formData = { hasFields: () => true, export: () => calls.push('export'), import: () => calls.push('import'), reset: () => calls.push('reset') };
    const m = items(formDataMenu(host({ formData })));
    expect(m.map((e) => e.label)).toEqual(['form.export', 'form.import', 'form.reset']);
    expect(m.map((e) => !!e.danger)).toEqual([false, false, true]);
    m.forEach((e) => e.run());
    expect(calls).toEqual(['export', 'import', 'reset']);
    const none = items(formDataMenu(host({ formData: { ...formData, hasFields: () => false } })));
    expect(none.every((e) => e.disabled)).toBe(true);
  });

  it('finishes with flatten form (off without fields), flatten annotations, then certificate signing and its check', () => {
    const h = host({ canFlatten: () => false });
    const m = items(finishMenu(h));
    expect(m.map((e) => e.label)).toEqual([
      'tool.flattenForm',
      'cmd.flattenAnnotations',
      'cmd.digitalSign',
      'cmd.verifySignatures',
    ]);
    expect(m[0]!.disabled).toBe(true);
    expect(m[1]!.disabled).toBeFalsy();
    m.slice(1).forEach((e) => e.run());
    expect(h.calls).toEqual(['run:export.flattenAnnotations', 'run:sign.digital', 'run:sign.verify']);
  });
});
