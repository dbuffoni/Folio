import { readFileSync } from 'node:fs';
import { describe, expect, it } from 'vitest';

const root = new URL('../apps/desktop/src-tauri/', import.meta.url);
const read = (p: string): string => readFileSync(new URL(p, root), 'utf8');

describe('file-manager verbs', () => {
  const conf = JSON.parse(read('tauri.conf.json'));
  const hooks = read('windows/hooks.nsh');

  it('the Windows installer registers both Explorer verbs per user and removes them @FR-APP-19 @FR-APP-20', () => {
    expect(conf.bundle.windows.nsis.installerHooks).toBe('windows/hooks.nsh');
    expect(conf.bundle.windows.nsis.installMode).toBe('currentUser');
    expect(hooks).toContain('NSIS_HOOK_POSTINSTALL');
    expect(hooks).toContain('NSIS_HOOK_PREUNINSTALL');
    expect(hooks).toContain('shell\\FolioOpen\\command" "" \'"$INSTDIR\\${MAINBINARYNAME}.exe" "%1"\'');
    expect(hooks).toContain('shell\\FolioAutofill\\command" "" \'"$INSTDIR\\${MAINBINARYNAME}.exe" --autofill "%1"\'');
    expect(hooks).toContain('DeleteRegKey HKCU "Software\\Classes\\SystemFileAssociations\\.pdf\\shell\\FolioOpen"');
    expect(hooks).toContain('DeleteRegKey HKCU "Software\\Classes\\SystemFileAssociations\\.pdf\\shell\\FolioAutofill"');
    // Machine-wide keys would need admin rights and would survive a per-user uninstall.
    expect(hooks).not.toMatch(/HKLM|HKCR/);
  });

  it('the macOS bundle declares the PDF document type for Open with @FR-APP-19', () => {
    expect(conf.bundle.fileAssociations).toEqual([expect.objectContaining({ ext: ['pdf'], mimeType: 'application/pdf' })]);
  });
});
