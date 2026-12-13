import type { DateFormat } from '@folio/core';
import type { DialogId } from './ui.ts';
import type { Layout, PageTheme } from './viewer.ts';
import type { ToolId } from './tools-types.ts';

/** One entry of a toolbar menu. The web `Menu` component renders exactly this shape. */
export type MenuEntry =
  | {
      kind?: 'item';
      icon?: string;
      label: string;
      shortcut?: string;
      checked?: boolean;
      disabled?: boolean;
      danger?: boolean;
      run: () => void;
    }
  | { kind: 'sep' }
  | { kind: 'head'; label: string }
  | { kind: 'custom'; id: string };

interface Identified {
  id: string;
}

/**
 * Everything the toolbar menus read or do, as plain functions. The Svelte component supplies the real
 * session, tools and sign model; unit tests supply fakes, so menu content is tested without a browser (card 183).
 */
export interface ToolbarMenuHost {
  t(key: string): string;
  /** Formats a chord for display on this platform, or returns `undefined` for no chord. */
  chord(shortcut?: string): string | undefined;
  /** Shortcut of a registry command, formatted; menu items show it whenever the command has one. */
  commandChord?(id: string): string | undefined;
  view(): { layout: Layout; theme: PageTheme };
  setLayout(layout: Layout): void;
  setTheme(theme: PageTheme): void;
  pickTool(id: ToolId): void;
  insertBlank(where: 'before' | 'after'): void;
  openDialog(id: DialogId): void;
  /** Runs a registry command by id. */
  run(id: string): void;
  sign: {
    signatures(): Identified[];
    initials(): Identified[];
    builtinStamps(): Identified[];
    customStamps(): Identified[];
    dateChoices(): Array<{ format: DateFormat; text: string; isDefault: boolean }>;
    placeDate(format: DateFormat): void;
    openCreate(kind: 'signature' | 'initials'): void;
  };
}

export function layoutMenu(h: ToolbarMenuHost): MenuEntry[] {
  const { layout, theme } = h.view();
  const l = (id: Layout, icon: string, key: string): MenuEntry => ({
    icon,
    label: h.t(key),
    checked: layout === id,
    run: () => h.setLayout(id),
  });
  const p = (id: PageTheme, icon: string, key: string): MenuEntry => ({
    icon,
    label: h.t(key),
    checked: theme === id,
    run: () => h.setTheme(id),
  });
  return [
    l('continuous', 'rows-3', 'cmd.layoutContinuous'),
    l('single', 'file', 'cmd.layoutSingle'),
    l('two-page', 'columns-2', 'cmd.layoutTwoPage'),
    { kind: 'sep' },
    p('normal', 'sun', 'cmd.pageNormal'),
    p('dark', 'moon', 'cmd.pageDark'),
    p('sepia', 'coffee', 'cmd.pageSepia'),
    p('high-contrast', 'contrast', 'cmd.pageContrast'),
  ];
}

export const SHAPE_TOOLS: ToolId[] = ['rect', 'ellipse', 'line', 'arrow', 'polyline'];

export function shapeMenu(h: ToolbarMenuHost): MenuEntry[] {
  const s = (id: ToolId, icon: string, key: string, shortcut?: string): MenuEntry => ({
    icon,
    label: h.t(key),
    shortcut: h.chord(shortcut),
    run: () => h.pickTool(id),
  });
  return [
    s('rect', 'square', 'ui.rectangle', 'Alt+S'),
    s('ellipse', 'circle', 'ui.ellipse'),
    s('line', 'minus', 'ui.line'),
    s('arrow', 'move-up-right', 'ui.arrow'),
    s('polyline', 'waypoints', 'ui.polyline'),
  ];
}

export function insertMenu(h: ToolbarMenuHost): MenuEntry[] {
  return [
    { icon: 'file-plus', label: h.t('ui.blankBefore'), run: () => h.insertBlank('before') },
    { icon: 'file-plus', label: h.t('ui.blankAfter'), run: () => h.insertBlank('after') },
    { icon: 'file-plus', label: h.t('cmd.insertBlank'), run: () => h.openDialog('insertBlank') },
    { icon: 'file-input', label: h.t('ui.fromFile'), run: () => h.run('pages.insertFile') },
  ];
}

export function signMenu(h: ToolbarMenuHost): MenuEntry[] {
  const sigs = h.sign.signatures();
  const inits = h.sign.initials();
  const custom = (list: Identified[]): MenuEntry[] => list.map((s) => ({ kind: 'custom', id: s.id }));
  return [
    { kind: 'head', label: h.t('sign.saved') },
    ...(sigs.length
      ? custom(sigs)
      : [{ label: h.t('sign.none'), disabled: true, run: () => undefined } as MenuEntry]),
    ...(inits.length
      ? [{ kind: 'head', label: h.t('sign.savedInitials') } as MenuEntry, ...custom(inits)]
      : []),
    { kind: 'sep' },
    {
      icon: 'plus',
      label: h.t('sign.createNew'),
      run: () => (h.sign.openCreate('signature'), h.openDialog('signature')),
    },
    {
      icon: 'pen-line',
      label: h.t('sign.createInitials'),
      run: () => (h.sign.openCreate('initials'), h.openDialog('signature')),
    },
  ];
}

