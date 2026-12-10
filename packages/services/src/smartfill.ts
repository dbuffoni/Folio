import {
  AiError,
  CompositeCommand,
  InvalidArgumentError,
  TEXT_BASELINE_OFFSET,
  anchoredRect,
  detectedFontSize,
  NetworkError,
  bboxToUserRect,
  isFolioError,
  toHex,
  utf8,
  type Command,
} from '@folio/core';
import type {
  AiProvider,
  Annotation,
  CryptoService,
  FieldMapping,
  FieldSpec,
  FieldValue,
  FormAnalysisRequest,
  FormField,
  ImageCodec,
  PageIndex,
  PdfDocument,
  ProfileKeyInfo,
  Rect,
  TextLayer,
  TransformId,
} from '@folio/ports';
import type { AnnotationService } from './annotation.ts';
import { label } from './commands.ts';
import { detectAreas, isFillable, type FormService } from './form.ts';
import type { FieldDetectionService, OcrDetectOptions } from './field-detection.ts';
import { FormAuthoringService } from './form-author.ts';
import type { SignatureService } from './signature.ts';
import type { StampService } from './stamp.ts';
import type {
  AnalysisResult,
  Confidence,
  MappingStore,
  Preflight,
  RunLog,
  SmartCandidate,
  SmartProfile,
  Suggestion,
} from './smartfill-types.ts';
import {
  HEURISTIC_THRESHOLD,
  SIGNATURE_LABEL,
  type SignatureData,
  applyTransform,
  containsPhrase,
  fitInside,
  labelNear,
  tokenSetRatio,
} from './smartfill-match.ts';

export * from './smartfill-types.ts';
export * from './smartfill-match.ts';
import { humanize, level, truthy, typeOfCandidate } from './smartfill-match.ts';

export class SmartFillService {
  constructor(
    private readonly deps: {
      crypto: CryptoService;
      forms: FormService;
      annotations: AnnotationService;
      stamps: StampService;
      signatures?: SignatureService;
      mappings: MappingStore;
      /** Absent or unconfigured → local heuristic only. */
      ai?: AiProvider;
      runs?: RunLog;
      images?: ImageCodec;
      /** Names and creates the fields of detected areas (FR-AIF-14). */
      authoring?: FormAuthoringService;
      /** Reads picture-only pages with OCR, so a scan yields labelled areas like a vector page (FR-FRM-15). */
      detection?: FieldDetectionService;
    },
  ) {}
  private get authoring(): FormAuthoringService {
    return this.deps.authoring ?? new FormAuthoringService();
  }

  /** Step 1: candidates of the target pages. AcroForm fields win; pages without any get detected areas. */
  async collect(
    doc: PdfDocument,
    pages: PageIndex[],
    ocr?: OcrDetectOptions,
  ): Promise<{ candidates: SmartCandidate[]; layers: Map<PageIndex, TextLayer> }> {
    const fields = (await doc.listFormFields()).filter(isFillable);
    const layers = new Map<PageIndex, TextLayer>();
    const candidates: SmartCandidate[] = [];
    for (const page of pages) {
      const layer = await doc.getTextLayer(page);
      layers.set(page, layer);
      const here = fields.filter((f) => f.widgets[0]?.page === page);
      for (const field of here) {
        const rect = field.widgets[0]!.rect;
        candidates.push({
          ref: field.id,
          page,
          rect,
          kind: 'acroform',
          fieldType: typeOfCandidate(field),
          name: field.name,
          label: field.label || labelNear(rect, layer) || humanize(field.name),
          options:
            field.options?.map((o) => o.label) ??
            (field.type === 'radio' ? field.widgets.map((w) => w.exportValue ?? '') : undefined),
          field,
        });
      }
      if (here.length === 0) {
        let found = detectAreas(page, await doc.listObjects(page), layer);
        // A picture-only page: read it with OCR (once per session) so its fields come with their labels.
        if (found.length === 0 && this.deps.detection && (await this.deps.detection.isPicturePage(doc, page)))
          found = (await this.deps.detection.detectScanOcr(doc, page, ocr)) ?? found;
        const areas = found.map((a, k) => ({
          ...a,
          id: `p${page + 1}-a${k + 1}`,
        }));
        for (const area of areas) {
          candidates.push({
            ref: area.id,
            page,
            rect: area.rect,
            kind: 'detected',
            fieldType: area.kind === 'checkbox' ? 'checkbox' : 'text',
            label: area.label,
            area,
          });
        }
      }
    }
    return { candidates, layers };
  }

