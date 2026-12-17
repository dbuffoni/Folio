<script lang="ts">
  import { formatChord } from '@folio/app';
  import { t } from '#lib/i18n/index.ts';
  import { dep, app, isMac, run, shortcutOf, track, ui } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';
  import AiBusy from './AiBusy.svelte';
  import Logo from './Logo.svelte';
  import Menu, { type MenuItem } from './Menu.svelte';
  import { tip } from './tip.ts';

  const sessions = $derived(dep(track(), app.sessions));
  const activeId = $derived(dep(track(), app.activeId));
  const theme = $derived(dep(track(), app.settings.theme));
  let menu = $state<{ x: number; y: number } | null>(null);
  let dragId = $state<string | null>(null);
  let recents = $state<Awaited<ReturnType<typeof app.recentFiles>>>([]);
  const k = (s: string): string => formatChord(s, isMac);
  let strip: HTMLElement | undefined = $state();
  // With many documents open the active tab may be outside the strip: bring it into view.
  $effect(() => {
    void activeId;
    void sessions.length;
    const host = strip;
    if (!host) return;
    requestAnimationFrame(() =>
      host
        .querySelector<HTMLElement>('[aria-current="page"]')
        ?.scrollIntoView({ inline: 'nearest', block: 'nearest' }),
    );
  });

  async function openMenu(e: MouseEvent): Promise<void> {
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    recents = (await app.recentFiles()).slice(0, 5);
    menu = { x: r.left, y: r.bottom + 4 };
  }
  const items = $derived.by((): MenuItem[] => {
    const has = !!activeId;
    const why = has ? undefined : t('menu.needsDocument');
    /** A menu entry for a registry command: its shortcut is looked up, never typed twice. */
    const c = (icon: string, key: string, id: string, needsDoc = false): MenuItem => ({
      icon,
      label: t(key),
      shortcut: shortcutOf(id),
      disabled: needsDoc && !has,
      reason: needsDoc ? why : undefined,
      run: () => void run(id),
    });
    return [
      c('folder-open', 'cmd.open', 'file.open'),
      ...(recents.length
        ? ([
            { kind: 'head', label: t('home.recent') },
            ...recents.map((r): MenuItem => ({
              icon: 'file-text',
              label: r.displayName,
              run: () => void app.openRecent(r),
            })),
          ] as MenuItem[])
        : []),
      { kind: 'sep' },
      c('save', 'cmd.save', 'file.save', true),
      c('save-all', 'cmd.saveAs', 'file.saveAs', true),
      c('copy', 'cmd.exportCopy', 'file.exportCopy', true),
      { kind: 'sep' },
      { kind: 'head', label: t('menu.tools') },
      c('files', 'cmd.merge', 'task.merge'),
      c('scissors', 'cmd.split', 'task.split', true),
      c('images', 'cmd.imagesToPdf', 'task.images'),
      c('file-image', 'cmd.exportImages', 'export.images', true),
      c('scan-text', 'cmd.ocr.open', 'task.ocr', true),
      c('table', 'cmd.tableWholePage', 'task.tableWhole', true),
      c('file-down', 'cmd.compress', 'export.compress', true),
      c('badge-check', 'cmd.digitalSign', 'sign.digital', true),
      c('shield-check', 'cmd.verifySignatures', 'sign.verify', true),
      { kind: 'sep' },
      c('info', 'cmd.properties', 'file.properties', true),
      c('history', 'cmd.history', 'edit.history', true),
      c('printer', 'cmd.print', 'file.print', true),
      { kind: 'sep' },
      c('book-open', 'cmd.tutorial', 'help.tutorial'),
      c('keyboard', 'cmd.shortcuts', 'help.shortcuts'),
      c('settings', 'cmd.settings', 'settings.open'),
      c('x', 'cmd.closeTab', 'file.close', true),
    ];
  });
  /** Right-click, Menu key or Shift+F10 on a tab: close and move it (the chords are listed beside the items). */
  let tabMenu = $state<{ x: number; y: number; id: string } | null>(null);
  function openTabMenu(x: number, y: number, id: string): void {
    app.activate(id);
    tabMenu = { x, y, id };
  }
  function tabKeys(e: KeyboardEvent, id: string): void {
    if (e.key !== 'ContextMenu' && !(e.key === 'F10' && e.shiftKey)) return;
    e.preventDefault();
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    openTabMenu(r.left, r.bottom + 4, id);
  }
  const tabItems = $derived.by((): MenuItem[] => {
    if (!tabMenu) return [];
    // The menu closes before an item runs, so the items keep their own copy of the tab id.
    const id = tabMenu.id;
    const at = sessions.findIndex((s) => s.id === id);
    return [
      {
        icon: 'arrow-left',
        label: t('cmd.tabMoveLeft'),
        shortcut: shortcutOf('tab.moveLeft'),
        disabled: at <= 0,
        reason: at <= 0 ? t('menu.firstTab') : undefined,
        run: () => void app.moveTabBy(id, -1),
      },
      {
        icon: 'arrow-right',
        label: t('cmd.tabMoveRight'),
        shortcut: shortcutOf('tab.moveRight'),
        disabled: at >= sessions.length - 1,
        reason: at >= sessions.length - 1 ? t('menu.lastTab') : undefined,
        run: () => void app.moveTabBy(id, 1),
      },
      { kind: 'sep' },
      {
        icon: 'x',
        label: t('cmd.closeTab'),
        shortcut: shortcutOf('file.close'),
        run: () => void app.closeTab(id),
      },
    ];
  });
  const dark = $derived(
    theme === 'dark' ||
      (theme === 'system' &&
        typeof matchMedia !== 'undefined' &&
        matchMedia('(prefers-color-scheme: dark)').matches),
  );