/** Certificate signing and its check, kept apart from placing a signature image (they are a different task). */
export function digitalMenu(h: ToolbarMenuHost): MenuEntry[] {
  return [
    { kind: 'head', label: h.t('sign.digitalHint') },
    { icon: 'badge-check', label: h.t('cmd.digitalSign'), run: () => h.run('sign.digital') },
    { icon: 'shield-check', label: h.t('cmd.verifySignatures'), run: () => h.run('sign.verify') },
  ];
}

/** The one place for the date: the button inserts today's date in the default format, this lists the formats. */
export function dateMenu(h: ToolbarMenuHost): MenuEntry[] {
  return [
    { kind: 'head', label: h.t('stamp.dateHead') },
    ...h.sign.dateChoices().map((d): MenuEntry => ({
      icon: 'calendar',
      label: d.text,
      checked: d.isDefault,
      run: () => h.sign.placeDate(d.format),
    })),
  ];
}

export function stampMenu(h: ToolbarMenuHost): MenuEntry[] {
  const custom = h.sign.customStamps();
  return [
    { kind: 'head', label: h.t('stamp.builtin') },
    ...h.sign.builtinStamps().map((s): MenuEntry => ({ kind: 'custom', id: s.id })),
    ...(custom.length
      ? [
          { kind: 'head', label: h.t('stamp.custom') } as MenuEntry,
          ...custom.map((s): MenuEntry => ({ kind: 'custom', id: s.id })),
        ]
      : []),
    { kind: 'sep' },
    { icon: 'settings-2', label: h.t('stamp.manage'), run: () => h.openDialog('stampEditor') },
  ];
}

/** The ▾ next to Save: the save family and the one-off exports and tasks. */
export function saveMenu(h: ToolbarMenuHost): MenuEntry[] {
  const c = (icon: string, key: string, id: string, shortcut?: string): MenuEntry => ({
    icon,
    label: h.t(key),
    shortcut: h.chord(shortcut) ?? h.commandChord?.(id),
    run: () => h.run(id),
  });
  return [
    c('save', 'cmd.save', 'file.save', 'Mod+S'),
    c('save-all', 'cmd.saveAs', 'file.saveAs', 'Mod+Shift+S'),
    c('copy', 'cmd.exportCopy', 'file.exportCopy'),
    c('file-output', 'cmd.flattenedCopy', 'export.flattenedCopy'),
    { kind: 'sep' },
    c('file-image', 'cmd.exportImages', 'export.images'),
    c('scan-text', 'cmd.ocr.open', 'task.ocr'),
    c('table', 'cmd.tableWholePage', 'task.tableWhole'),
    c('file-down', 'cmd.compress', 'export.compress'),
    c('badge-check', 'cmd.digitalSign', 'sign.digital'),
    c('shield-check', 'cmd.verifySignatures', 'sign.verify'),
    c('info', 'cmd.properties', 'file.properties'),
  ];
}

/** What the Fill & Sign "Form data" and "More" menus need beyond the shared host (state the groups depend on). */
export interface FillMoreHost extends ToolbarMenuHost {
  activeTool(): ToolId;
  canFlatten(): boolean;
  addImage(): void;
  flattenForm(): void;
  /** Whether the document has fillable fields (export, import and reset need them). */
  hasFields(): boolean;
  exportForm(): void;
  importForm(): void;
  resetForm(): void;
}

/** Export, import and reset the values of the form (card 206: moved out of the side panel). */
export function formDataMenu(h: FillMoreHost): MenuEntry[] {
  const off = !h.hasFields();
  return [
    { icon: 'file-down', label: h.t('form.export'), disabled: off, run: () => h.exportForm() },
    { icon: 'file-up', label: h.t('form.import'), disabled: off, run: () => h.importForm() },
    { kind: 'sep' },
    { icon: 'rotate-ccw', label: h.t('form.reset'), disabled: off, run: () => h.resetForm() },
  ];
}

/**
 * Fill & Sign groups that give way to a "More" menu when the window is narrow (card 185): the flat-PDF marks,
 * the image, finishing and the form data. Fill and Sign, the two things people come for, stay on the bar.
 */
export function fillMoreMenu(h: FillMoreHost): MenuEntry[] {
  const active = h.activeTool();
  const mark = (id: ToolId, icon: string, key: string): MenuEntry => ({
    icon,
    label: h.t(key),
    checked: active === id,
    run: () => h.pickTool(id),
  });
  return [
    mark('cover-type', 'type', 'tool.coverType'),
    mark('check', 'check', 'tool.check'),
    mark('cross', 'x', 'tool.cross'),
    { kind: 'sep' },
    { icon: 'image', label: h.t('tool.image'), run: () => h.addImage() },
    { kind: 'sep' },
    { icon: 'layers', label: h.t('tool.flattenForm'), disabled: !h.canFlatten(), run: () => h.flattenForm() },
    { icon: 'badge-check', label: h.t('cmd.digitalSign'), run: () => h.run('sign.digital') },
    { icon: 'shield-check', label: h.t('cmd.verifySignatures'), run: () => h.run('sign.verify') },
    { kind: 'sep' },
    ...formDataMenu(h),
  ];
}