  /** Structural hash of the form (names, types, rounded rects) used to remember mappings (FR-AIF-08). */
  async fingerprint(candidates: SmartCandidate[]): Promise<string> {
    const shape = candidates
      .map(
        (c) =>
          `${c.page}|${c.kind}|${c.fieldType}|${c.name ?? ''}|${Math.round(c.rect.x / 4)},${Math.round(c.rect.y / 4)},${Math.round(c.rect.width / 4)},${Math.round(c.rect.height / 4)}`,
      )
      .join('\n');
    return toHex(await this.deps.crypto.sha256(utf8.encode(shape))).slice(0, 40);
  }

  /**
   * Fingerprint of a form with no fields and no text (a scan): a 8×8 average hash of the downscaled
   * page image plus the page size, so every scan of the same sheet maps to the same remembered mapping.
   */
  async scanFingerprint(doc: PdfDocument, pages: PageIndex[]): Promise<string> {
    const parts: string[] = [];
    for (const p of pages) {
      const info = await doc.getPageInfo(p);
      const img = await doc.render(p, { scale: 16 / Math.max(info.size.width, info.size.height) });
      const cells: number[] = [];
      for (let cy = 0; cy < 8; cy++)
        for (let cx = 0; cx < 8; cx++) {
          const x0 = Math.floor((cx * img.width) / 8);
          const x1 = Math.max(x0 + 1, Math.floor(((cx + 1) * img.width) / 8));
          const y0 = Math.floor((cy * img.height) / 8);
          const y1 = Math.max(y0 + 1, Math.floor(((cy + 1) * img.height) / 8));
          let sum = 0;
          let n = 0;
          for (let y = y0; y < y1 && y < img.height; y++)
            for (let x = x0; x < x1 && x < img.width; x++) {
              const o = (y * img.width + x) * 4;
              sum += img.data[o]! * 0.3 + img.data[o + 1]! * 0.59 + img.data[o + 2]! * 0.11;
              n++;
            }
          cells.push(n ? sum / n : 255);
        }
      const mean = cells.reduce((a, b) => a + b, 0) / cells.length;
      parts.push(
        `${Math.round(info.size.width)}x${Math.round(info.size.height)}r${info.rotation}:${cells.map((c) => (c < mean ? '1' : '0')).join('')}`,
      );
    }
    return toHex(await this.deps.crypto.sha256(utf8.encode(`scan\n${parts.join('\n')}`))).slice(0, 40);
  }

  /** FR-AIF-07: local matching of labels to profile keys, labels and aliases. */
  heuristic(candidates: SmartCandidate[], profile: SmartProfile): FieldMapping[] {
    return candidates.map((c) => {
      const texts = [c.label, c.name ? humanize(c.name) : undefined].filter((t): t is string => !!t);
      let best: { key: string; score: number } | undefined;
      for (const f of profile.fields) {
        const names = [f.label, f.key.replace(/_/g, ' '), ...f.aliases];
        const score = Math.max(
          0,
          ...texts.flatMap((t) => names.map((n) => Math.max(tokenSetRatio(t, n), containsPhrase(t, n)))),
        );
        if (!best || score > best.score) best = { key: f.key, score };
      }
      const hit = best && best.score >= HEURISTIC_THRESHOLD ? best : undefined;
      const target = hit ? profile.fields.find((f) => f.key === hit.key) : undefined;
      let transform: TransformId = 'none';
      if (target?.type === 'date' || c.fieldType === 'date') {
        const hint = `${c.label ?? ''}`.toLowerCase();
        transform = /mm[/.-]dd/.test(hint)
          ? 'date_mdy'
          : /yyyy[/.-]mm/.test(hint)
            ? 'date_iso'
            : /dd[/.-]mm|gg[/.-]mm/.test(hint)
              ? 'date_dmy'
              : 'none';
      }
      return {
        ref: c.ref,
        label: c.label ?? c.name ?? '',
        fieldType: c.fieldType,
        profileKey: hit?.key ?? null,
        transform,
        choiceValue: null,
        confidence: hit ? hit.score : (best?.score ?? 0) * 0.5,
      };
    });
  }

