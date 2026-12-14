import {
  DATE_FORMATS,
  DATE_HEIGHT_LIMITS,
  SIGNATURE_HEIGHT_LIMITS,
  stampScale,
  type DateFormat,
} from '@folio/core';
import type { StoredSignature } from '@folio/db';
import type { Color, PageIndex, Point } from '@folio/ports';
import {
  BUILTIN_STAMPS,
  HANDWRITING_FONTS,
  INK_COLORS,
  type HandwritingFont,
  type SignatureDraft,
  type SignatureKind,
  type StampDef,
  type TextStampStyle,
} from '@folio/services';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import type { ToolController } from '../tools.ts';
import { ViewModel } from './base.ts';

// ---- Sign and stamps (FR-STM-01…03, 05…09, 12; epic E2) ----------------------------------------

export class SignModel extends ViewModel {
  signatures: StoredSignature[] = [];
  customStamps: StampDef[] = [];
  /** The creation dialog is open (first use opens it automatically, FR-STM-09). */
  creating: SignatureKind | null = null;
  /** One-time note that this is not a certificate-based signature (FR-STM-12). */
  showNote = false;

  constructor(private readonly app: AppModel) {
    super();
  }
  readonly fonts = HANDWRITING_FONTS;
  readonly inkColors = INK_COLORS;
  readonly builtinStamps = BUILTIN_STAMPS;

  async load(): Promise<void> {
    this.signatures = await this.app.services.signaturesRepo.list();
    const stored = await this.app.services.stampsRepo.list();
    this.customStamps = [];
    for (const s of stored) {
      if (s.kind === 'text')
        this.customStamps.push(
          this.app.services.stamps.customText(s.id, s.name, s.payload as unknown as TextStampStyle),
        );
      else if (s.png)
        this.customStamps.push(
          this.app.services.stamps.customImage(
            s.id,
            s.name,
            await this.app.services.platform.images.decode(s.png),
            s.kind === 'selection' ? 'selection' : 'image',
          ),
        );
    }
    this.emit();
  }
  of(kind: SignatureKind): StoredSignature[] {
    return this.signatures.filter((s) => s.kind === kind);
  }

  /** The Sign button / G shortcut: place the default signature, or open the creation dialog first. */
  async sign(tools: ToolController, kind: SignatureKind = 'signature'): Promise<'placing' | 'creating'> {
    await this.load();
    const def = this.of(kind).find((s) => s.isDefault) ?? this.of(kind)[0];
    if (!def) {
      this.creating = kind;
      this.emit();
      return 'creating';
    }
    await this.place(tools, def);
    return 'placing';
  }
  openCreate(kind: SignatureKind): void {
    this.creating = kind;
    this.emit();
  }
  closeCreate(): void {
    this.creating = null;
    this.emit();
  }

  /** Drafts for the three tabs of the creation dialog. */
  draftFromStrokes(strokes: Point[][], color: Color): SignatureDraft {
    return this.app.services.signatures.fromStrokes(strokes, this.creating ?? 'signature', color);
  }
  draftFromText(text: string, font: HandwritingFont, color: Color): Promise<SignatureDraft> {
    return this.app.services.signatures.fromText(text, font, this.creating ?? 'signature', color);
  }
  draftFromImage(
    bytes: Uint8Array,
    threshold: number,
    crop?: { x: number; y: number; width: number; height: number },
  ): Promise<SignatureDraft> {
    return this.app.services.signatures.fromImage(bytes, this.creating ?? 'signature', { threshold, crop });
  }

  /** Saves a draft to the library; with `tools`, goes straight to placing it (zero-friction first use). */
  async save(draft: SignatureDraft, name: string, tools?: ToolController): Promise<StoredSignature | null> {
    const stored = await this.app.guard(async () => {
      const png = await this.app.services.platform.images.encode(draft.raster, 'png');
      return this.app.services.signaturesRepo.add(
        {
          name,
          kind: draft.kind,
          source: draft.source,
          svg: draft.svg,
          png,
          width: draft.width,
          height: draft.height,
        },
        { encrypt: this.app.settings.encryptSignatures },
      );
    });
    if (!stored) return null;
    this.creating = null;
    await this.load();
    if (tools) await this.place(tools, stored);
    return stored;
  }
  async rename(id: string, name: string): Promise<void> {
    await this.app.guard(() => this.app.services.signaturesRepo.rename(id, name));
    await this.load();
  }
  async setDefault(id: string): Promise<void> {
    await this.app.services.signaturesRepo.setDefault(id);
    await this.load();
  }
  async remove(id: string): Promise<void> {
    await this.app.services.signaturesRepo.remove(id);
    await this.load();
  }

