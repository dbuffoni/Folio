import { endpointHost, isLoopbackUrl, msg } from '@folio/core';
import { FIXED_TYPE_LABELS, type StoredSignature } from '@folio/db';
import type { PageIndex } from '@folio/ports';
import {
  type AnalysisResult,
  type Preflight,
  type SmartProfile,
  isDateTarget,
  isSignatureTarget,
  type Suggestion,
} from '@folio/services';
import { aiGates } from '../ai-settings.ts';
import type { AppModel } from '../app.ts';
import type { DocumentSession } from '../session.ts';
import { ViewModel } from './base.ts';

// ---- Smart Fill (FR-AIF-03…10, epic E5) --------------------------------------------------------

export type SmartFillStage = 'idle' | 'preflight' | 'analysing' | 'review' | 'empty';
/** A phone or e-mail entry whose label holds the data itself ("name@mail.com"): the label is shown and sent by its type. */
export function isDataLabel(f: { type: string; label: string }): boolean {
  return (f.type === 'email' || f.type === 'phone') && /[@\d]/.test(f.label);
}
export class SmartFillModel extends ViewModel {
  stage: SmartFillStage = 'idle';
  profile: SmartProfile | null = null;
  profiles: SmartProfile[] = [];
  /** The profile the user chose last, kept by the shell between runs; it wins over the default. */
  preferredId: string | null = null;
  onPreferred?: (id: string) => void;
  scope: 'current' | 'all' = 'current';
  preflight: Preflight | null = null;
  result: AnalysisResult | null = null;
  suggestions: Suggestion[] = [];
  /** Suggestion whose box is highlighted on the page ("Locate"). */
  located: string | null = null;
  /** Explains an empty result (a scan with no AI, FR-AIF-14). */
  noticeKey: string | null = null;
  /** Empty signature fields of the pages and the profile's signature for them (option "Sign"). */
  signFields = 0;
  signWith: StoredSignature | null = null;
  signIt = true;
  /**
   * Set when Smart Fill was started with no profile: names the control that was used (`toolbar`, `banner`,
   * `inspector`, or `palette` when there is none) so the hint can be anchored next to it. Null otherwise.
   */
  needProfile: string | null = null;
  dismissNeedProfile(): void {
    this.needProfile = null;
    this.emit();
  }
  private abort?: AbortController;

  constructor(
    private readonly app: AppModel,
    private readonly session: DocumentSession,
  ) {
    super();
  }
  /**
   * The AI path is offered only when it is switched on, configured (FR-AIF-02) and the model can
   * return JSON (FR-AIF-13).
   */
  async aiAvailable(): Promise<boolean> {
    return (
      this.app.settings.ai.enabled &&
      aiGates(this.app.settings.ai).json &&
      (await this.app.services.ai.isConfigured())
    );
  }
  /** Page images are sent only to a model that can see them (FR-AIF-13). */
  private get includeImage(): boolean {
    return this.app.settings.ai.includeImage && aiGates(this.app.settings.ai).vision;
  }
  private pages(): PageIndex[] {
    return this.scope === 'all'
      ? Array.from({ length: this.session.pageCount }, (_, i) => i)
      : [this.session.view.page];
  }
  async loadProfiles(): Promise<void> {
    // An e-mail or phone entry whose label holds the data itself is shown and sent by its type instead.
    this.profiles = (await this.app.services.profiles.list()).map((p) => ({
      ...p,
      fields: p.fields.map((f) => (isDataLabel(f) ? { ...f, label: FIXED_TYPE_LABELS[f.type]! } : f)),
    }));
    this.profile =
      this.profiles.find((p) => p.id === this.profile?.id) ??
      this.profiles.find((p) => p.id === this.preferredId) ??
      this.profiles.find((p) => (p as { isDefault?: boolean }).isDefault) ??
      this.profiles[0] ??
      null;
    this.emit();
  }
  setProfile(id: string): void {
    const chosen = this.profiles.find((p) => p.id === id);
    this.profile = chosen ?? this.profile;
    if (chosen) {
      this.preferredId = chosen.id;
      this.onPreferred?.(chosen.id);
    }
    this.emit();
  }
  setScope(scope: 'current' | 'all'): void {
    this.scope = scope;
    this.emit();
  }

