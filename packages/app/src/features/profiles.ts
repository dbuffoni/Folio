import { isDataLabel } from './smart-fill.ts';
import { msg } from '@folio/core';
import {
  DEFAULT_PROFILE_PRESETS,
  FIXED_LABEL_TYPES,
  FIXED_TYPE_ALIASES,
  FIXED_TYPE_LABELS,
  PROFILE_PRESET_KEYS,
  uniqueKey,
  validateProfileValue,
  type Profile,
  type ProfilePresetKey,
  type ProfileFieldType,
  type StoredSignature,
} from '@folio/db';
import type { AppModel } from '../app.ts';
import { ViewModel } from './base.ts';

// ---- Profiles and their editor (FR-FRM-20, FR-AIF-01) ------------------------------------------

export class ProfilesModel extends ViewModel {
  profiles: Profile[] = [];
  /** Built-in presets a new profile can start with ("Start with"), in display order; label key `settings.profile.template.<key>`. */
  readonly presets: readonly ProfilePresetKey[] = PROFILE_PRESET_KEYS;
  /** The presets ticked by default. */
  readonly defaultPresets: readonly ProfilePresetKey[] = DEFAULT_PROFILE_PRESETS;
  editing: string | null = null;
  constructor(private readonly app: AppModel) {
    super();
  }
  private get s() {
    return this.app.services;
  }
  async load(): Promise<void> {
    this.profiles = await this.s.profiles.list();
    this.signatures = await this.s.signaturesRepo.list('signature');
    if (this.editing && !this.profiles.some((p) => p.id === this.editing)) this.editing = null;
    this.emit();
  }
  get current(): Profile | null {
    return this.profiles.find((p) => p.id === this.editing) ?? null;
  }
  open(id: string | null): void {
    this.editing = id;
    this.emit();
  }
  private async run<T>(task: () => Promise<T>): Promise<T | undefined> {
    const out = await this.app.guard(task);
    await this.load();
    return out;
  }

  // ---- profiles ---------------------------------------------------------------------------
  /** New profile: empty, or started with the entries of built-in presets (keys of `presets`; others are ignored). */
  async create(name: string, startWith: readonly string[] = []): Promise<Profile | undefined> {
    return this.run(async () => {
      const p = await this.s.profiles.create(name, startWith);
      this.editing = p.id;
      return p;
    });
  }
  async duplicate(id: string): Promise<void> {
    await this.run(async () => (this.editing = (await this.s.profiles.duplicate(id)).id));
  }
  async remove(id: string): Promise<boolean> {
    if (
      !(await this.app.prompts.confirm(msg('confirm.removeProfile'), {
        danger: true,
        confirmLabel: msg('action.delete'),
      }))
    )
      return false;
    await this.run(() => this.s.profiles.remove(id));
    return true;
  }
  async rename(id: string, name: string): Promise<boolean> {
    return !!(await this.run(async () => (await this.s.profiles.rename(id, name), true)));
  }
  /** Saved signatures a profile can use (kind "signature"; initials are placed by hand). */
  signatures: StoredSignature[] = [];
  async setSignature(profileId: string, signatureId: string | null): Promise<void> {
    await this.run(() => this.s.profiles.setSignature(profileId, signatureId));
  }
  async setDefault(id: string): Promise<void> {
    await this.run(() => this.s.profiles.setDefault(id));
  }

  // ---- entries ----------------------------------------------------------------------------
  /** Adds an empty entry; the key is made from the label and stays as it is when the label changes. */
  async addField(
    profileId: string,
    label: string,
    type: ProfileFieldType = 'text',
  ): Promise<string | undefined> {
    const p = this.profiles.find((x) => x.id === profileId);
    // E-mail, phone and signature entries are named after their type: only the type is chosen.
    const fixed = FIXED_LABEL_TYPES.includes(type);
    const text = fixed ? FIXED_TYPE_LABELS[type]! : label;
    const key = uniqueKey(fixed ? type : label, p?.fields.map((f) => f.key) ?? []);
    return this.run(async () => {
      await this.s.profiles.setField(profileId, {
        key,
        label: text.trim() || key,
        type,
        value: '',
        aliases: FIXED_TYPE_ALIASES[type] ?? [],
      });
      return key;
    });
  }
  /** Typed edits: invalid dates, e-mail addresses and numbers are refused with the reason (no write). */
  async updateField(
    profileId: string,
    key: string,
    patch: Partial<{
      label: string;
      value: string;
      type: ProfileFieldType;
      sensitive: boolean;
      aliases: string[];
      options: string[];
    }>,
  ): Promise<boolean> {
    const f = this.profiles.find((p) => p.id === profileId)?.fields.find((x) => x.key === key);
    if (!f) return false;
    const next = { ...f, ...patch };
    if (FIXED_LABEL_TYPES.includes(next.type))
      next.label =
        isDataLabel({ type: next.type, label: f.label }) || patch.type
          ? FIXED_TYPE_LABELS[next.type]!
          : f.label;
    const problem = validateProfileValue(next.type, next.value);
    if (problem) {
      this.app.toast('warning', msg(`profiles.invalid.${problem}`));
      this.emit();
      return false;
    }
    return !!(await this.run(async () => {
      await this.s.profiles.setField(profileId, next);
      return true;
    }));
  }
  /** Changing a key forgets the remembered mappings that used it, after confirmation. */
  async changeKey(profileId: string, key: string, newKey: string): Promise<boolean> {
    if (
      !(await this.app.prompts.confirm(msg('profiles.confirmKey'), { confirmLabel: msg('action.continue') }))
    )
      return false;
    return !!(await this.run(async () => {
      await this.s.profiles.renameKey(profileId, key, newKey);
      await this.s.mappings.dropKey(profileId, key);
      return true;
    }));
  }
  async removeField(profileId: string, key: string): Promise<void> {
    await this.run(async () => {
      await this.s.profiles.removeField(profileId, key);
      await this.s.mappings.dropKey(profileId, key);
    });
  }
  async moveField(profileId: string, key: string, direction: -1 | 1): Promise<void> {
    const keys = this.profiles.find((p) => p.id === profileId)?.fields.map((f) => f.key) ?? [];
    const at = keys.indexOf(key);
    const to = at + direction;
    if (at < 0 || to < 0 || to >= keys.length) return;
    [keys[at], keys[to]] = [keys[to]!, keys[at]!];
    await this.run(() => this.s.profiles.reorder(profileId, keys));
  }
}
