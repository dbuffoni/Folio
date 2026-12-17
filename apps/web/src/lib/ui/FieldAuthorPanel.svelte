<script lang="ts">
  import type { DocumentSession } from '@folio/app';
  import { t } from '#lib/i18n/index.ts';
  import { dep, app, models, track, ui } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';
  import EditStrip from './EditStrip.svelte';

  let { session }: { session: DocumentSession } = $props();
  const m = $derived(models(session));
  const v = $derived(track());
  const author = $derived(dep(v, m.author));
  const field = $derived(dep(v, author.field));
  const compatible = $derived(dep(v, author.compatible));
  let optionsText = $state('');
  $effect(() => {
    const f = field;
    optionsText = (f?.options ?? []).map((o) => o.label).join('\n');
  });
  const isChoice = $derived(field?.type === 'dropdown' || field?.type === 'listbox');
  const label = (id: string): string => t(`author.convert.${id}`);
  async function convert(kind: string): Promise<void> {
    if (kind === 'multiline') await author.update({ multiline: true });
    else if (kind === 'singleline') await author.update({ multiline: false });
    else if (kind === 'listbox') await author.update({ listbox: true });
    else if (kind === 'dropdown') await author.update({ listbox: false });
  }
  async function commitOptions(): Promise<void> {
    const labels = optionsText.split('\n').map((s) => s.trim()).filter(Boolean);
    await author.update({ options: labels.map((l) => ({ label: l, value: l })) });
  }
</script>

<div class="ins-h"><button class="ib" onclick={() => author.closeDetails()} aria-label={t('action.back')}><Icon name="arrow-left" /></button><span class="grow nm-h">{field?.name.split('.').pop()}</span><button class="ib" onclick={() => ui.toggleInspector()} aria-label={t('cmd.toggleInspector')}><Icon name="panel-right-close" /></button></div>
<EditStrip {session} done={false} />

{#if field}
  <div class="ins-s">
    <div class="field"><label for="fa-name">{t('author.name')}</label>
      <input id="fa-name" type="text" value={field.name.split('.').pop()} use:nameFocus={author.fresh === field.name} onchange={(e) => author.rename(e.currentTarget.value)} /></div>
    <div class="field"><label for="fa-tip">{t('author.tooltip')}</label>
      <input id="fa-tip" type="text" value={field.label ?? ''} onchange={(e) => author.update({ tooltip: e.currentTarget.value })} /></div>
    <div class="kv"><span>{t('author.type')}</span><b>{t(`author.type.${field.type}`)}{field.multiline ? ` · ${t('author.type.multiline')}` : ''}</b></div>
    {#each compatible as c (c)}
      <button class="btn sm" onclick={() => convert(c)}>{label(c)}</button>
    {/each}
    <label class="row"><input type="checkbox" checked={field.required} onchange={(e) => author.update({ required: e.currentTarget.checked })} />{t('author.required')}</label>
    <label class="row"><input type="checkbox" checked={field.readOnly && field.type !== 'signature' && field.type !== 'button'} onchange={(e) => author.update({ readOnly: e.currentTarget.checked })} />{t('author.readOnly')}</label>
    {#if field.type === 'text'}
      <div class="field"><label for="fa-max">{t('author.maxLength')}</label>
        <input id="fa-max" type="number" min="1" value={field.maxLength ?? ''} onchange={(e) => author.update({ maxLength: e.currentTarget.value === '' ? null : Number(e.currentTarget.value) })} /></div>
    {/if}
    {#if isChoice}
      <div class="field"><label for="fa-opt">{t('author.options')}</label>
        <textarea id="fa-opt" rows="4" bind:value={optionsText} onchange={commitOptions}></textarea>
        <span class="hint">{t('author.optionsHint')}</span></div>
    {/if}
    <div class="row"><button class="btn danger" onclick={() => author.remove()}><Icon name="trash-2" />{t('action.delete')}</button></div>
  </div>
  <div class="ins-s"><p class="note">{t('author.keys')}</p></div>
{/if}
<div class="ins-s" data-testid="done-editing"><button class="btn primary" onclick={() => author.toggle()} title={t('fillpanel.editingDoneKey')}><Icon name="check" size={14} />{t('author.fillForm')}</button></div>
{#if session.meta.hasSignatures}<div class="ins-s"><div class="callout"><Icon name="triangle-alert" /><span>{t('banner.signed')}</span></div></div>{/if}
<span hidden>{app.settings.theme}</span>

<script module lang="ts">
  /** A field just drawn: its name is selected, ready to type. */
  function nameFocus(node: HTMLInputElement, fresh: boolean): void {
    if (fresh) queueMicrotask(() => (node.focus(), node.select()));
  }
</script>
