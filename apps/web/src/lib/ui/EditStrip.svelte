<script lang="ts">
  import type { DocumentSession } from '@folio/app';
  import { t } from '#lib/i18n/index.ts';
  import { dep, models, track } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';

  /**
   * "Editing fields" indicator (card 226): visible whenever the field overlay is on, with the way out.
   * In the panel it is a strip under the header (the way out, "Done editing fields", sits below the field list: card 234); on the page it floats, for when the panel is closed.
   */
  let { session, floating = false, done = true }: { session: DocumentSession; floating?: boolean; done?: boolean } = $props();
  const v = $derived(track());
  const author = $derived(dep(v, models(session).author));
  const on = $derived(dep(v, author.active && session.mode === 'fill'));
  const armed = $derived(dep(v, author.tool !== 'select'));
</script>

{#if on}
  <div class="editstrip" class:floating role="status" data-testid={floating ? 'editstrip-page' : 'editstrip'}>
    <Icon name="pen-line" size={14} />
    <b class="ttl">{t('fillpanel.editing')}</b>
    {#if done}<button class="btn sm primary" onclick={() => author.toggle()} title={t('fillpanel.editingDoneKey')}><Icon name="check" size={14} />{t('author.fillForm')}</button>{/if}
    <span class="sub">{armed ? t('fillpanel.drawHint', { type: t(`author.tool.${author.tool}`) }) : t('fillpanel.editingHint')}</span>
  </div>
{/if}
