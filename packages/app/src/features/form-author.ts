import { anchoredRect, detectedFontSize, msg } from '@folio/core';
import type { FieldPatch, FormField, PageIndex, Point, Rect } from '@folio/ports';
import {
  type FieldProposal,
  type FieldTool,
  FIELD_TOOLS,
  labelNear,
  type DetectionNotice,
} from '@folio/services';
import { aiGates } from '../ai-settings.ts';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Form authoring: Edit form mode (FR-FRM-08, FR-FRM-11, FR-FRM-16, FR-FRM-17) -----------------

export class FormAuthoringModel extends ViewModel {
  /** "Edit form" is on: highlights always shown, inputs not interactive, drawing and selection enabled. */
  active = false;
  tool: FieldTool | 'select' = 'select';
  selected: { id: string; widget: number } | null = null;
  proposals: FieldProposal[] = [];
  /** The candidate picked in the list (or on the page): drawn in its own colour, with a thicker outline. */
  selectedProposal: string | null = null;
  /** A field just drawn: its name is ready to type in the panel. */
  fresh: string | null = null;
  notice: DetectionNotice | null = null;
  detecting = false;

  constructor(
    private readonly app: AppModel,
    private readonly session: DocumentSession,
  ) {
    super();
    // Field editing belongs to Fill & Sign: leaving that mode ends it, so the overlay never stays on unseen.
    let mode = session.mode;
    session.changed.on(() => {
      const left = mode === 'fill' && session.mode !== 'fill';
      mode = session.mode;
      if (left && this.active) void this.toggle();
    });
    session.invalidated.on((inv) => {
      if (inv.kind === 'form' || inv.kind === 'all' || inv.kind === 'structure') {
        for (const id of [...this.pending.keys()]) if (this.cached.some((f) => f.id === id)) this.pending.delete(id);
        if (this.selected && !this.fields.some((f) => f.id === this.selected!.id)) this.selected = null;
        this.emit();
      }
    });
  }
  private get service() {
    return this.app.services.authoring;
  }
  /** Last list of fields; kept here so the model has no await in getters. */
  cached: FormField[] = [];
  /** Fields drawn but not yet written to the document (they appear at once, the command runs behind them). */
  private pending = new Map<string, FormField>();
  get fields(): FormField[] {
    if (this.pending.size === 0) return this.cached;
    const known = new Set(this.cached.map((f) => f.id));
    return [...this.cached, ...[...this.pending.values()].filter((f) => !known.has(f.id))];
  }
  async refresh(): Promise<void> {
    this.cached = await this.session.fields();
    this.emit();
  }
  get field(): FormField | null {
    return this.selected ? (this.fields.find((f) => f.id === this.selected!.id) ?? null) : null;
  }
  get blocked(): 'xfa' | 'encrypted' | null {
    return this.service.blocked(this.session.meta);
  }
  get compatible() {
    return this.field ? this.service.compatible(this.field) : [];
  }

  /** Edit form / Fill form. XFA and encrypted documents are not authored (FR-FRM-09). */
  async toggle(): Promise<boolean> {
    if (this.active) {
      this.active = false;
      this.tool = 'select';
      this.selected = null;
      this.proposals = [];
      this.selectedProposal = null;
      this.fresh = null;
      this.emit();
      return true;
    }
    const block = this.blocked;
    if (block) {
      this.app.toast('warning', msg(`form.author.blocked.${block}`));
      return false;
    }
    this.active = true;
    await this.refresh();
    return true;
  }
  /** Escape: lets go of an armed tool first, then leaves field editing. */
  async escape(): Promise<void> {
    if (this.tool !== 'select') return this.setTool('select');
    if (this.proposals.length > 0 && !this.selected) return this.cancelProposals();
    if (this.active) await this.toggle();
  }
  setTool(tool: FieldTool | 'select'): void {
    this.tool = FIELD_TOOLS.includes(tool as FieldTool) || tool === 'select' ? tool : 'select';
    this.emit();
  }
  select(sel: { id: string; widget: number } | null): void {
    this.selected = sel;
    if (sel) this.selectedProposal = null;
    if (this.fresh && this.fresh !== sel?.id) this.fresh = null;
    this.emit();
  }
  /** Picks a candidate (list row or click on the page); a picked field is let go. */
  selectProposal(id: string | null): void {
    this.selectedProposal = id;
    if (id) this.selected = null;
    this.emit();
  }
  /** Picks a field by its name, to edit or delete it from the panel list. */
  selectField(id: string): void {
    this.select({ id, widget: 0 });
  }
  /** Arms a field type from the panel: the page then takes a click or a drag (FR-FRM-08). Turns editing on. */
  async armType(tool: FieldTool): Promise<boolean> {
    if (!this.active && !(await this.toggle())) return false;
    this.setTool(tool);
    return true;
  }
  /** Leaves the properties of a field; editing ends by itself when nothing is armed or proposed. */
  async closeDetails(): Promise<void> {
    this.select(null);
    if (this.active && this.tool === 'select' && this.proposals.length === 0) await this.toggle();
  }
  private async run(cmd: ReturnType<typeof this.service.create>): Promise<boolean> {
    const ok = await this.app.guard(async () => {
      await this.session.run(cmd);
      await this.refresh();
      return true;
    });
    return !!ok;
  }
  private taken(): Set<string> {
    return new Set(this.fields.map((f) => f.name));
  }

