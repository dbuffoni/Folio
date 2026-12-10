import { splitExt } from '@folio/core';
import type { FileRef } from '@folio/ports';
import {
  DEFAULT_MERGE,
  sortSources,
  type MergeItemInfo,
  type MergeOptions,
  type MergeSource,
} from '@folio/services';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Merge wizard (FR-MRG-01…03, epic E1) ------------------------------------------------------

export interface MergeItem extends MergeSource {
  id: string;
  info: MergeItemInfo;
}
export class MergeWizard extends ViewModel {
  items: MergeItem[] = [];
  options: MergeOptions = { ...DEFAULT_MERGE };
  busy = false;
  progress = 0;
  private abort?: AbortController;

  constructor(private readonly app: AppModel) {
    super();
  }
  get totalPages(): number {
    return this.items.reduce((n, i) => n + (i.info.problem ? 0 : i.info.pageCount), 0);
  }
  get usable(): MergeItem[] {
    return this.items.filter((i) => !i.info.problem);
  }
  get canMerge(): boolean {
    return (
      !this.busy &&
      !this.items.some((i) => i.info.problem === 'badRange') &&
      this.usable.length >= 1 &&
      this.totalPages > 0 &&
      (this.usable.length >= 2 || this.totalPages > 0)
    );
  }

  /** Starts with the open tabs' saved files when called from an editor. */
  async addFiles(refs?: FileRef[]): Promise<void> {
    const picked =
      refs ?? (await this.app.services.platform.files.pickOpen({ multiple: true, accept: ['pdf', 'image'] }));
    for (const ref of picked) {
      const bytes = await this.app.guard(() => this.app.services.platform.files.read(ref));
      if (!bytes) continue;
      await this.addSource({ name: ref.name, bytes });
    }
  }
  /** Adds every open tab with its current content, so unsaved edits and unsaved tabs are merged too. */
  async addOpenDocuments(): Promise<void> {
    for (const s of this.app.sessions) {
      const bytes = await this.app.guard(() => s.doc.save());
      if (bytes) await this.addSource({ name: s.name, bytes });
    }
  }
  async addSource(source: MergeSource): Promise<void> {
    const info = await this.app.services.merge.inspect(source);
    this.items = [...this.items, { ...source, id: this.app.services.newId(), info }];
    this.emit();
  }
  private async refresh(id: string, patch: Partial<MergeSource>): Promise<void> {
    const item = this.items.find((i) => i.id === id);
    if (!item) return;
    const next = { ...item, ...patch };
    next.info = await this.app.services.merge.inspect(next);
    this.items = this.items.map((i) => (i.id === id ? next : i));
    this.emit();
  }
  /** Per-file page range ("1-3,7,10-"). Invalid ranges show a warning chip and exclude the file. */
  setRange(id: string, range: string): Promise<void> {
    return this.refresh(id, { range });
  }
  /** "Enter password" on an encrypted item. */
  setPassword(id: string, password: string): Promise<void> {
    return this.refresh(id, { password });
  }
  remove(id: string): void {
    this.items = this.items.filter((i) => i.id !== id);
    this.emit();
  }
  /** Drag to reorder. */
  move(id: string, toIndex: number): void {
    const from = this.items.findIndex((i) => i.id === id);
    if (from < 0) return;
    const next = [...this.items];
    const [item] = next.splice(from, 1);
    next.splice(Math.max(0, Math.min(next.length, toIndex)), 0, item!);
    this.items = next;
    this.emit();
  }
  sort(by: 'name' | 'date'): void {
    this.items = sortSources(this.items, by);
    this.emit();
  }
  setOptions(patch: Partial<MergeOptions>): void {
    this.options = { ...this.options, ...patch };
    this.emit();
  }
  cancel(): void {
    this.abort?.abort();
  }

  private async build(): Promise<DocumentSession | null> {
    if (!this.canMerge) return null;
    this.busy = true;
    this.progress = 0;
    this.abort = new AbortController();
    this.emit();
    try {
      const doc = await this.app.services.merge.merge(
        this.usable,
        this.options,
        this.abort.signal,
        (done, total) => {
          this.progress = done / total;
          this.emit();
        },
      );
      const first = splitExt(this.usable[0]!.name)[0];
      return await this.app.adopt(doc, `${first} (merged).pdf`);
    } catch (e) {
      this.app.reportError(e);
      return null;
    } finally {
      this.busy = false;
      this.emit();
    }
  }
  /** Primary button: "Merge & open" — a new unsaved tab. */
  mergeAndOpen(): Promise<DocumentSession | null> {
    return this.build();
  }
  /** Secondary button: "Merge & save as…". */
  async mergeAndSave(): Promise<boolean> {
    const session = await this.build();
    return session ? this.app.saveAs(session) : false;
  }
}