  /** Ghost follows the pointer; click drops it (FR-STM-03). Shows the one-time note on first use. */
  async place(tools: ToolController, sig: StoredSignature): Promise<void> {
    const raster = await this.app.services.platform.images.decode(sig.png);
    const data = { kind: sig.kind, svg: sig.svg, raster, width: sig.width, height: sig.height };
    tools.beginPlacement({
      kind: 'signature',
      size: { width: sig.width, height: sig.height },
      scaleFor: async (page) =>
        stampScale(
          await tools.bodyTextSize(page),
          this.app.settings.signatureSizePct,
          sig.height,
          SIGNATURE_HEIGHT_LIMITS,
        ),
      preview: sig.png,
      source: { kind: 'signature', id: sig.id },
      make: (rect) => ({
        annotation: this.app.services.stamps.signatureAnnotation(
          this.app.services.signatures,
          data,
          { x: 0, y: 0 },
          { width: 0, height: 0 },
          rect,
        ),
      }),
    });
    if (!this.app.settings.signatureNoteShown) {
      this.showNote = true;
      await this.app.setSetting('signatureNoteShown', true);
    }
    this.emit();
  }
  dismissNote(): void {
    this.showNote = false;
    this.emit();
  }

  /** Stamp ▾ menu: built-in, custom or date stamp. */
  placeStamp(tools: ToolController, def: StampDef): void {
    const stamps = this.app.services.stamps;
    const sample = stamps.annotation(def, { x: 0, y: 0 }, { width: 100000, height: 100000 });
    tools.beginPlacement({
      kind: 'stamp',
      size: { width: sample.rect.width, height: sample.rect.height },
      source:
        def.kind === 'date' && def.dateFormat
          ? { kind: 'date', format: def.dateFormat }
          : { kind: 'stamp', id: def.id },
      ...(def.kind === 'date'
        ? {
            scaleFor: async (page: PageIndex) =>
              stampScale(
                await tools.bodyTextSize(page),
                this.app.settings.dateSizePct,
                sample.rect.height,
                DATE_HEIGHT_LIMITS,
              ),
          }
        : {}),
      make: (rect) => ({ annotation: stamps.annotation(def, { x: 0, y: 0 }, { width: 0, height: 0 }, rect) }),
    });
  }
  /** Insert date (Ctrl+Shift+D): today's date in the chosen format, by default the one from settings (FR-STM-05). */
  placeDate(tools: ToolController, format: DateFormat = this.app.settings.dateFormat): void {
    this.placeStamp(tools, this.app.services.stamps.dateStamp(format));
  }
  /** Choices for the Stamp ▾ menu: every format with today's date written in it. */
  dateChoices(): Array<{ format: DateFormat; text: string; isDefault: boolean }> {
    return DATE_FORMATS.map((format) => ({
      format,
      text: this.app.services.stamps.dateText(format),
      isDefault: format === this.app.settings.dateFormat,
    }));
  }

  async addTextStamp(name: string, style: TextStampStyle): Promise<void> {
    await this.app.guard(() =>
      this.app.services.stampsRepo.add({ name, kind: 'text', payload: { ...style } }),
    );
    await this.load();
  }
  async addImageStamp(name: string, bytes: Uint8Array, kind: 'image' | 'selection' = 'image'): Promise<void> {
    await this.app.guard(async () => {
      const decoded = await this.app.services.platform.images.decode(bytes);
      const png = await this.app.services.platform.images.encode(decoded, 'png');
      return this.app.services.stampsRepo.add({ name, kind, payload: {}, png });
    });
    await this.load();
  }
  /** "Save selection as stamp": a snapshot of a page area becomes a reusable stamp. */
  async addSelectionStamp(
    session: DocumentSession,
    page: PageIndex,
    area: { x: number; y: number; width: number; height: number },
    name: string,
  ): Promise<void> {
    const png = await this.app.guard(() =>
      this.app.services.exporter.snapshotPng(session.doc, page, area, 216),
    );
    if (png) await this.addImageStamp(name, png, 'selection');
  }
  async renameStamp(id: string, name: string): Promise<void> {
    await this.app.guard(() => this.app.services.stampsRepo.rename(id, name));
    await this.load();
  }
  async removeStamp(id: string): Promise<void> {
    await this.app.services.stampsRepo.remove(id);
    await this.load();
  }
  async reorderStamps(ids: string[]): Promise<void> {
    await this.app.services.stampsRepo.reorder(ids);
    await this.load();
  }
}