  /** A click or drag on a page with a tool: creates the field with an automatic name (FR-FRM-08). */
  async createAt(page: PageIndex, a: Point, b: Point | null): Promise<boolean> {
    if (this.tool === 'select') return false;
    const info = this.session.pageInfos[page];
    if (!info) return false;
    const rect = this.service.rectFor(this.tool, a, b, info.cropBox);
    const layer = await this.session.text.layer(page);
    const name = this.service.autoName(this.tool, labelNear(rect, layer), this.taken());
    // A radio button drawn next to an existing group joins it when the user names it the same later; a
    // new one starts its own group with its own name.
    const spec = this.service.spec(this.tool, name, page, rect);
    // Optimistic: the field is drawn and selected now; writing it into the document (a save and reload of the
    // whole file) happens behind it and takes as long as the document is big. Later edits queue after it.
    this.pending.set(name, this.service.preview(spec));
    this.selected = { id: name, widget: 0 };
    this.selectedProposal = null;
    this.fresh = name;
    this.tool = 'select';
    this.emit();
    const ok = await this.run(this.service.create([spec]));
    if (!ok) {
      this.pending.delete(name);
      if (this.selected?.id === name) this.selected = null;
    }
    this.emit();
    return ok;
  }
  async update(patch: FieldPatch): Promise<boolean> {
    const f = this.field;
    return f ? this.run(this.service.update(f, patch)) : false;
  }
  async rename(name: string): Promise<boolean> {
    const f = this.field;
    if (!f) return false;
    const widget = this.selected?.widget ?? 0;
    const ok = await this.app.guard(async () => {
      await this.session.run(this.service.rename(f, name, this.taken()));
      await this.refresh();
      return true;
    });
    // The selection follows the new name, unless the user already moved on (Back, another field).
    if (ok && this.selected?.id === f.id)
      this.selected = {
        id: f.name.includes('.')
          ? `${f.name.slice(0, f.name.lastIndexOf('.') + 1)}${name.trim()}`
          : name.trim(),
        widget,
      };
    this.emit();
    return !!ok;
  }
  async setRect(rect: Rect): Promise<boolean> {
    const f = this.field;
    return f && this.selected ? this.run(this.service.move(f, this.selected.widget, rect)) : false;
  }
  /** Arrow keys nudge by 1 pt, with Shift by 10 pt. */
  async nudge(dx: number, dy: number, shift: boolean): Promise<boolean> {
    const f = this.field;
    if (!f || !this.selected) return false;
    const w = f.widgets[this.selected.widget]!;
    const info = this.session.pageInfos[w.page];
    if (!info) return false;
    return this.setRect(this.service.nudge(w.rect, dx, dy, shift, info.cropBox));
  }
  async remove(): Promise<boolean> {
    const f = this.field;
    if (!f || !this.selected) return false;
    const widget = f.type === 'radio' && f.widgets.length > 1 ? this.selected.widget : undefined;
    const ok = await this.run(this.service.remove(f, widget));
    if (ok) this.selected = null;
    this.emit();
    return ok;
  }

  // ---- Detect fields (FR-FRM-15) -------------------------------------------------------------

