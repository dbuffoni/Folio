import { formatPageRanges, msg, parsePageRanges, splitExt } from '@folio/core';
import type { FileRef, PageIndex } from '@folio/ports';
import { selectParity, selectRange, toggle } from '@folio/services';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Organise (FR-ORG-01…10) -------------------------------------------------------------------

export class OrganiseModel extends ViewModel {
  /** Thumbnail size slider, in pixels of width (FR-ORG-01). */
  thumbSize = 158;
  /** Insertion marker while dragging: the page index the block would be inserted before. */
  dropBefore: number | null = null;

  constructor(
    private readonly app: AppModel,
    private readonly session: DocumentSession,
  ) {
    super();
  }
  get selected(): PageIndex[] {
    return this.session.selection.kind === 'pages' ? this.session.selection.pages : [];
  }
  private setSelection(pages: PageIndex[], anchor?: PageIndex): void {
    const prevAnchor =
      this.session.selection.kind === 'pages' ? this.session.selection.anchor : (pages[0] ?? 0);
    this.session.select(
      pages.length
        ? { kind: 'pages', pages: [...new Set(pages)].sort((a, b) => a - b), anchor: anchor ?? prevAnchor }
        : { kind: 'none' },
    );
    this.emit();
  }
  setThumbSize(px: number): void {
    this.thumbSize = Math.min(320, Math.max(90, Math.round(px)));
    this.emit();
  }

  /** Click, Ctrl/Cmd+click, Shift+click (FR-ORG-02). */
  click(page: PageIndex, mods: { shift?: boolean; mod?: boolean } = {}): void {
    const sel = this.session.selection;
    if (mods.shift && sel.kind === 'pages') this.setSelection(selectRange(sel.anchor, page), sel.anchor);
    else if (mods.mod) this.setSelection(toggle(this.selected, page), page);
    else this.setSelection([page], page);
  }
  /** Rubber-band: every page whose card intersects the band. */
  selectBand(pages: PageIndex[]): void {
    this.setSelection(pages, pages[0]);
  }
  selectAll(): void {
    this.setSelection(
      Array.from({ length: this.session.pageCount }, (_, i) => i),
      0,
    );
  }
  selectOdd(): void {
    this.setSelection(selectParity(this.session.pageCount, 'odd'));
  }
  selectEven(): void {
    this.setSelection(selectParity(this.session.pageCount, 'even'));
  }
  selectNone(): void {
    this.setSelection([]);
  }

  private get pages() {
    return this.app.services.pages;
  }
  /** Pages to act on: the selection, or the given page (hover mini action bar). */
  private target(page?: PageIndex): PageIndex[] {
    return page !== undefined && !this.selected.includes(page) ? [page] : this.selected;
  }