  /** Step 2 + 3 input: the request, limited to `maxPages` and without sensitive values in any mode. */
  buildRequest(
    candidates: SmartCandidate[],
    layers: Map<PageIndex, TextLayer>,
    sizes: Map<PageIndex, { width: number; height: number }>,
    profile: SmartProfile,
    mode: 'mapping_only' | 'with_values',
    maxPages = 3,
    /** The pages being analysed; without candidates (a scan) they cannot be read from the candidates. */
    target?: PageIndex[],
  ): FormAnalysisRequest {
    const pages = [...new Set(target ?? candidates.map((c) => c.page))].slice(0, maxPages);
    const profileKeys: ProfileKeyInfo[] = profile.fields.map((f) => ({
      key: f.key,
      label: f.label,
      type: f.type,
      aliases: f.aliases,
      ...(mode === 'with_values' && !f.sensitive && f.value !== '' ? { value: f.value } : {}),
    }));
    let budget = 40_000; // characters of page text, roughly 12 k tokens with the rest of the payload
    return {
      mode,
      pages: pages.map((page) => {
        const layer = layers.get(page);
        const textLines: Array<{ text: string; rect: Rect }> = [];
        for (const l of layer?.lines ?? []) {
          const text = l.text.replace(/_{3,}/g, '___').trim();
          if (!text || budget - text.length < 0) continue;
          budget -= text.length;
          textLines.push({ text, rect: l.rect });
        }
        return {
          page,
          width: sizes.get(page)?.width ?? 612,
          height: sizes.get(page)?.height ?? 792,
          textLines,
        };
      }),
      candidates: candidates
        .filter((c) => pages.includes(c.page))
        .map(({ ref, page, rect, kind, fieldType, name, label: l, options }) => ({
          ref,
          page,
          rect,
          kind,
          fieldType,
          name,
          label: l,
          options,
        })),
      profileKeys,
    };
  }

  /** FR-AIF-04: exactly what would be sent, for the pre-flight dialog. */
  preflight(req: FormAnalysisRequest, profile: SmartProfile): Preflight {
    return {
      mode: req.mode,
      pages: req.pages.map((p) => p.page + 1),
      candidateCount: req.candidates.length,
      textLineCount: req.pages.reduce((n, p) => n + p.textLines.length, 0),
      sampleLabels: req.candidates
        .map((c) => c.label ?? c.name ?? '')
        .filter(Boolean)
        .slice(0, 6),
      keyCount: req.profileKeys.length,
      valueKeys: req.profileKeys.filter((k) => k.value !== undefined).map((k) => k.key),
      withheldKeys:
        req.mode === 'with_values' ? profile.fields.filter((f) => f.sensitive).map((f) => f.key) : [],
      includesImage: !!req.images?.length,
      estimatedTokens: this.deps.ai?.estimateTokens(req) ?? 0,
    };
  }

