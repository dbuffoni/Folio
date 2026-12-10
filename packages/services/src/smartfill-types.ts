import type { FormCandidate, FormField, PageIndex, Rect, SmartFieldType, TransformId } from '@folio/ports';
import type { DetectedArea } from './form.ts';

// ---- data the service works with (kept structural so it does not depend on the db package) ------

export interface SmartProfileField {
  key: string;
  label: string;
  type: string;
  value: string;
  sensitive: boolean;
  aliases: string[];
}
export interface SmartProfile {
  id: string;
  name: string;
  /** Saved signature to put into signature fields (not sent to any AI provider). */
  signatureId?: string | null;
  fields: SmartProfileField[];
}
export interface MappingEntry {
  fieldRef: string;
  profileKey: string;
  transform: string;
  choiceValue?: string | null;
}
export interface MappingStore {
  find(
    docFingerprint: string,
    profileId: string,
  ): Promise<{ mapping: MappingEntry[]; source: 'ai' | 'heuristic' | 'manual' } | null>;
  save(
    docFingerprint: string,
    profileId: string,
    mapping: MappingEntry[],
    source: 'ai' | 'heuristic' | 'manual',
  ): Promise<void>;
  forget(docFingerprint: string, profileId: string): Promise<void>;
}
export interface RunLog {
  record(run: {
    model: string;
    mode: 'mapping_only' | 'with_values';
    includedImage: boolean;
    inputTokens?: number;
    outputTokens?: number;
    status: string;
  }): Promise<void>;
}

export interface SmartCandidate extends FormCandidate {
  /** AcroForm field behind the candidate. */
  field?: FormField;
  /** Detected area behind the candidate. */
  area?: DetectedArea;
}
export type Confidence = 'high' | 'medium' | 'low';
export interface Suggestion {
  ref: string;
  page: PageIndex;
  rect: Rect;
  kind: 'acroform' | 'detected';
  /** Label shown in the review panel. */
  label: string;
  fieldType: SmartFieldType;
  profileKey: string | null;
  transform: TransformId;
  choiceValue?: string | null;
  /** Value that will be written; '' when there is no matching data. */
  value: string;
  score: number;
  confidence: Confidence;
  /** Ticked in the review panel. Low-confidence suggestions start unticked (FR-AIF-05). */
  accepted: boolean;
  candidate: SmartCandidate;
}
export interface AnalysisResult {
  suggestions: Suggestion[];
  source: 'ai' | 'heuristic' | 'remembered';
  fingerprint: string;
  /** Why the AI was not used although it was requested (shown as a notice). */
  fallbackReason?:
    | 'offline'
    | 'unauthorized'
    | 'rateLimited'
    | 'malformed'
    | 'server'
    | 'blocked'
    | 'notConfigured'
    | 'insecure'
    | 'unsupported'
    /** A scanned form and no vision-capable AI: draw the fields by hand and fill them (FR-AIF-14). */
    | 'scanNeedsAi';
}
export interface Preflight {
  mode: 'mapping_only' | 'with_values';
  pages: number[];
  candidateCount: number;
  textLineCount: number;
  /** A few labels as examples of what leaves the machine. */
  sampleLabels: string[];
  keyCount: number;
  /** Values are included for these keys (with-values mode, never sensitive ones). */
  valueKeys: string[];
  withheldKeys: string[];
  includesImage: boolean;
  estimatedTokens: number;
  /** Where the request goes; a server on this computer is named "local server" (FR-AIF-12). */
  destination?: { host: string; local: boolean };
  /** The image is sent for this run only because the form has no fields (FR-AIF-14). */
  imageForThisRun?: boolean;
}
