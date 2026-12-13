<script lang="ts">
  import {
    MODES,
    SHAPE_TOOLS,
    aiGates,
    digitalMenu as digitalMenuOf,
    dateMenu as dateMenuOf,
    fillMoreMenu,
    formDataMenu as formDataMenuOf,
    formatChord,
    insertMenu as insertMenuOf,
    layoutMenu as layoutMenuOf,
    saveMenu as saveMenuOf,
    shapeMenu as shapeMenuOf,
    signMenu as signMenuOf,
    stampMenu as stampMenuOf,
    type DocumentSession,
    type FillMoreHost,
    type Mode,
    type ToolId,
  } from '@folio/app';
  import { FIELD_TOOLS } from '@folio/services';
  import { HIGHLIGHT_COLORS } from '@folio/services';
  import { t } from '#lib/i18n/index.ts';
  import {
    dep,
    app,
    isMac,
    models,
    registry,
    commandContext,
    run,
    services,
    shortcutOf,
    sign,
    track,
    ui,
  } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';
  import Menu, { type MenuItem } from './Menu.svelte';
  import { colorToHex, hexToColor, png } from './raster.ts';
  import { tip } from './tip.ts';

  let { session }: { session: DocumentSession } = $props();
  const m = $derived(models(session));
  const mode = $derived(dep(track(), session.mode));
  const tool = $derived(dep(track(), m.tools.tool));
  const opts = $derived(dep(track(), m.tools.options));
  const hs = $derived(dep(track(), session.historyState));
  const selCount = $derived(
    dep(track(), session.selection.kind === 'pages' ? session.selection.pages.length : 0),
  );
  const k = (s?: string): string | undefined => (s ? formatChord(s, isMac) : undefined);
  const FIELD_ICON: Record<string, string> = {
    text: 'text-cursor-input',
    multiline: 'align-left',
    checkbox: 'square-check',
    radio: 'circle-dot',
    dropdown: 'chevrons-up-down',
    listbox: 'list',
    button: 'rectangle-horizontal',
    signature: 'signature',
  };
  const aiAvailable = $derived(app.settings.ai.enabled && aiGates(app.settings.ai).vision);
  const MODE_ICON: Record<Mode, string> = {
    view: 'eye',
    organise: 'layout-grid',
    annotate: 'highlighter',
    fill: 'pen-line',
    edit: 'file-pen',
  };
  const HL = Object.values(HIGHLIGHT_COLORS).map(colorToHex);
  // fixed: user-chosen ink colours written into the PDF; they must not change with the app theme.
  const INK = ['#d32f2f', '#2563eb', '#16803c', '#171a20', '#a15c00'];

  let menu = $state<{ items: MenuItem[]; x: number; y: number } | null>(null);
  function open(e: MouseEvent, items: MenuItem[]): void {
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    menu = { items, x: r.left, y: r.bottom + 4 };
  }
  function pick(id: ToolId, e?: MouseEvent): void {
    m.tools.setTool(id, { sticky: !!e?.shiftKey });
    // Cover & type: the cursor goes to the first detected area, so typing can start at once.
    if (id === 'cover-type') void m.tools.focusFirstArea(session.view.page);
  }
  // Field editing belongs to Edit: leaving that mode ends it.
  $effect(() => {
    if (mode !== 'edit' && m.author.active) void m.author.toggle();
  });
  const cmd = (id: string) => registry.get(id)!;
  const enabled = (id: string): boolean => (track(), registry.isEnabled(id, commandContext()));
  /** Why a permission-gated command is off, shown on hover (FR-SEC-07). */
  const why = (id: string): string | undefined => {
    track();
    const key = registry.denial(id, commandContext());
    return key ? t(key) : undefined;
  };
  const toolWhy = (id: ToolId): string | undefined => why(`tool.${id}`);

  // Menu content lives in @folio/app (toolbar-menus.ts, unit-tested); this component only renders it.
  const host: FillMoreHost = {
    t: (key) => t(key),
    chord: k,
    commandChord: shortcutOf,
    view: () => session.view,
    setLayout: (l) => session.setLayout(l),
    setTheme: (th) => session.setTheme(th),
    pickTool: (id) => pick(id),
    insertBlank: (where) => void m.organise.insertBlank(where),
    openDialog: (id) => ui.openDialog(id),
    run: (id) => void run(id),
    sign: {
      signatures: () => sign.of('signature'),
      initials: () => sign.of('initials'),
      builtinStamps: () => sign.builtinStamps,
      customStamps: () => sign.customStamps,
      dateChoices: () => sign.dateChoices(),
      placeDate: (format) => sign.placeDate(m.tools, format),
      openCreate: (kind) => sign.openCreate(kind),
    },
    activeTool: () => tool,
    canFlatten: () => m.form.fillableCount > 0,
    addImage: () => void addImage(),
    flattenForm: () => m.form.flatten(),
    hasFields: () => m.form.fillableCount > 0,
    exportForm: () => void m.form.exportJson(),
    importForm: () => void m.form.importJson(),
    resetForm: () => void m.form.reset(),
  };
  const layoutMenu = (): MenuItem[] => layoutMenuOf(host);
  const shapeMenu = (): MenuItem[] => shapeMenuOf(host);
  const insertMenu = (): MenuItem[] => insertMenuOf(host);
  const signMenu = (): MenuItem[] => signMenuOf(host);
  const digitalMenu = (): MenuItem[] => digitalMenuOf(host);
  const dateMenu = (): MenuItem[] => dateMenuOf(host);
  const stampMenu = (): MenuItem[] => stampMenuOf(host);
  const saveMenu = (): MenuItem[] => saveMenuOf(host);
  const moreMenu = (): MenuItem[] => fillMoreMenu(host);
  const formDataMenu = (): MenuItem[] => formDataMenuOf(host);

  /** Below 1024 px the lower-priority Fill & Sign groups move into the More menu (card 185). */
  let narrow = $state(false);
  $effect(() => {
    const mq = window.matchMedia('(max-width: 1023px)');
    narrow = mq.matches;
    const on = (e: MediaQueryListEvent): void => void (narrow = e.matches);
    mq.addEventListener('change', on);
    return () => mq.removeEventListener('change', on);
  });
  async function addImage(): Promise<void> {
    const [ref] = await services.platform.files.pickOpen({ accept: ['image'] });
    if (!ref) return;
    const prepared = await app.guard(async () =>
      services.objects.prepare(await services.platform.files.read(ref)),
    );
    if (!prepared) return;
    const w = Math.min(240, prepared.width * 0.75);
    m.tools.beginPlacement({
      kind: 'image',
      size: { width: w, height: (w * prepared.height) / prepared.width },
      make: (rect) => ({ image: { image: prepared.image, rect } }),
    });
    app.toast('info', { key: 'toast.placeHint' });
  }
  async function replaceImage(): Promise<void> {
    const sel = session.selection;
    if (sel.kind !== 'object') return;
    const [ref] = await services.platform.files.pickOpen({ accept: ['image'] });
    if (!ref) return;
    await app.guard(async () =>
      session.run(
        services.objects.replace(
          sel.page,
          sel.id,
          (await services.objects.prepare(await services.platform.files.read(ref))).image,
        ),
      ),
    );
  }
  const stampDef = (id: string) => [...sign.builtinStamps, ...sign.customStamps].find((s) => s.id === id);
  const sigOf = (id: string) => sign.signatures.find((s) => s.id === id);