  /** Step 5: turn mappings into reviewable suggestions with the values resolved locally. */
  resolve(mappings: FieldMapping[], candidates: SmartCandidate[], profile: SmartProfile): Suggestion[] {
    const byRef = new Map(mappings.map((m) => [m.ref, m]));
    return candidates.map((candidate) => {
      const m = byRef.get(candidate.ref);
      const field = m?.profileKey ? profile.fields.find((f) => f.key === m.profileKey) : undefined;
      let value = field ? applyTransform(field.value, m!.transform, profile) : '';
      let score = field ? (m?.confidence ?? 0) : 0;
      const options = candidate.options ?? [];
      if (field && (candidate.fieldType === 'choice' || candidate.fieldType === 'radio')) {
        // Options are matched case-insensitively against export values; an unknown option is no value.
        const wanted = (m?.choiceValue ?? value).trim().toLowerCase();
        const option =
          options.find((o) => o.toLowerCase() === wanted) ??
          options.find(
            (o) =>
              wanted !== '' && (o.toLowerCase().startsWith(wanted) || wanted.startsWith(o.toLowerCase())),
          );
        value = option ?? '';
        if (!option) score = Math.min(score, 0.3);
      } else if (field && candidate.fieldType === 'checkbox') {
        value =
          m!.transform === 'checkbox_false'
            ? 'false'
            : m!.transform === 'checkbox_true' || truthy(field.value)
              ? 'true'
              : 'false';
      }
      if (field && value === '') score = Math.min(score, 0.3);
      const confidence = level(score);
      return {
        ref: candidate.ref,
        page: candidate.page,
        rect: candidate.rect,
        kind: candidate.kind,
        label: m?.label || candidate.label || candidate.name || candidate.ref,
        fieldType: candidate.fieldType,
        profileKey: field ? field.key : null,
        transform: m?.transform ?? 'none',
        choiceValue: m?.choiceValue ?? null,
        value,
        score,
        confidence,
        accepted: !!field && value !== '' && confidence !== 'low',
        candidate,
      };
    });
  }