  /** "Auto-fill with my data": shows the pre-flight dialog when the mode has not been acknowledged. */
  async start(origin = 'palette'): Promise<void> {
    this.needProfile = null;
    await this.loadProfiles();
    if (!this.profile) {
      // Not a toast: the hint stays next to the control that was used until it is acted on or dismissed.
      this.needProfile = origin;
      this.emit();
      return;
    }
    const ai = await this.aiAvailable();
    const settings = this.app.settings.ai;
    if (ai) {
      const sf = this.app.services.smartFill;
      const pages = this.pages();
      const { candidates, layers } = await sf.collect(this.session.doc, pages);
      // No fields at all (a scan): the page image is the only input, so it is sent for this run even if
      // the setting is off, after the pre-flight says so. A model without vision cannot do it.
      const noFields = candidates.length === 0;
      const scanned = noFields && pages.some((p) => layers.get(p)?.isScanned);
      if (noFields && !aiGates(settings).vision) {
        if (scanned) this.app.toast('warning', msg('ai.gate.noVision'));
        return this.analyse(false);
      }
      if (noFields || !settings.preflightAcknowledged.includes(settings.mode)) {
        const sizes = new Map(
          pages.map((p) => [p, this.session.pageInfos[p]?.size ?? { width: 612, height: 792 }] as const),
        );
        const req = sf.buildRequest(
          candidates,
          layers,
          sizes,
          this.profile,
          settings.mode,
          settings.maxPagesPerRun,
          pages,
        );
        this.preflight = {
          ...sf.preflight(req, this.profile),
          includesImage: this.includeImage || noFields,
          imageForThisRun: noFields && !this.includeImage,
          destination: { host: endpointHost(settings.baseUrl), local: isLoopbackUrl(settings.baseUrl) },
        };
        this.stage = 'preflight';
        this.emit();
        return;
      }
    }
    await this.analyse(false);
  }
  /** Pre-flight "Send" (optionally "Don't ask again for this mode"). */
  async confirmPreflight(dontAskAgain: boolean): Promise<void> {
    const settings = this.app.settings.ai;
    if (dontAskAgain)
      await this.app.setSetting('ai', {
        ...settings,
        preflightAcknowledged: [...new Set([...settings.preflightAcknowledged, settings.mode])],
      });
    await this.analyse(false);
  }
  cancel(): void {
    this.abort?.abort();
    this.stage = 'idle';
    this.preflight = null;
    this.suggestions = [];
    this.result = null;
    this.located = null;
    this.emit();
  }
  async analyse(reanalyze: boolean): Promise<void> {
    if (!this.profile) return;
    this.stage = 'analysing';
    this.preflight = null;
    this.abort = new AbortController();
    this.emit();
    const settings = this.app.settings.ai;
    const result = await this.app.guard(async () =>
      this.app.services.smartFill.analyze(this.session.doc, this.pages(), this.profile!, {
        useAi: await this.aiAvailable(),
        mode: settings.mode,
        includeImage: this.includeImage,
        canSeeImages: aiGates(settings).vision,
        maxPages: settings.maxPagesPerRun,
        reanalyze,
        signal: this.abort!.signal,
        ocr: { languages: await this.app.scanLanguages(), signal: this.abort!.signal },
      }),
    );
    if (!result) {
      this.stage = 'idle';
      return this.emit();
    }
    this.result = result;
    this.suggestions = result.suggestions;
    await this.findSignatureFields();
    this.stage = result.suggestions.length || this.signFields ? 'review' : 'empty';
    if (result.fallbackReason && result.fallbackReason !== 'notConfigured')
      this.app.toast('warning', msg(`smartfill.fallback.${result.fallbackReason}`));
    this.noticeKey = result.fallbackReason === 'scanNeedsAi' ? 'smartfill.fallback.scanNeedsAi' : null;
    this.emit();
  }
  /** Counts the signature fields the profile's signature would go into. */
  private async findSignatureFields(): Promise<void> {
    this.signFields = 0;
    this.signWith = null;
    const id = this.profile?.signatureId;
    if (!id) return;
    const sig = await this.app.services.signaturesRepo.get(id);
    if (!sig) return;
    this.signWith = sig;
    this.signFields = (await this.signCommand(sig))?.count ?? 0;
  }
  private async signCommand(sig: StoredSignature) {
    const raster = await this.app.services.platform.images.decode(sig.png);
    const data = { kind: sig.kind, svg: sig.svg, raster, width: sig.width, height: sig.height };
    const targets = this.suggestions.filter(isSignatureTarget).map((s) => ({ page: s.page, rect: s.rect }));
    return this.app.services.smartFill.signFields(this.session.doc, this.pages(), data, targets);
  }
  /** Places called "Data" or "Date": the Sign option writes the date of the day there, in the default format. */
  get dateLines(): number {
    return this.suggestions.filter(isDateTarget).length;
  }
  /** A row the Sign option fills by itself, so it needs no profile entry: a signature line or a date line. */
  autoKind(s: Pick<Suggestion, 'fieldType' | 'label' | 'kind' | 'value'>): 'signature' | 'date' | null {
    return isSignatureTarget(s) ? 'signature' : isDateTarget(s) ? 'date' : null;
  }
  private today(): string {
    const d = this.app.services.platform.clock.now();
    return `${String(d.getDate()).padStart(2, '0')}/${String(d.getMonth() + 1).padStart(2, '0')}/${d.getFullYear()}`;
  }
  setSignIt(on: boolean): void {
    this.signIt = on;
    this.emit();
  }
  /** Review panel edits. */
  toggle(ref: string, accepted: boolean): void {
    this.patch(ref, { accepted });
  }
  setValue(ref: string, value: string): void {
    this.patch(ref, { value });
  }
  setKey(ref: string, profileKey: string | null): void {
    this.patch(ref, { profileKey });
  }
  private patch(ref: string, change: Parameters<AppModel['services']['smartFill']['edit']>[1]): void {
    if (!this.profile) return;
    this.suggestions = this.suggestions.map((s) =>
      s.ref === ref ? this.app.services.smartFill.edit(s, change, this.profile!) : s,
    );
    this.emit();
  }
  locate(ref: string | null): void {
    this.located = ref;
    const s = this.suggestions.find((x) => x.ref === ref);
    if (s) this.session.goToPage(s.page);
    this.emit();
  }
  get acceptedCount(): number {
    return this.suggestions.filter((s) => s.accepted && s.value !== '').length;
  }
  /** FR-AIF-10: create a profile entry for an unmatched field and map the field to it. */
  async addToProfile(ref: string, key: string, labelText: string, value: string): Promise<void> {
    if (!this.profile) return;
    await this.app.guard(() =>
      this.app.services.profiles.setField(this.profile!.id, { key, label: labelText, type: 'text', value }),
    );
    await this.loadProfiles();
    const created = this.profile?.fields.find((f) => f.label === labelText);
    if (created) this.setKey(ref, created.key);
  }
  /** Option "Flatten on save": the filled form is closed, fields and all (remembered). */
  get flatten(): boolean {
    return this.app.settings.smartFillFlatten;
  }
  setFlatten(on: boolean): Promise<void> {
    return this.app.setSetting('smartFillFlatten', on);
  }
  /** "Apply selected" / "Apply all high-confidence": one undo step, and the mapping is remembered. */
  async apply(onlyHigh = false): Promise<number> {
    if (!this.result || !this.profile) return 0;
    const svc = this.app.services.smartFill;
    const picked = onlyHigh ? svc.acceptHigh(this.suggestions) : this.suggestions;
    // The Sign option also dates the places named "Data"/"Date" that no entry of the profile fills.
    const date = this.today();
    const list =
      this.signIt && this.signWith
        ? picked.map((s) => (isDateTarget(s) ? { ...s, value: date, accepted: true } : s))
        : picked;
    const taken = new Set((await this.session.fields()).map((f) => f.name));
    const sign = this.signIt && this.signWith ? (await this.signCommand(this.signWith))?.command : undefined;
    const baselineOffset = this.app.settings.textBaselineOffset;
    const cmd = svc.apply(list, undefined, { taken, flatten: this.flatten, extra: sign, baselineOffset });
    if (!cmd) return 0;
    const plan = svc.plan(list, taken, baselineOffset);
    const count = list.filter((s) => s.accepted && s.value !== '').length + (sign ? this.signFields : 0);
    const pages = [...new Set(list.filter((s) => plan.nameByRef.has(s.ref)).map((s) => s.page))];
    const ok = await this.app.guard(async () => {
      await this.session.run(cmd);
      await svc.remember(this.result!, list, this.profile!);
      if (!this.flatten)
        await svc.rememberCreated(this.session.doc, pages, plan.nameByRef, list, this.profile!);
      return true;
    });
    if (!ok) return 0;
    this.app.toastUndo(msg('toast.smartFillApplied', { count }));
    this.cancel();
    return count;
  }
}