  /** Pages being read with OCR while detecting: how many are done of how many. */
  reading: { done: number; total: number } | null = null;
  private readAbort: AbortController | null = null;
  /** Stops reading a scan (the Cancel of the progress line). */
  cancelReading(): void {
    this.readAbort?.abort();
  }
  /** The vision model is set up: "Improve with AI" is offered (never started by itself). */
  async aiAvailable(): Promise<boolean> {
    const settings = this.app.settings.ai;
    return settings.enabled && aiGates(settings).vision && (await this.app.services.ai.isConfigured());
  }
  /**
   * Proposes fields for pages: local on vector pages, on scans too (read with OCR on this device, once per
   * page and session), and with the vision model only when `forceAi` ("Improve with AI") merges its findings.
   */
  async detect(pages: PageIndex[], forceAi = false): Promise<number> {
    if (!this.active && !(await this.toggle())) return 0;
    this.detecting = true;
    this.notice = null;
    this.reading = null;
    this.readAbort = new AbortController();
    this.emit();
    const settings = this.app.settings.ai;
    const gates = aiGates(settings);
    const signal = this.readAbort.signal;
    const res = await this.app.guard(async () => {
      await this.refresh();
      const ocrOn = this.app.services.detection.ocrAvailable;
      return this.app.services.detection.detect(this.session.doc, pages, {
        useAi: settings.enabled && gates.vision && (await this.app.services.ai.isConfigured()),
        forceAi,
        signal,
        ...(ocrOn ? { ocr: { languages: await this.app.scanLanguages(), signal } } : {}),
        progress: (done, total) => {
          this.reading = done < total ? { done, total } : null;
          this.emit();
        },
      });
    });
    this.detecting = false;
    this.reading = null;
    this.readAbort = null;
    if (res) {
      // "Improve with AI" merges with what is already proposed instead of replacing it.
      this.proposals =
        forceAi && this.proposals.length
          ? this.app.services.detection.merge([...this.proposals, ...res.proposals])
          : res.proposals;
      this.notice =
        res.notice ?? (res.proposals.length === 0 && forceAi && !gates.vision ? 'visionOff' : null);
    }
    this.emit();
    return res?.proposals.length ?? 0;
  }
  /** Names a candidate before it is created; an empty name goes back to the automatic one. */
  renameProposal(id: string, label: string): void {
    const text = label.trim();
    this.proposals = this.proposals.map((p) => {
      if (p.id !== id) return p;
      const { label: _old, ...rest } = p;
      return text ? { ...rest, label: text } : rest;
    });
    this.emit();
  }
  toggleProposal(id: string, accepted: boolean): void {
    this.proposals = this.proposals.map((p) => (p.id === id ? { ...p, accepted } : p));
    this.emit();
  }
  acceptAll(accepted = true): void {
    this.proposals = this.proposals.map((p) => ({ ...p, accepted }));
    this.emit();
  }
  /** Turns the accepted proposals into real fields, named from their labels, in one undoable step. */
  async createProposals(): Promise<number> {
    const taken = this.taken();
    const specs = [];
    for (const p of this.proposals.filter((x) => x.accepted)) {
      const tool: FieldTool = p.type === 'checkbox' ? 'checkbox' : p.multiline ? 'multiline' : 'text';
      const name = this.service.autoName(tool, p.label, taken);
      taken.add(name);
      // Text on a printed line stands the configured number of pixels above it, as in the Smart Fill preview.
      const fontSize = tool === 'text' && !p.cells ? detectedFontSize(p.rect.height) : undefined;
      const rect = fontSize
        ? anchoredRect(p.rect, p.lineY, fontSize, this.app.settings.textBaselineOffset)
        : p.rect;
      specs.push(
        this.service.spec(tool, name, p.page, rect, {
          tooltip: p.label,
          ...(fontSize && p.lineY !== undefined ? { fontSize } : {}),
          ...(p.cells ? { comb: true, maxLength: p.cells } : {}),
        }),
      );
    }
    if (specs.length === 0) return 0;
    const ok = await this.run(this.service.create(specs, 'cmd.createFields'));
    if (!ok) return 0;
    this.proposals = [];
    this.selectedProposal = null;
    this.emit();
    return specs.length;
  }
  cancelProposals(): void {
    this.proposals = [];
    this.selectedProposal = null;
    this.notice = null;
    this.emit();
  }
}