  /**
   * FR-AIF-03/07/08: analyse the pages. A remembered mapping is used without any request; otherwise
   * the AI when it is configured and wanted, and the local heuristic as fallback (offline, errors).
   */
  async analyze(
    doc: PdfDocument,
    pages: PageIndex[],
    profile: SmartProfile,
    opts: {
      useAi: boolean;
      mode: 'mapping_only' | 'with_values';
      includeImage?: boolean;
      /** False when the model cannot read images: forms with no fields then stay with the local path. */
      canSeeImages?: boolean;
      maxPages?: number;
      reanalyze?: boolean;
      signal?: AbortSignal;
      /** Languages for reading scanned pages on this device; without them a scan is not read. */
      ocr?: OcrDetectOptions;
    },
  ): Promise<AnalysisResult> {
    if (pages.length === 0) throw new InvalidArgumentError('Choose at least one page');
    const { candidates, layers } = await this.collect(doc, pages, opts.ocr);
    const scanned = candidates.length === 0 && pages.some((p) => layers.get(p)?.isScanned);
    const fingerprint =
      candidates.length === 0 ? await this.scanFingerprint(doc, pages) : await this.fingerprint(candidates);
    // A form with no fields and nothing local detection can find (a scan): only the vision model can
    // detect the fields, and it must be able to see the page (FR-AIF-14).
    const canSee =
      !!opts.useAi &&
      opts.canSeeImages !== false &&
      !!this.deps.ai &&
      !!this.deps.images &&
      (await this.deps.ai.isConfigured());
    if (candidates.length === 0 && !canSee)
      return {
        suggestions: [],
        source: 'heuristic',
        fingerprint,
        ...(scanned ? { fallbackReason: 'scanNeedsAi' as const } : {}),
      };

    if (!opts.reanalyze) {
      const stored = await this.deps.mappings.find(fingerprint, profile.id);
      // A mapping stored from a local-only run must not keep the AI out when the AI is wanted now.
      if (stored && !(opts.useAi && stored.source === 'heuristic')) {
        const known = new Map(stored.mapping.map((e) => [e.fieldRef, e]));
        const mappings: FieldMapping[] = candidates.map((c) => {
          const e = known.get(c.ref);
          return {
            ref: c.ref,
            label: c.label ?? c.name ?? '',
            fieldType: c.fieldType,
            profileKey: e?.profileKey ?? null,
            transform: (e?.transform ?? 'none') as TransformId,
            choiceValue: e?.choiceValue ?? null,
            confidence: e ? 0.95 : 0,
          };
        });
        return {
          suggestions: this.resolve(mappings, candidates, profile),
          source: 'remembered',
          fingerprint,
        };
      }
    }

    const ai = this.deps.ai;
    let fallbackReason: AnalysisResult['fallbackReason'];
    if (opts.useAi) {
      if (!ai || !(await ai.isConfigured())) {
        fallbackReason = 'notConfigured';
      } else {
        const sizes = new Map<PageIndex, { width: number; height: number }>();
        const infos = new Map<PageIndex, Awaited<ReturnType<PdfDocument['getPageInfo']>>>();
        for (const p of pages) {
          const info = await doc.getPageInfo(p);
          infos.set(p, info);
          sizes.set(p, info.size);
        }
        const req = this.buildRequest(candidates, layers, sizes, profile, opts.mode, opts.maxPages, pages);
        // With no candidate the model has nothing but the image to go on, so it is always sent.
        if ((opts.includeImage || candidates.length === 0) && this.deps.images)
          req.images = await this.pageImages(doc, req, candidates);
        try {
          const out = await ai.analyzeForm(req, opts.signal ?? new AbortController().signal);
          await this.deps.runs?.record({
            model: out.model ?? 'unknown',
            mode: opts.mode,
            includedImage: !!req.images?.length,
            inputTokens: out.usage?.inputTokens,
            outputTokens: out.usage?.outputTokens,
            status: 'ok',
          });
          const all = [...candidates];
          const mappings = [...out.fields];
          // Regions the model found in the image that local detection missed become extra candidates.
          out.newAreas.forEach((a, k) => {
            const info = infos.get(a.page);
            if (!info) return;
            // The box is a fraction of the image as shown: page rotation and crop box are applied here.
            const rect = bboxToUserRect(a.bbox, info);
            const ref = `p${a.page + 1}-n${k + 1}`;
            const kind = a.fieldType === 'checkbox' ? 'checkbox' : 'text';
            all.push({
              ref,
              page: a.page,
              rect,
              kind: 'detected',
              fieldType: a.fieldType,
              label: a.label,
              area: { id: ref, page: a.page, rect, kind, label: a.label },
            });
            mappings.push({
              ref,
              label: a.label,
              fieldType: a.fieldType,
              profileKey: a.profileKey,
              transform: 'none',
              confidence: Math.min(a.confidence, 0.8),
            });
          });
          // A field the model left without a key still gets a key when its printed label contains a multi-word
          // name or alias of the profile ("genitore o tutore legale dell'alunno/a" for "tutore legale di").
          const byRef = new Map(all.map((c) => [c.ref, c] as const));
          mappings.forEach((m, i) => {
            const c = byRef.get(m.ref);
            if (m.profileKey || !c || m.fieldType === 'signature') return;
            const texts = [c.label, m.label].filter((t): t is string => !!t);
            const hit = profile.fields.find((f) =>
              [f.label, f.key.replace(/_/g, ' '), ...f.aliases].some((n) =>
                texts.some((t) => containsPhrase(t, n) > 0),
              ),
            );
            if (hit) mappings[i] = { ...m, profileKey: hit.key, confidence: Math.max(m.confidence, 0.9) };
          });
          // Candidates beyond the page cap (or skipped by the model) still get a local suggestion.
          const answered = new Set(mappings.map((m) => m.ref));
          mappings.push(
            ...this.heuristic(
              all.filter((c) => !answered.has(c.ref)),
              profile,
            ),
          );
          return { suggestions: this.resolve(mappings, all, profile), source: 'ai', fingerprint };
        } catch (e) {
          if (isFolioError(e) && e.code === 'cancelled') throw e;
          fallbackReason =
            e instanceof AiError
              ? (e.kind as AnalysisResult['fallbackReason'])
              : e instanceof NetworkError
                ? 'offline'
                : 'server';
          await this.deps.runs?.record({
            model: 'unknown',
            mode: opts.mode,
            includedImage: !!req.images?.length,
            status: `error:${fallbackReason}`,
          });
        }
      }
    }
    return {
      suggestions: this.resolve(this.heuristic(candidates, profile), candidates, profile),
      source: 'heuristic',
      fingerprint,
      fallbackReason,
    };
  }

