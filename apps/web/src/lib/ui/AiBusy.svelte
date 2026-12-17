<script lang="ts">
  import { t } from '#lib/i18n/index.ts';
  import { app, dep, track } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';

  /**
   * One small busy indicator for every request to the AI service (card 236): shown from the moment a request
   * starts until it ends, whichever feature sent it. Spoken as a status, never stealing focus.
   */
  const busy = $derived(dep(track(), app.aiBusy));
</script>

<span class="aibusy" role="status" aria-live="polite" data-testid="ai-busy" hidden={!busy}>
  {#if busy}<span class="spin"><Icon name="loader-circle" size={14} /></span><span class="lbl2">{t('ai.working')}</span>{/if}
</span>
