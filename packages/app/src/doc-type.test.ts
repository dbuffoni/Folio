import { describe, expect, it } from 'vitest';
import { FakeOcrEngine } from '@folio/testkit';
import { isFillable } from '@folio/services';
import { CHOOSABLE_DOC_TYPES, guessDocType, type DocType } from './features/doc-type.ts';
import { createTestApp } from './testing.ts';

/** What the Fill & Sign panel reads from a session, as it computes it. */
async function guessFor(fixture: string): Promise<DocType> {
  const t = await createTestApp({ ocr: new FakeOcrEngine() });
  const s = await t.open(fixture);
  const form = t.form(s);
  await form.load();
  const ocr = t.ocr(s);
  await ocr.start();
  await ocr.refreshBanner();
  return guessDocType({
    fieldCount: form.fields.filter(isFillable).length,
    xfaOnly: form.banner.kind === 'xfa' && form.banner.count === 0,
    scanned: ocr.scannedHere,
  });
}

describe('document type guess @FR-FRM-15', () => {
  it('fields win over everything, XFA is its own kind, a text-less page is a scan, the rest is flat', () => {
    expect(guessDocType({ fieldCount: 3, xfaOnly: false, scanned: true })).toBe('form');
    expect(guessDocType({ fieldCount: 0, xfaOnly: true, scanned: false })).toBe('xfa');
    expect(guessDocType({ fieldCount: 0, xfaOnly: false, scanned: true })).toBe('scan');
    expect(guessDocType({ fieldCount: 0, xfaOnly: false, scanned: false })).toBe('flat');
  });

  it('a user can choose a form, a plain document or scanned pages, never XFA', () => {
    expect(CHOOSABLE_DOC_TYPES).toEqual(['form', 'flat', 'scan']);
  });

  it('guesses from generated fixtures: form, flat, scan', async () => {
    expect(await guessFor('acroform')).toBe('form');
    expect(await guessFor('text')).toBe('flat');
    expect(await guessFor('scan')).toBe('scan');
  });
});

describe('field editing belongs to Fill & Sign @FR-FRM-08', () => {
  it('Escape lets go of an armed tool first, then leaves editing; changing mode ends it', async () => {
    const t = await createTestApp();
    const s = await t.open('text');
    const m = t.author(s);
    s.setMode('fill');
    expect(await m.armType('text')).toBe(true);
    expect(m.active).toBe(true);
    await t.registry.run('edit.cancel', t.ctx());
    expect(m.tool).toBe('select');
    expect(m.active).toBe(true);
    await t.registry.run('edit.cancel', t.ctx());
    expect(m.active).toBe(false);
    await m.toggle();
    expect(m.active).toBe(true);
    s.setMode('view');
    await Promise.resolve();
    expect(m.active).toBe(false);
  });
});

describe('Auto-fill profile choice @FR-AIF-01', () => {
  it('the profile chosen is the one used next time, and is reported to the shell', async () => {
    const t = await createTestApp();
    const s = await t.open('text');
    await t.services.profiles.create('Personal', ['identity']);
    await t.services.profiles.create('Work', ['identity']);
    const sf = t.smartFill(s);
    const chosen: string[] = [];
    sf.onPreferred = (id) => chosen.push(id);
    await sf.loadProfiles();
    const work = sf.profiles.find((p) => p.name === 'Work')!;
    sf.setProfile(work.id);
    expect(chosen).toEqual([work.id]);
    await sf.loadProfiles();
    expect(sf.profile?.id).toBe(work.id);
    // A fresh model with the remembered id starts on it, even though another profile is the default.
    const sf2 = t.smartFill(await t.open('text', '/docs/second.pdf'));
    sf2.preferredId = work.id;
    await sf2.loadProfiles();
    expect(sf2.profile?.id).toBe(work.id);
  });
});