  /** Page images with numbered candidate boxes (set-of-marks), ≤ 1280 px on the long edge, JPEG. */
  private async pageImages(
    doc: PdfDocument,
    req: FormAnalysisRequest,
    candidates: SmartCandidate[],
  ): Promise<NonNullable<FormAnalysisRequest['images']>> {
    const out: NonNullable<FormAnalysisRequest['images']> = [];
    for (const p of req.pages) {
      const scale = Math.min(2, 1280 / Math.max(p.width, p.height));
      const img = await doc.render(p.page, { scale });
      // Box outlines only: digits would need a font rasteriser; ids are tied to boxes by the coordinates in the text payload.
      for (const c of candidates.filter((x) => x.page === p.page)) {
        const x0 = Math.round(c.rect.x * scale);
        const y0 = Math.round((p.height - c.rect.y - c.rect.height) * scale);
        const x1 = Math.round((c.rect.x + c.rect.width) * scale);
        const y1 = Math.round((p.height - c.rect.y) * scale);
        const px = (x: number, y: number): void => {
          if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
          img.data.set([37, 99, 235, 255], (y * img.width + x) * 4);
        };
        for (let x = x0; x <= x1; x++) for (const y of [y0, y0 + 1, y1 - 1, y1]) px(x, y);
        for (let y = y0; y <= y1; y++) for (const x of [x0, x0 + 1, x1 - 1, x1]) px(x, y);
      }
      out.push({
        page: p.page,
        jpeg: await this.deps.images!.encode(img, 'jpeg', { quality: 0.8 }),
        width: img.width,
        height: img.height,
      });
    }
    return out;
  }

  /** Review-panel edits: change the key or type a value; the suggestion becomes a manual, accepted one. */
  edit(
    s: Suggestion,
    change: { profileKey?: string | null; value?: string; accepted?: boolean },
    profile: SmartProfile,
  ): Suggestion {
    const next = { ...s, ...('accepted' in change ? { accepted: !!change.accepted } : {}) };
    if (change.profileKey !== undefined) {
      const [resolved] = this.resolve(
        [
          {
            ref: s.ref,
            label: s.label,
            fieldType: s.fieldType,
            profileKey: change.profileKey,
            transform: s.transform,
            choiceValue: null,
            confidence: 1,
          },
        ],
        [s.candidate],
        profile,
      );
      Object.assign(next, {
        profileKey: resolved!.profileKey,
        value: resolved!.value,
        score: resolved!.score,
        confidence: resolved!.confidence,
        accepted: resolved!.accepted,
      });
    }
    if (change.value !== undefined)
      Object.assign(next, {
        value: change.value,
        accepted: change.value !== '',
        confidence: 'high' as Confidence,
        score: 1,
      });
    return next;
  }
  /** "Apply all high-confidence". */
  acceptHigh(suggestions: Suggestion[]): Suggestion[] {
    return suggestions.map((s) => ({ ...s, accepted: s.confidence === 'high' && s.value !== '' }));
  }
  /** Fields with no matching data, for the "Add to profile" action (FR-AIF-10). */
  unmatched(suggestions: Suggestion[]): Suggestion[] {
    return suggestions.filter((s) => s.profileKey === null);
  }

