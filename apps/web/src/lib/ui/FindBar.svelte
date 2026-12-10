<script lang="ts">
  import type { DocumentSession } from '@folio/app';
  import { t } from '#lib/i18n/index.ts';
  import { dep, models, track, ui } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';
  import Menu, { type MenuItem } from './Menu.svelte';
  import { tip } from './tip.ts';

  let { session }: { session: DocumentSession } = $props();
  const find = $derived(dep(track(), models(session).find));
  const pos = $derived(dep(track(), find.position));
  let input: HTMLInputElement | undefined = $state();
  const open = $derived(find.open);
  $effect(() => {
    if (open) input?.select();
  });
  let menu = $state<{ x: number; y: number } | null>(null);
  function openOptions(e: MouseEvent): void {
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    menu = { x: r.right, y: r.bottom + 4 };
  }
  const options = $derived<MenuItem[]>([
    {
      icon: 'case-sensitive',
      label: t('ui.matchCase'),
      checked: find.matchCase,
      run: () => find.setOptions({ matchCase: !find.matchCase }),
    },
    {
      icon: 'whole-word',
      label: t('ui.wholeWord'),
      checked: find.wholeWord,
      run: () => find.setOptions({ wholeWord: !find.wholeWord }),
    },
    { kind: 'sep' },
    {
      icon: 'layout-list',
      label: t('ui.searchResults'),
      run: () => (session.setSidebarTab('search'), !ui.sidebarOpen && ui.toggleSidebar()),
    },
  ]);
  /** Esc leaves the bar and returns focus to the document, so the keyboard carries on where the user was reading. */
  function close(): void {
    find.toggle(false);
    document.getElementById('canvas')?.focus();
  }
</script>

{#if find.open}
  <div id="findbar" role="search">
    <span style="margin-left:6px;color:var(--color-fg-3);display:inline-flex"><Icon name="search" /></span>
    <input
      type="text"
      bind:this={input}
      value={find.query}
      placeholder={t('ui.findPlaceholder')}
      aria-label={t('ui.find')}
      oninput={(e) => find.setQuery(e.currentTarget.value)}
      onkeydown={(e) => {
        e.stopPropagation();
        if (e.key === 'Enter') find.step(e.shiftKey ? -1 : 1);
        else if (e.key === 'Escape') close();
      }}
    />
    <span class="note" style="white-space:nowrap" aria-live="polite"
      >{find.query === ''
        ? ''
        : pos.total
          ? t('ui.matches', pos)
          : find.searching
            ? '…'
            : t('ui.noMatch')}</span
    >
    <button
      class="ib"
      disabled={!pos.total}
      onclick={() => find.step(-1)}
      use:tip={[t('ui.prevMatch'), 'Shift+Enter']}
      aria-label={t('ui.prevMatch')}><Icon name="chevron-up" /></button
    >
    <button
      class="ib"
      disabled={!pos.total}
      onclick={() => find.step(1)}
      use:tip={[t('ui.nextMatch'), 'Enter']}
      aria-label={t('ui.nextMatch')}><Icon name="chevron-down" /></button
    >
    <button
      class="ib"
      class:on={find.matchCase || find.wholeWord}
      onclick={openOptions}
      use:tip={t('ui.findOptions')}
      aria-label={t('ui.findOptions')}
      aria-haspopup="menu"><Icon name="sliders-horizontal" /></button
    >
    <button class="ib" onclick={close} aria-label={t('ui.closeFind')}><Icon name="x" /></button>
  </div>
{/if}
{#if menu}<Menu items={options} anchor={{ ...menu, right: true }} onclose={() => (menu = null)} />{/if}
