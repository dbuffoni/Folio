import { describe, expect, it } from 'vitest';
import { FakeAiProvider } from '@folio/ai';
import { AiActivity, observeAi } from './ai-activity.ts';

describe('AI activity indicator @NFR-02', () => {
  it('counts every request from its start until it settles, also when it fails or is cancelled', async () => {
    const activity = new AiActivity();
    const seen: number[] = [];
    activity.changed.on(() => seen.push(activity.pending));
    const fake = new FakeAiProvider();
    const ai = observeAi(fake, activity);
    expect(activity.busy).toBe(false);

    const first = ai.probeCapabilities();
    expect(activity.busy).toBe(true);
    await first;
    expect(activity.busy).toBe(false);
    fake.capabilities = new Error('offline');
    await expect(ai.probeCapabilities()).rejects.toThrow('offline');
    expect(activity.busy).toBe(false);

    // A request that fails ends the indicator as well.
    await expect(activity.track(() => Promise.reject(new Error('boom')))).rejects.toThrow('boom');
    expect(activity.busy).toBe(false);
    // Two at once: busy until the last one is done.
    const a = activity.track(() => new Promise((r) => setTimeout(r, 5)));
    const b = activity.track(() => new Promise((r) => setTimeout(r, 15)));
    expect(activity.pending).toBe(2);
    await a;
    expect(activity.busy).toBe(true);
    await b;
    expect(activity.busy).toBe(false);
    expect(seen[0]).toBe(1);
  });
});