</script>

<header id="titlebar">
  <button
    class="ib"
    onclick={openMenu}
    use:tip={t('ui.mainMenu')}
    aria-label={t('ui.mainMenu')}
    aria-haspopup="menu"><Icon name="menu" /></button
  >
  <button class="brand" onclick={() => app.showHome()} use:tip={t('ui.home')}
    ><Logo size={20} /><span>Folio</span></button
  >
  <nav id="tabs" bind:this={strip} aria-label={t('ui.openDocuments')}>
    {#each sessions as s, i (s.id)}
      <!-- Document tabs are navigation buttons with a sibling close button: a control nested in a tab cannot be reached by assistive technology. -->
      <div
        class="tab"
        class:on={s.id === activeId}
        role="presentation"
        draggable="true"
        onauxclick={(e) => e.button === 1 && (e.preventDefault(), void app.closeTab(s.id))}
        oncontextmenu={(e) => (e.preventDefault(), openTabMenu(e.clientX, e.clientY, s.id))}
        ondragstart={() => (dragId = s.id)}
        ondragover={(e) => dragId && e.preventDefault()}
        ondrop={() => (dragId && app.moveTab(dragId, i), (dragId = null))}
      >
        <button
          class="tabb"
          aria-current={s.id === activeId ? 'page' : undefined}
          title={s.name}
          onclick={() => app.activate(s.id)}
          onkeydown={(e) => tabKeys(e, s.id)}
        >
          <Icon name="file-text" />
          <span class="nm">{s.title}</span>
          {#if s.meta.isEncrypted}<span
              class="lock"
              title={s.meta.permissions
                ? t('perm.lockRestricted')
                : s.meta.ownerUnlocked
                  ? t('perm.unlocked')
                  : t('perm.lock')}><Icon name={s.meta.ownerUnlocked ? 'lock-open' : 'lock'} /></span
            >{/if}
          {#if s.dirty}<i class="dot" title={t('ui.unsaved')}></i>{/if}
        </button>
        <button
          class="x"
          style="border:0;background:none;color:inherit;cursor:pointer;padding:0"
          onclick={() => void app.closeTab(s.id)}
          aria-label={t('ui.closeTab', { name: s.name })}><Icon name="x" /></button
        >
      </div>
    {/each}
  </nav>
  <AiBusy />
  <span class="sr-only" role="status" aria-live="polite"
    >{app.tabMoved ? t('ui.tabMoved', app.tabMoved) : ''}</span
  >
  <button class="ib" onclick={() => app.showHome()} use:tip={t('ui.newTab')} aria-label={t('ui.newTab')}
    ><Icon name="plus" /></button
  >
  <button class="btn ghost sm" onclick={() => ui.togglePalette(true)} use:tip={t('cmd.palette')}
    ><Icon name="command" /><kbd>{k('Mod+K')}</kbd></button
  >
  <button class="ib" onclick={() => run('view.theme')} use:tip={t('ui.theme')} aria-label={t('ui.theme')}
    ><Icon name={dark ? 'sun' : 'moon'} /></button
  >
  <button
    class="ib"
    onclick={() => run('settings.open')}
    use:tip={t('cmd.settings')}
    aria-label={t('cmd.settings')}><Icon name="settings" /></button
  >
</header>
{#if menu}<Menu {items} anchor={menu} onclose={() => (menu = null)} />{/if}
{#if tabMenu}<Menu items={tabItems} anchor={tabMenu} onclose={() => (tabMenu = null)} />{/if}