</script>

{#snippet toolBtn(id: ToolId, icon: string, label: string, shortcut?: string, hint?: string)}
  {@const reason = toolWhy(id)}
  <button
    class="tool"
    class:on={tool === id}
    aria-disabled={reason ? 'true' : undefined}
    onclick={(e) => !reason && pick(id, e)}
    use:tip={[reason ?? (hint ? `${label} · ${hint}` : label), shortcut]}
    aria-label={label}
    aria-pressed={tool === id}
  >
    <Icon name={icon} /><span class="lbl">{label}</span>
  </button>
{/snippet}
{#snippet cmdBtn(id: string, icon: string, label?: string)}
  {@const c = cmd(id)}
  <button
    class="tool"
    disabled={!enabled(id) && !why(id)}
    aria-disabled={why(id) ? 'true' : undefined}
    onclick={() => !why(id) && run(id)}
    use:tip={[why(id) ?? t(c.title), k(c.shortcut)]}
    aria-label={t(c.title)}
  >
    <Icon name={icon} /><span class="lbl">{label ?? t(c.title)}</span>
  </button>
{/snippet}
{#snippet menuBtn(icon: string, label: string, items: () => MenuItem[], shortcut?: string, on = false, minor = false)}
  <button
    class="tool"
    class:minor
    class:on
    onclick={(e) => open(e, items())}
    use:tip={[label, shortcut]}
    aria-label={label}
    aria-haspopup="menu"
  >
    <Icon name={icon} /><span class="lbl">{label}</span><span class="chev"><Icon name="chevron-down" /></span>
  </button>
{/snippet}

{#snippet splitBtn(
  icon: string,
  label: string,
  onmain: () => void,
  items: () => MenuItem[],
  menuLabel: string,
  shortcut?: string,
)}
  <span class="split">
    <button class="tool" onclick={onmain} use:tip={[label, shortcut]} aria-label={label}
      ><Icon name={icon} /><span class="lbl">{t('tool.date')}</span></button
    >
    <button
      class="tool chevbtn"
      onclick={(e) => open(e, items())}
      use:tip={menuLabel}
      aria-label={menuLabel}
      aria-haspopup="menu"><Icon name="chevron-down" /></button
    >
  </span>
{/snippet}

<div id="modebar">
  <div class="seg" id="modes" role="tablist" aria-label={t('mode.label')}>
    {#each MODES as md (md)}
      <button
        role="tab"
        class:on={mode === md}
        aria-selected={mode === md}
        onclick={() => session.setMode(md)}
        use:tip={md === 'organise' ? [t('mode.organise'), k('Mod+Shift+O')] : undefined}
      >
        <Icon name={MODE_ICON[md]} /><span class="lbl2">{t(`mode.${md}`)}</span>
      </button>
    {/each}
  </div>
  <div class="grow"></div>
  <button
    class="ib"
    disabled={!hs.canUndo}
    onclick={() => session.undo()}
    use:tip={[t('cmd.undo'), k('Mod+Z')]}
    aria-label={t('cmd.undo')}><Icon name="undo-2" /></button
  >
  <button
    class="ib"
    disabled={!hs.canRedo}
    onclick={() => session.redo()}
    use:tip={[t('cmd.redo'), k('Mod+Shift+Z')]}
    aria-label={t('cmd.redo')}><Icon name="redo-2" /></button
  >
  <button class="btn ghost" onclick={() => run('edit.find')} use:tip={[t('cmd.find'), k('Mod+F')]}
    ><Icon name="search" /><span class="lbl2">{t('ui.find')}</span></button
  >
  <div class="savegrp">
    <button class="btn primary" onclick={() => run('file.save')} use:tip={[t('cmd.save'), k('Mod+S')]}
      ><Icon name="save" /><span class="lbl2">{t('cmd.save')}</span></button
    >
    <button
      class="btn primary"
      aria-label={t('action.more')}
      aria-haspopup="menu"
      onclick={(e) => open(e, saveMenu())}><Icon name="chevron-down" /></button
    >
  </div>
</div>

<div id="toolbar" class:crowded={mode === 'fill'} role="toolbar" aria-label={t(`mode.${mode}`)}>
  {#if mode === 'view'}
    {@render toolBtn('select', 'mouse-pointer-2', t('tool.select'), k('Alt+V'))}
    {@render toolBtn('snapshot', 'camera', t('tool.snapshot'))}
    {@render toolBtn('table', 'table', t('tool.table'))}
    <span class="vsep"></span>
    {@render menuBtn('columns-2', t('tool.layout'), layoutMenu)}
    {@render cmdBtn('view.zoomOut', 'zoom-out')}
    {@render cmdBtn('view.zoomIn', 'zoom-in')}
    {@render cmdBtn('view.fitWidth', 'move-horizontal')}
    <span class="vsep"></span>
    <button
      class="tool"
      class:on={session.view.theme === 'dark'}
      aria-pressed={session.view.theme === 'dark'}
      onclick={() => session.setTheme(session.view.theme === 'dark' ? 'normal' : 'dark')}
      use:tip={t('tool.darkPages')}
    >
      <Icon name="moon" /><span class="lbl">{t('tool.darkPages')}</span>
    </button>
    {@render cmdBtn('file.print', 'printer')}
    {#if session.view.rotation !== 0}{@render cmdBtn('view.applyRotation', 'rotate-cw-square')}{/if}
  {:else if mode === 'organise'}
    {@render cmdBtn('pages.rotateCcw', 'rotate-ccw', t('tool.rotateLeft'))}
    {@render cmdBtn('pages.rotateCw', 'rotate-cw', t('tool.rotateRight'))}
    {@render cmdBtn('edit.delete', 'trash-2')}
    {@render cmdBtn('pages.duplicate', 'copy', t('tool.duplicate'))}
    {@render cmdBtn('pages.extract', 'file-output', t('tool.extract'))}
    <span class="vsep"></span>
    {@render menuBtn('file-plus', t('tool.insert'), insertMenu)}
    {@render cmdBtn('pages.replace', 'replace', t('tool.replace'))}
    <span class="vsep"></span>
    {@render cmdBtn('task.merge', 'files', t('tool.merge'))}
    {@render cmdBtn('task.split', 'scissors', t('tool.split'))}
    <span class="grow"></span>
    <span class="chip acc">{t('ui.selected', { count: selCount })}</span>
    <button class="btn sm" onclick={() => m.organise.selectAll()}>{t('ui.selectAll')}</button>
  {:else if mode === 'annotate'}
    {@render toolBtn('select', 'mouse-pointer-2', t('tool.select'), k('Alt+V'))}
    <span class="vsep"></span>
    {@render toolBtn('highlight', 'highlighter', t('tool.highlight'), k('Alt+H'), t('tool.sticky'))}
    {@render toolBtn('underline', 'underline', t('tool.underline'))}
    {@render toolBtn('strikeout', 'strikethrough', t('tool.strikeout'))}
    {@render toolBtn('squiggly', 'spline', t('tool.squiggly'))}
    {@render toolBtn('note', 'message-square', t('tool.note'), k('Alt+N'))}
    {@render toolBtn('textbox', 'type', t('tool.textbox'), k('Alt+T'))}
    {@render menuBtn('square', t('tool.shapes'), shapeMenu, 'S', (SHAPE_TOOLS as string[]).includes(tool))}
    <span class="vsep"></span>
    <button
      class="tool"
      onclick={() => (session.setSidebarTab('annotations'), !ui.sidebarOpen && ui.toggleSidebar())}
      use:tip={t('tool.comments')}
      ><Icon name="messages-square" /><span class="lbl">{t('tool.comments')}</span></button
    >
    {@render cmdBtn('export.flattenAnnotations', 'layers', t('tool.flatten'))}
    <span class="grow"></span>
    <span class="tbhint">{t('tool.colour')}</span>
    {#if ['highlight'].includes(tool) || tool === 'select'}
      {#each HL as c (c)}
        <button
          class="swatch"
          class:on={colorToHex(opts.highlightColor) === c}
          style="background:{c}"
          aria-label={c}
          onclick={() => m.tools.setOptions({ highlightColor: hexToColor(c) })}
        ></button>
      {/each}
    {:else}
      {#each INK as c (c)}
        <button
          class="swatch"
          class:on={colorToHex(opts.color) === c}
          style="background:{c}"
          aria-label={c}
          onclick={() => m.tools.setOptions({ color: hexToColor(c), textColor: hexToColor(c) })}
        ></button>
      {/each}
    {/if}
  {:else if mode === 'edit' && m.author.active}
    <button
      class="tool on"
      aria-pressed="true"
      onclick={() => m.author.toggle()}
      use:tip={t('author.fillForm')}
      ><Icon name="text-cursor-input" /><span class="lbl">{t('author.fillForm')}</span></button
    >
    <span class="vsep"></span>
    {#each FIELD_TOOLS as ft (ft)}
      <button
        class="tool"
        class:on={m.author.tool === ft}
        aria-pressed={m.author.tool === ft}
        onclick={() => m.author.setTool(m.author.tool === ft ? 'select' : ft)}
        use:tip={t(`author.tool.${ft}`)}
        ><Icon name={FIELD_ICON[ft] ?? 'square'} /><span class="lbl">{t(`author.tool.${ft}`)}</span></button
      >
    {/each}
    <span class="vsep"></span>
    <button
      class="tool"
      disabled={m.author.detecting}
      onclick={() => m.author.detect([session.view.page])}
      use:tip={t('author.detect')}
      ><Icon name="scan-line" /><span class="lbl">{t('author.detect')}</span></button
    >
    {#if aiAvailable}
      <button
        class="tool"
        disabled={m.author.detecting}
        onclick={() => m.author.detect([session.view.page], true)}
        use:tip={t('author.detectAi')}
        ><Icon name="sparkles" /><span class="lbl">{t('author.detectAi')}</span></button
      >
    {/if}
  {:else if mode === 'fill'}
    <div class="tgrp">
      {@render toolBtn('select', 'text-cursor-input', t('tool.fillForm'), 'Tab', t('tool.fillFormHint'))}
      <button
        class="tool accent"
        onclick={() => (!ui.inspectorOpen && ui.toggleInspector(), void m.smart.start('toolbar'))}
        data-smartfill-origin="toolbar"
        use:tip={`${t('tool.smartFill')} · ${t('tool.autoFillHint')}`}
        aria-label={t('tool.smartFill')}
        ><Icon name="sparkles" /><span class="lbl">{t('tool.smartFill')}</span></button
      >
    </div>
    {#if !narrow}
      <span class="vsep"></span>
      <div class="tgrp">
        {@render toolBtn('cover-type', 'type', t('tool.coverType'), undefined, t('tool.coverHint'))}
        {@render toolBtn('check', 'check', t('tool.check'))}
        {@render toolBtn('cross', 'x', t('tool.cross'))}
      </div>
    {/if}
    <span class="vsep"></span>
    <div class="tgrp">
      {@render menuBtn('signature', t('cmd.sign'), signMenu, k('Alt+G'))}
      {@render splitBtn(
        'calendar',
        t('cmd.insertDate'),
        () => void run('sign.date'),
        dateMenu,
        t('tool.dateFormats'),
        k('Mod+Shift+D'),
      )}
      {@render menuBtn('stamp', t('tool.stamp'), stampMenu, undefined, false, true)}
      {#if !narrow}
        <button class="tool minor" onclick={addImage} use:tip={t('tool.image')}
          ><Icon name="image" /><span class="lbl">{t('tool.image')}</span></button
        >
      {/if}
    </div>
    <span class="vsep"></span>
    {#if !narrow}
      <div class="tgrp">
        <button
          class="tool minor"
          disabled={m.form.fillableCount === 0}
          onclick={() => m.form.flatten()}
          use:tip={t('tool.flattenForm')}
          ><Icon name="layers" /><span class="lbl">{t('tool.flattenForm')}</span></button
        >
        {@render menuBtn('badge-check', t('tool.digitalSignature'), digitalMenu, undefined, false, true)}
        {@render menuBtn('file-input', t('form.menu'), formDataMenu, undefined, false, true)}
      </div>
    {:else}
      <button
        class="tool keeplbl"
        onclick={(e) => open(e, moreMenu())}
        use:tip={t('tool.moreHint')}
        aria-label={t('tool.more')}
        aria-haspopup="menu"
      >
        <Icon name="ellipsis" /><span class="lbl">{t('tool.more')}</span><span class="chev"
          ><Icon name="chevron-down" /></span
        >
      </button>
    {/if}
    <span class="grow"></span>
    <button
      class="tool minor"
      class:on={m.form.highlight}
      aria-pressed={m.form.highlight}
      onclick={() => m.form.toggleHighlight()}
      use:tip={t('tool.highlightFields')}
      ><Icon name="scan-line" /><span class="lbl">{t('tool.highlightFields')}</span></button
    >
  {:else}
    {@render toolBtn('select', 'mouse-pointer-2', t('tool.select'), k('Alt+V'))}
    {@render toolBtn('edit-text', 'text-cursor', t('tool.editText'), k('Alt+E'))}
    {@render toolBtn('add-text', 'type', t('tool.addText'))}
    {@render toolBtn('whiteout', 'eraser', t('tool.whiteout'), undefined, t('tool.whiteoutHint'))}
    <span class="vsep"></span>
    <button class="tool" onclick={addImage} use:tip={t('tool.addImage')}
      ><Icon name="image-plus" /><span class="lbl">{t('tool.addImage')}</span></button
    >
    <button
      class="tool"
      disabled={session.selection.kind !== 'object'}
      onclick={replaceImage}
      use:tip={t('tool.replaceImage')}
      ><Icon name="replace" /><span class="lbl">{t('tool.replaceImage')}</span></button
    >
    {@render cmdBtn('edit.delete', 'trash-2')}
    <span class="vsep"></span>
    <button
      class="tool"
      aria-pressed="false"
      onclick={() => m.author.toggle()}
      use:tip={`${t('author.editForm')} · ${t('author.editFormHint')}`}
      ><Icon name="pencil-ruler" /><span class="lbl">{t('author.editForm')}</span></button
    >
    <span class="grow"></span>
    {#if tool === 'whiteout'}
      <label class="tbhint"
        ><input
          type="checkbox"
          checked={opts.removeUnderWhiteout}
          onchange={(e) => m.tools.setOptions({ removeUnderWhiteout: e.currentTarget.checked })}
        />{t('tool.removeUnder')}</label
      >
      <span class="tbhint"><Icon name="info" />{t('tool.whiteoutHint')}</span>
    {:else if tool === 'add-text'}
      <label class="tbhint"
        ><input
          type="checkbox"
          checked={opts.addAsPageContent}
          onchange={(e) => m.tools.setOptions({ addAsPageContent: e.currentTarget.checked })}
        />{t('tool.asPageContent')}</label
      >
    {/if}
  {/if}
</div>

{#if menu}
  <Menu items={menu.items} anchor={menu} onclose={() => (menu = null)}>
    {#snippet custom(id: string)}
      {@const sig = sigOf(id)}
      {@const def = stampDef(id)}
      {#if sig}
        <button
          class="sigprev"
          style="width:calc(100% - 8px);padding:2px 8px"
          onclick={() => ((menu = null), void sign.place(m.tools, sig))}
          aria-label={sig.name}
        >
          <img use:png={sig.png} alt={sig.name} style="height:28px;max-width:200px;object-fit:contain" />
        </button>
      {:else if def}
        <button class="mi" role="menuitem" onclick={() => ((menu = null), sign.placeStamp(m.tools, def))}>
          {#if def.style}
            <span
              class="stp"
              style="color:rgb({def.style.color.r},{def.style.color.g},{def.style.color
                .b});border-color:currentColor;{def.style.border ? '' : 'border-color:transparent'}"
              >{def.kind === 'builtin' ? t(def.name) : def.style.text}</span
            >
          {:else if def.mark}
            <Icon name={def.mark === 'check' ? 'check' : def.mark === 'cross' ? 'x' : 'circle'} /><span
              class="grow">{t(def.name)}</span
            >
          {:else}
            <Icon name="image" /><span class="grow">{def.name}</span>
          {/if}
        </button>
      {/if}
    {/snippet}
  </Menu>
{/if}
