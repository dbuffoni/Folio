import { msg, splitExt } from '@folio/core';
import type { FieldValue, FormField } from '@folio/ports';
import { currentValue, formatFieldValue, isFillable, nextStop, stopIndex, tabOrder } from '@folio/services';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Forms (FR-FRM-01…03, 05, 09; epic E4) -----------------------------------------------------

export class FormModel extends ViewModel {
  fields: FormField[] = [];
  /** Index into `stops` of the focused widget, -1 when none. */
  focus = -1;
  constructor(
    private readonly app: AppModel,
    private readonly session: DocumentSession,
  ) {
    super();
    session.invalidated.on((inv) => {
      if (inv.kind === 'form' || inv.kind === 'all' || inv.kind === 'structure') void this.load();
    });
  }
  async load(): Promise<void> {
    this.fields = await this.session.fields();
    this.emit();
  }
  private stopsFor: FormField[] | null = null;
  private stopsCache: ReturnType<typeof tabOrder> = [];
  /** Tab order, recomputed only when the field list is replaced (every page reads it on each refresh). */
  get stops(): ReturnType<typeof tabOrder> {
    if (this.stopsFor !== this.fields) {
      this.stopsCache = tabOrder(this.fields);
      this.stopsFor = this.fields;
    }
    return this.stopsCache;
  }
  get fillableCount(): number {
    return this.fields.filter(isFillable).length;
  }
  /** Banner text parts: "This form has 14 fields" or the XFA notice (FR-FRM-09). */
  get banner(): { kind: 'form' | 'xfa' | 'none'; count: number } {
    if (this.session.meta.hasXfa && this.fillableCount === 0) return { kind: 'xfa', count: 0 };
    if (this.fillableCount > 0)
      return { kind: this.session.meta.hasXfa ? 'xfa' : 'form', count: this.fillableCount };
    return { kind: 'none', count: 0 };
  }
  get highlight(): boolean {
    return this.app.settings.highlightFields;
  }
  toggleHighlight(): Promise<void> {
    return this.app.setSetting('highlightFields', !this.highlight);
  }
  /** Tab / Shift+Tab: the next widget in reading order; the first Tab focuses the first field. */
  tab(direction: 1 | -1): { field: FormField; widget: number } | null {
    this.focus = nextStop(this.stops.length, this.focus, direction);
    this.emit();
    const stop = this.stops[this.focus];
    if (stop) this.session.goToPage(stop.field.widgets[stop.widget]!.page);
    return stop ?? null;
  }
  /**
   * Tab / Shift+Tab from the field that has focus: the next stop in reading order, across pages. Null at the
   * last (first) stop, so Tab leaves the form for the next control of the app instead of looping (FR-FRM-02).
   */
  advance(id: string, widget: number, direction: 1 | -1): { field: FormField; widget: number } | null {
    const at = stopIndex(this.stops, id, widget);
    const stop = at < 0 ? undefined : this.stops[at + direction];
    this.focus = stop ? at + direction : -1;
    this.emit();
    if (stop) this.session.goToPage(stop.field.widgets[stop.widget]!.page);
    return stop ?? null;
  }
  focusField(id: string, widget = 0): void {
    this.focus = this.stops.findIndex((s) => s.field.id === id && s.widget === widget);
    this.emit();
  }
  display(field: FormField): string {
    return formatFieldValue(field, this.app.services.platform.app.locale);
  }
  value(field: FormField): FieldValue {
    return currentValue(field);
  }
  /** Commit a value typed into the overlaid input (Enter, blur, or click on a choice). */
  async set(field: FormField, value: FieldValue): Promise<void> {
    await this.app.guard(() => this.session.run(this.app.services.forms.fill(field, value)));
  }
  async clear(field: FormField): Promise<void> {
    await this.app.guard(() => this.session.run(this.app.services.forms.clear(field)));
  }
  async reset(): Promise<void> {
    const cmd = this.app.services.forms.reset(this.fields);
    if (
      cmd &&
      (await this.app.prompts.confirm(msg('form.confirmReset'), {
        danger: true,
        confirmLabel: msg('form.reset'),
      }))
    )
      await this.app.guard(() => this.session.run(cmd));
  }
  async flatten(): Promise<void> {
    if (
      await this.app.prompts.confirm(msg('form.confirmFlatten'), {
        danger: true,
        confirmLabel: msg('cmd.flatten.form'),
      })
    )
      await this.app.guard(() => this.session.run(this.app.services.forms.flatten()));
  }
  async exportJson(): Promise<boolean> {
    const files = this.app.services.platform.files;
    const ref = await files.pickSave({
      suggestedName: `${splitExt(this.session.name)[0]}.form.json`,
      kind: 'json',
    });
    if (!ref) return false;
    await files.write(
      ref,
      new TextEncoder().encode(JSON.stringify(this.app.services.forms.exportData(this.fields), null, 2)),
      { atomic: true },
    );
    return true;
  }
  async importJson(): Promise<string[] | null> {
    const files = this.app.services.platform.files;
    const [ref] = await files.pickOpen({ accept: ['json'] });
    if (!ref) return null;
    const res = await this.app.guard(async () => {
      const data: unknown = JSON.parse(new TextDecoder().decode(await files.read(ref)));
      const { command, skipped } = this.app.services.forms.importData(this.fields, data);
      if (command) await this.session.run(command);
      return skipped;
    });
    if (res?.length) this.app.toast('warning', msg('form.importSkipped', { count: res.length }));
    return res ?? null;
  }
  /** Autocomplete suggestions from the active profile for a text field being typed in. */
  async suggestions(field: FormField, typed: string): Promise<string[]> {
    if (field.type !== 'text') return [];
    const profile = await this.app.services.profiles.getDefault();
    if (!profile) return [];
    const needle = typed.trim().toLowerCase();
    const mapped = this.app.services.smartFill.heuristic(
      [
        {
          ref: field.id,
          page: 0,
          rect: field.widgets[0]!.rect,
          kind: 'acroform',
          fieldType: 'text',
          name: field.name,
          label: field.label,
        },
      ],
      profile,
    )[0];
    const values = profile.fields
      .filter((f) => f.value && !f.sensitive)
      .map((f) => ({ key: f.key, value: f.value }));
    const ranked = values
      .filter((v) => needle === '' || v.value.toLowerCase().startsWith(needle))
      .sort((a, b) => Number(b.key === mapped?.profileKey) - Number(a.key === mapped?.profileKey));
    return [...new Set(ranked.map((v) => v.value))].slice(0, 5);
  }
}
