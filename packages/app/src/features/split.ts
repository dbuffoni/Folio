import { isFolioError, isValidPageRanges, msg, type Msg } from '@folio/core';
import type { FileRef, PageIndex } from '@folio/ports';
import {
  DEFAULT_TEMPLATE,
  cutsForEveryN,
  planFiles,
  planSplit,
  toggle,
  type ConflictPolicy,
  type PlannedFile,
  type SplitMode,
} from '@folio/services';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Split wizard (FR-MRG-04…06, epic E7) ------------------------------------------------------

export class SplitWizard extends ViewModel {
  mode: SplitMode['kind'] = 'everyN';
  ranges: string[] = [''];
  everyN = 10;
  cuts: PageIndex[] = [];
  template = DEFAULT_TEMPLATE;
  policy: ConflictPolicy = 'autoNumber';
  folder: FileRef | null = null;
  plan: PlannedFile[] = [];
  /** Why there is no plan (invalid range, bad template…). */
  problem: Msg | null = null;
  busy = false;
  progress = 0;
  private abort?: AbortController;

  constructor(
    private readonly app: AppModel,
    private readonly session: DocumentSession,
  ) {
    super();
  }
  /** Output defaults to the source file's folder (SPEC §7.4). */
  async init(): Promise<void> {
    if (this.session.ref) this.folder = await this.app.services.platform.files.parentOf(this.session.ref);
    await this.recompute();
  }
  private splitMode(): SplitMode {
    switch (this.mode) {
      case 'ranges':
        return { kind: 'ranges', ranges: this.ranges };
      case 'everyN':
        return { kind: 'everyN', n: this.everyN };
      case 'single':
        return { kind: 'single' };
      case 'cuts':
        return { kind: 'cuts', after: this.cuts };
    }
  }
  /** Live preview of the resulting files (FR-MRG-06). */
  async recompute(): Promise<void> {
    try {
      const parts = planSplit(this.session.pageCount, this.splitMode());
      const folder = this.folder;
      this.plan = await planFiles(parts, {
        template: this.template,
        sourceName: this.session.name,
        policy: this.policy,
        exists: async (name) => (folder ? this.app.services.platform.files.exists(folder, name) : false),
      });
      this.problem = null;
    } catch (e) {
      this.plan = [];
      this.problem = isFolioError(e)
        ? msg(`split.problem.${e.params.reason ?? 'range'}`, e.params)
        : msg('error.unexpected');
    }
    this.emit();
  }
  async setMode(mode: SplitMode['kind']): Promise<void> {
    // Switching to the thumbnail strip keeps the cuts equivalent to the current every-N value.
    if (mode === 'cuts' && this.mode === 'everyN')
      this.cuts = cutsForEveryN(this.session.pageCount, this.everyN);
    this.mode = mode;
    await this.recompute();
  }
  async setEveryN(n: number): Promise<void> {
    this.everyN = n;
    await this.recompute();
  }
  async setRange(index: number, value: string): Promise<void> {
    this.ranges = this.ranges.map((r, i) => (i === index ? value : r));
    await this.recompute();
  }
  rangeValid(index: number): boolean {
    const r = this.ranges[index] ?? '';
    return r.trim() === '' || isValidPageRanges(r, this.session.pageCount);
  }
  async addRange(): Promise<void> {
    this.ranges = [...this.ranges, ''];
    await this.recompute();
  }
  async removeRange(index: number): Promise<void> {
    this.ranges = this.ranges.filter((_, i) => i !== index);
    if (this.ranges.length === 0) this.ranges = [''];
    await this.recompute();
  }
  /** Scissors between pages in the thumbnail strip. */
  async toggleCut(after: PageIndex): Promise<void> {
    this.mode = 'cuts';
    this.cuts = toggle(this.cuts, after);
    await this.recompute();
  }
  async setTemplate(template: string): Promise<void> {
    this.template = template;
    await this.recompute();
  }
  async setPolicy(policy: ConflictPolicy): Promise<void> {
    this.policy = policy;
    await this.recompute();
  }
  async pickFolder(): Promise<void> {
    const folder = await this.app.services.platform.files.pickFolder();
    if (folder) {
      this.folder = folder;
      await this.recompute();
    }
  }
  get canRun(): boolean {
    return !this.busy && this.plan.length > 0 && this.folder !== null;
  }
  cancel(): void {
    this.abort?.abort();
  }
  /** Writes the files. With policy "ask", each conflicting file is confirmed. */
  async run(): Promise<{ written: string[]; skipped: string[] } | null> {
    if (!this.canRun) return null;
    const folder = this.folder!;
    this.busy = true;
    this.progress = 0;
    this.abort = new AbortController();
    this.emit();
    try {
      const files = this.app.services.platform.files;
      const result = await this.app.services.split.execute(
        this.session.doc,
        this.plan,
        async (name, bytes) => void (await files.writeInFolder(folder, name, bytes)),
        {
          signal: this.abort.signal,
          overwrite: (name) =>
            this.policy === 'overwrite'
              ? true
              : this.app.prompts.confirm(msg('split.confirmOverwrite', { name }), {
                  danger: true,
                  confirmLabel: msg('split.overwrite'),
                }),
          onProgress: (done, total) => {
            this.progress = done / total;
            this.emit();
          },
        },
      );
      this.app.toast('success', msg('toast.splitDone', { count: result.written.length }));
      return result;
    } catch (e) {
      this.app.reportError(e);
      return null;
    } finally {
      this.busy = false;
      await this.recompute();
    }
  }
}
