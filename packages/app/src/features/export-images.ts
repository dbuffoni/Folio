import { isValidPageRanges, msg, parsePageRanges, splitExt } from '@folio/core';
import type { ImageFormat } from '@folio/ports';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Export pages as images (FR-OPT-02) --------------------------------------------------------

export class ExportImagesModel extends ViewModel {
  format: ImageFormat = 'png';
  dpi = 150;
  quality = 0.9;
  range = '';
  asZip = false;
  busy = false;
  progress = 0;
  constructor(
    private readonly app: AppModel,
    private readonly session: DocumentSession,
  ) {
    super();
  }
  get formats(): ImageFormat[] {
    return (['png', 'jpeg', 'webp'] as ImageFormat[]).filter((f) =>
      this.app.services.platform.images.supports(f),
    );
  }
  get rangeValid(): boolean {
    return isValidPageRanges(this.range, this.session.pageCount);
  }
  set(patch: Partial<Pick<ExportImagesModel, 'format' | 'dpi' | 'quality' | 'range' | 'asZip'>>): void {
    Object.assign(this, patch);
    this.emit();
  }
  /** Writes one image per page into a chosen folder, or a single ZIP file. */
  async run(): Promise<number> {
    if (!this.rangeValid || this.busy) return 0;
    const files = this.app.services.platform.files;
    const pages = parsePageRanges(this.range, this.session.pageCount);
    const stem = splitExt(this.session.name)[0];
    const target = this.asZip
      ? await files.pickSave({ suggestedName: `${stem}.zip`, kind: 'zip' })
      : await files.pickFolder();
    if (!target) return 0;
    this.busy = true;
    this.emit();
    try {
      const images = await this.app.services.exporter.exportPages(
        this.session.doc,
        pages,
        { format: this.format, dpi: this.dpi, quality: this.format === 'png' ? undefined : this.quality },
        this.session.name,
        undefined,
        (done, total) => {
          this.progress = done / total;
          this.emit();
        },
      );
      if (this.asZip) await files.write(target, this.app.services.exporter.zip(images), { atomic: true });
      else for (const img of images) await files.writeInFolder(target, img.name, img.bytes);
      this.app.toast('success', msg('toast.exportedImages', { count: images.length }));
      return images.length;
    } catch (e) {
      this.app.reportError(e);
      return 0;
    } finally {
      this.busy = false;
      this.emit();
    }
  }
}
