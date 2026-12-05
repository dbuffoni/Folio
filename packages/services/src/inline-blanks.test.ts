import { describe, expect, it } from 'vitest';
import { fixture } from '@folio/testkit';
import { FieldDetectionService } from './index.ts';
import { openFixture } from './testing.ts';

describe('Blanks inside words of a school form @FR-FRM-15 @FR-FRM-07', () => {
  it('"__l__ propri___ figli___ a partecipare" yields four fields, one per blank', async () => {
    const { engine } = await openFixture('text');
    const doc = await engine.open(await fixture('inline-blanks'));
    const out = await new FieldDetectionService({}).detect(doc, [0], { useAi: false });
    const fields = [...out.proposals].sort((a, b) => a.rect.x - b.rect.x);
    expect(fields).toHaveLength(4);
    // Left to right: the two blanks around the "l", then the endings of "propri" and "figli".
    expect(fields.map((p) => Math.round(p.rect.width))).toEqual([14, 14, 21, 21]);
    expect(fields[2]!.label).toBe('propri');
    expect(fields[3]!.label).toBe('figli');
    // Nothing is proposed over the printed words that follow.
    for (const p of fields) expect(p.rect.x + p.rect.width).toBeLessThan(200);
  });

  it('plain words with a single underscore or a spaced "___" stay text', async () => {
    const { engine } = await openFixture('text');
    const doc = await engine.open(await fixture('dotted-form'));
    const out = await new FieldDetectionService({}).detect(doc, [0], { useAi: false });
    expect(out.proposals).toHaveLength(3);
  });
});