  /**
   * What Apply creates: a real form field for every accepted detected area (a flat vector form or a scan),
   * named from its label and unique among `taken` (FR-AIF-14). Pure: the same input gives the same names,
   * so the remembered mapping can be stored under them.
   */
  plan(
    suggestions: Suggestion[],
    taken: ReadonlySet<string> = new Set(),
    baselineOffset: number = TEXT_BASELINE_OFFSET.default,
  ): { specs: FieldSpec[]; nameByRef: Map<string, string> } {
    const used = new Set(taken);
    const specs: FieldSpec[] = [];
    const nameByRef = new Map<string, string>();
    for (const s of suggestions) {
      const area = s.candidate.area;
      if (!s.accepted || s.value === '' || s.candidate.field || !area) continue;
      const checkbox = area.kind === 'checkbox' || s.fieldType === 'checkbox';
      if (checkbox && !truthy(s.value)) continue;
      const tool = checkbox ? 'checkbox' : s.fieldType === 'multiline' ? 'multiline' : 'text';
      const name = this.authoring.autoName(tool, s.label || area.label, used);
      // Same size rule as the Cover & type tool. On a printed line the text stands `baselineOffset` above it, measured from
      // the baseline of the characters; the preview uses the same rule (core field-geometry).
      const fontSize = checkbox || area.kind === 'comb' ? 0 : detectedFontSize(area.rect.height);
      const rect =
        checkbox || area.kind === 'comb'
          ? area.rect
          : anchoredRect(area.rect, area.lineY, fontSize, baselineOffset);
      used.add(name);
      nameByRef.set(s.ref, name);
      specs.push(
        this.authoring.spec(tool, name, s.page, rect, {
          value: checkbox ? 'Yes' : s.value,
          tooltip: s.label || undefined,
          ...(checkbox ? { exportValue: 'Yes' } : {}),
          ...(area.kind === 'comb' && area.cells ? { comb: true, maxLength: area.cells } : {}),
          fontSize,
        }),
      );
    }
    return { specs, nameByRef };
  }

  /**
   * FR-AIF-06, FR-AIF-14: one undoable step. AcroForm fields get values; detected areas become real
   * fields (created and filled together), so there is one way to create fields and one way to fill them.
   */
  /**
   * Puts the profile's signature into every signature field and signature line of the pages that is still empty,
   * fitted inside it with a small margin. Null when there is nothing to sign (no signature, no place, all signed).
   */
  async signFields(
    doc: PdfDocument,
    pages: PageIndex[],
    sig: SignatureData | null,
    extra: Array<{ page: PageIndex; rect: Rect }> = [],
  ): Promise<{ command: Command; count: number } | null> {
    const signatures = this.deps.signatures;
    if (!signatures || !sig) return null;
    const wanted = new Set(pages);
    const widgets: Array<{ page: PageIndex; rect: Rect }> = (await this.deps.forms.fields(doc))
      .filter((f) => f.type === 'signature')
      .flatMap((f) => f.widgets)
      .filter((w) => wanted.has(w.page));
    // A signature line found on a flat form or a scan is only a few points high: the signature may rise above it.
    // Lines are looked for in the page itself, so they are still found after a run created fields on the page.
    const lines: Array<{ page: PageIndex; rect: Rect }> = [...extra];
    for (const page of wanted) {
      const layer = await doc.getTextLayer(page);
      for (const a of detectAreas(page, await doc.listObjects(page), layer))
        if (a.kind !== 'checkbox' && SIGNATURE_LABEL.test(a.label ?? '')) lines.push({ page, rect: a.rect });
    }
    const inside = (r: Rect, p: { x: number; y: number }): boolean =>
      p.x >= r.x && p.x <= r.x + r.width && p.y >= r.y && p.y <= r.y + r.height;
    for (const e of lines) {
      if (!wanted.has(e.page)) continue;
      const box = { ...e.rect, height: Math.max(e.rect.height, 36) };
      const c = { x: box.x + box.width / 2, y: box.y + box.height / 2 };
      if (widgets.some((w) => w.page === e.page && inside(w.rect, c))) continue;
      widgets.push({ page: e.page, rect: box });
    }
    const items: Array<{ page: PageIndex; annotation: Annotation }> = [];
    const existing = new Map<PageIndex, Annotation[]>();
    for (const w of widgets) {
      if (!existing.has(w.page)) existing.set(w.page, await doc.listAnnotations(w.page));
      const centre = { x: w.rect.x + w.rect.width / 2, y: w.rect.y + w.rect.height / 2 };
      const signed = existing
        .get(w.page)!
        .some(
          (a) =>
            a.type === 'stamp' &&
            a.name === 'Signature' &&
            centre.x >= a.rect.x &&
            centre.x <= a.rect.x + a.rect.width &&
            centre.y >= a.rect.y &&
            centre.y <= a.rect.y + a.rect.height,
        );
      if (signed) continue;
      const rect = fitInside(sig, w.rect, 3);
      items.push({
        page: w.page,
        annotation: this.deps.stamps.signatureAnnotation(
          signatures,
          sig,
          { x: rect.x, y: rect.y },
          { width: 0, height: 0 },
          rect,
        ),
      });
    }
    return items.length
      ? { command: this.deps.annotations.addMany(items, 'cmd.signFields'), count: items.length }
      : null;
  }

