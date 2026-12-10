import { msg, splitExt } from '@folio/core';
import type { FileRef } from '@folio/ports';
import { DEFAULT_IMAGE_PAGE, isImageName, type ImagePageOptions } from '@folio/services';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Images to PDF (FR-OPT-03, epic E6) --------------------------------------------------------

export class ImagesWizard extends ViewModel {
  items: Array<{ id: string; name: string; bytes: Uint8Array }> = [];
  options: ImagePageOptions = { ...DEFAULT_IMAGE_PAGE };
  busy = false;
  progress = 0;
  private abort?: AbortController;
  constructor(private readonly app: AppModel) {
    super();
  }
  cancel(): void {
    this.abort?.abort();
  }
  async addFiles(refs?: FileRef[]): Promise<void> {
    const picked =
      refs ?? (await this.app.services.platform.files.pickOpen({ multiple: true, accept: ['image'] }));
    for (const ref of picked) {
      if (!isImageName(ref.name)) {
        this.app.toast('warning', msg('images.notAnImage', { name: ref.name }));
        continue;
      }
      const bytes = await this.app.guard(() => this.app.services.platform.files.read(ref));
      if (!bytes) continue;
      const readable = await this.app.services.platform.images.decode(bytes).then(
        () => true,
        () => false,
      );
      if (!readable) {
        this.app.toast('warning', msg('images.notAnImage', { name: ref.name }));
        continue;
      }
      this.items = [...this.items, { id: this.app.services.newId(), name: ref.name, bytes }];
    }
    this.emit();
  }
  move(id: string, toIndex: number): void {
    const from = this.items.findIndex((i) => i.id === id);
    if (from < 0) return;
    const next = [...this.items];
    const [item] = next.splice(from, 1);
    next.splice(Math.max(0, Math.min(next.length, toIndex)), 0, item!);
    this.items = next;
    this.emit();
  }
  remove(id: string): void {
    this.items = this.items.filter((i) => i.id !== id);
    this.emit();
  }
  setOptions(patch: Partial<ImagePageOptions>): void {
    this.options = { ...this.options, ...patch };
    this.emit();
  }
  /** Creates the PDF as a new unsaved tab. */
  async create(): Promise<DocumentSession | null> {
    if (this.items.length === 0 || this.busy) return null;
    this.busy = true;
    this.progress = 0;
    this.abort = new AbortController();
    this.emit();
    try {
      const doc = await this.app.services.imagesToPdf.create(
        this.items,
        this.options,
        this.abort.signal,
        (done, total) => {
          this.progress = done / total;
          this.emit();
        },
      );
      return await this.app.adopt(doc, `${splitExt(this.items[0]!.name)[0]}.pdf`);
    } catch (e) {
      this.app.reportError(e);
      return null;
    } finally {
      this.busy = false;
      this.emit();
    }
  }
}
