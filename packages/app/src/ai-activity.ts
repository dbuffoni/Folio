import { Emitter } from '@folio/core';
import type { AiProvider } from '@folio/ports';

/**
 * Counts the requests to the AI service that are on their way, so the UI can always show that Folio is working
 * (card 236). Every call goes through `observeAi`, so no AI feature can forget to report it.
 */
export class AiActivity {
  readonly changed = new Emitter<void>();
  private count = 0;
  /** Number of AI requests started and not yet finished or failed. */
  get pending(): number {
    return this.count;
  }
  get busy(): boolean {
    return this.count > 0;
  }
  /** Runs `work`, counting it from the moment it starts until it settles (success, failure or cancel). */
  async track<T>(work: () => Promise<T>): Promise<T> {
    this.count++;
    this.changed.emit();
    try {
      return await work();
    } finally {
      this.count--;
      this.changed.emit();
    }
  }
}

/** The provider as the features see it: same methods, every request reported to `activity`. */
export function observeAi(ai: AiProvider, activity: AiActivity): AiProvider {
  return {
    extractTable: (req, signal) => activity.track(() => ai.extractTable(req, signal)),
    recognizePage: (req, signal) => activity.track(() => ai.recognizePage(req, signal)),
    analyzeForm: (req, signal) => activity.track(() => ai.analyzeForm(req, signal)),
    probeCapabilities: (signal) => activity.track(() => ai.probeCapabilities(signal)),
    isConfigured: () => ai.isConfigured(),
    estimateTokens: (req) => ai.estimateTokens(req),
  };
}