  apply(
    suggestions: Suggestion[],
    _pageSizes?: Map<PageIndex, { width: number; height: number }>,
    opts: { taken?: ReadonlySet<string>; flatten?: boolean; extra?: Command; baselineOffset?: number } = {},
  ): Command | null {
    const accepted = suggestions.filter((s) => s.accepted && s.value !== '');
    const commands: Command[] = [];
    const fills: Array<{ field: FormField; value: FieldValue }> = [];
    for (const s of accepted) {
      const field = s.candidate.field;
      if (!field) continue;
      const value: FieldValue =
        field.type === 'checkbox' ? truthy(s.value) : field.type === 'listbox' ? [s.value] : s.value;
      fills.push({ field, value });
    }
    const fill = this.deps.forms.fillMany(fills);
    if (fill) commands.push(fill);
    const { specs } = this.plan(suggestions, opts.taken, opts.baselineOffset);
    if (specs.length) commands.push(this.authoring.create(specs, 'cmd.smartFill.create'));
    if (opts.extra) commands.push(opts.extra);
    if (opts.flatten && commands.length) commands.push(this.deps.forms.flatten());
    return commands.length
      ? new CompositeCommand(
          label('cmd.smartFill', { count: accepted.length + (opts.extra ? 1 : 0) }),
          commands,
        )
      : null;
  }

  /**
   * After Apply created fields: stores the mapping under the fingerprint of the form as it now is, keyed by
   * the new field names, so reopening the same document uses it with no request (FR-AIF-08).
   */
  async rememberCreated(
    doc: PdfDocument,
    pages: PageIndex[],
    nameByRef: Map<string, string>,
    suggestions: Suggestion[],
    profile: SmartProfile,
  ): Promise<void> {
    if (nameByRef.size === 0) return;
    const { candidates } = await this.collect(doc, pages);
    if (candidates.length === 0) return;
    const mapping = suggestions
      .filter((s) => s.accepted && s.profileKey && nameByRef.has(s.ref))
      .map((s) => ({
        fieldRef: nameByRef.get(s.ref)!,
        profileKey: s.profileKey!,
        transform: s.transform,
        choiceValue: s.choiceValue ?? null,
      }));
    if (mapping.length)
      await this.deps.mappings.save(await this.fingerprint(candidates), profile.id, mapping, 'manual');
  }

  /** FR-AIF-08: remember what the user accepted so the same form fills instantly next time. */
  async remember(result: AnalysisResult, suggestions: Suggestion[], profile: SmartProfile): Promise<void> {
    const mapping = suggestions
      .filter((s) => s.accepted && s.profileKey)
      .map((s) => ({
        fieldRef: s.ref,
        profileKey: s.profileKey!,
        transform: s.transform,
        choiceValue: s.choiceValue ?? null,
      }));
    if (mapping.length === 0) return;
    await this.deps.mappings.save(
      result.fingerprint,
      profile.id,
      mapping,
      result.source === 'ai' ? 'ai' : result.source === 'remembered' ? 'manual' : 'heuristic',
    );
  }
  forget(result: AnalysisResult, profile: SmartProfile): Promise<void> {
    return this.deps.mappings.forget(result.fingerprint, profile.id);
  }
}