  dragOver(before: number | null): void {
    if (this.dropBefore === before) return;
    this.dropBefore = before;
    this.emit();
  }
  /** Drop: move the dragged pages before `before`. The moved pages stay selected. */
  async drop(dragged: PageIndex, before: number): Promise<void> {
    const pages = this.target(dragged);
    this.dropBefore = null;
    // A contiguous block dropped on or right after itself keeps the order: nothing to do (and nothing to undo).
    const sorted = [...pages].sort((a, b) => a - b);
    const contiguous = sorted.every((p, i) => i === 0 || p === sorted[i - 1]! + 1);
    if (contiguous && before >= sorted[0]! && before <= sorted[sorted.length - 1]! + 1) return this.emit();
    const moved = await this.app.guard(() =>
      this.session.run(this.pages.reorder(this.session.doc, pages, before)),
    );
    if (moved) this.setSelection(moved, moved[0]);
    else this.emit();
  }
  /** Alt+Arrow keyboard reorder. */
  async nudge(direction: -1 | 1): Promise<void> {
    if (this.selected.length === 0) return;
    const cmd = this.pages.nudge(this.session.doc, this.selected, direction);
    if (!cmd) return;
    const moved = await this.app.guard(() => this.session.run(cmd));
    if (moved) this.setSelection(moved, moved[0]);
  }
  async rotate(deg: 90 | 180 | 270, page?: PageIndex): Promise<void> {
    const pages = this.target(page);
    if (pages.length === 0) return;
    const keep = this.selected;
    await this.app.guard(() => this.session.run(this.pages.rotate(this.session.doc, pages, deg)));
    this.setSelection(keep);
  }
  async delete(page?: PageIndex): Promise<void> {
    const pages = this.target(page);
    if (pages.length === 0) return;
    const keep = this.selected;
    const ok = await this.app.guard(async () => {
      await this.session.run(this.pages.delete(this.session.doc, pages));
      return true;
    });
    if (ok) {
      // Deleted pages leave the selection and the others follow their pages, so pressing Delete again
      // does not remove whatever moved into the old positions.
      const gone = new Set(pages);
      const left = keep.filter((p) => !gone.has(p)).map((p) => p - pages.filter((d) => d < p).length);
      if (left.length) this.setSelection(left, left[0]);
      else this.selectNone();
      this.app.toastUndo(msg('toast.pagesDeleted', { count: pages.length }));
    }
  }
  async duplicate(page?: PageIndex): Promise<void> {
    const pages = this.target(page);
    if (pages.length === 0) return;
    const copies = await this.app.guard(() =>
      this.session.run(this.pages.duplicate(this.session.doc, pages)),
    );
    if (copies) this.setSelection(copies, copies[0]);
  }
  /** Insert a blank page before or after the selection (or at the end when nothing is selected). */
  async insertBlank(
    where: 'before' | 'after',
    size: Parameters<AppModel['services']['pages']['blankSize']>[2] = { kind: 'neighbour' },
  ): Promise<void> {
    const sel = this.selected;
    const at =
      sel.length === 0 ? this.session.pageCount : where === 'before' ? sel[0]! : sel[sel.length - 1]! + 1;
    const resolved = await this.pages.blankSize(this.session.doc, where === 'before' ? at + 1 : at, size);
    const added = await this.app.guard(() =>
      this.session.run(this.pages.insertBlank(this.session.doc, at, resolved)),
    );
    if (added !== undefined) this.setSelection([added], added);
  }
  /** Insert pages from another file (dialog) at the given position; `range` uses "1-3,7" syntax. */
  async insertFromFile(at: number, range = ''): Promise<void> {
    const [ref] = await this.app.services.platform.files.pickOpen({ multiple: false, accept: ['pdf'] });
    if (!ref) return;
    await this.insertFromRef(ref, at, range);
  }
  async insertFromRef(ref: FileRef, at: number, range = ''): Promise<void> {
    await this.app.guard(async () => {
      const opened = await this.app.services.documents.open(ref);
      try {
        const pages = parsePageRanges(range, opened.doc.pageCount);
        const added = await this.session.run(this.pages.insertFrom(this.session.doc, opened.doc, pages, at));
        this.setSelection(added, added[0]);
      } finally {
        opened.doc.dispose();
      }
    });
  }
  /** Drag pages from another open tab (split view). */
  async insertFromSession(source: DocumentSession, pages: PageIndex[], at: number): Promise<void> {
    const added = await this.app.guard(() =>
      this.session.run(this.pages.insertFrom(this.session.doc, source.doc, pages, at)),
    );
    if (added) this.setSelection(added, added[0]);
  }
  /** Extract the selection to a new tab; optionally remove it from this document (FR-ORG-09). */
  async extract(removeFromSource = false): Promise<DocumentSession | null> {
    const pages = this.selected;
    if (pages.length === 0) return null;
    const created = await this.app.guard(async () => {
      const doc = await this.pages.extract(this.session.doc, pages);
      if (removeFromSource) await this.session.run(this.pages.delete(this.session.doc, pages));
      return this.app.adopt(doc, `${splitExt(this.session.name)[0]} (pages ${formatPageRanges(pages)}).pdf`);
    });
    return created ?? null;
  }
  /** Replace the selected pages with pages from another file (FR-ORG-10). */
  async replaceFromFile(range = ''): Promise<void> {
    const target = this.selected;
    if (target.length === 0) return;
    const [ref] = await this.app.services.platform.files.pickOpen({ multiple: false, accept: ['pdf'] });
    if (!ref) return;
    await this.app.guard(async () => {
      const opened = await this.app.services.documents.open(ref);
      try {
        const added = await this.session.run(
          this.pages.replace(
            this.session.doc,
            target,
            opened.doc,
            parsePageRanges(range, opened.doc.pageCount),
          ),
        );
        this.setSelection(added, added[0]);
      } finally {
        opened.doc.dispose();
      }
    });
  }
}
