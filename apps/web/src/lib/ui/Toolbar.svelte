<script lang="ts">
  import {
    MODES,
    SHAPE_TOOLS,
    aiGates,
    dateMenu as dateMenuOf,
    extractMenu as extractMenuOf,
    finishMenu as finishMenuOf,
    fillStampMenu as fillStampMenuOf,
    formDataMenu as formDataMenuOf,
    formatChord,
    imageMenu as imageMenuOf,
    insertMenu as insertMenuOf,
    MARKUP_TOOLS,
    markupMenu as markupMenuOf,
    layoutMenu as layoutMenuOf,
    saveMenu as saveMenuOf,
    shapeMenu as shapeMenuOf,
    signMenu as signMenuOf,
    type DocumentSession,
    type FillMenuHost,
    type Mode,
    type ToolId,
  } from '@folio/app';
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
  import { png } from './raster.ts';
  import { tip } from './tip.ts';

  let { session }: { session: DocumentSession } = $props();
  const m = $derived(models(session));
  const mode = $derived(dep(track(), session.mode));
  const tool = $derived(dep(track(), m.tools.tool));
  const hs = $derived(dep(track(), session.historyState));
  const selCount = $derived(
    dep(track(), session.selection.kind === 'pages' ? session.selection.pages.length : 0),
  );
  const k = (s?: string): string | undefined => (s ? formatChord(s, isMac) : undefined);
  const aiAvailable = $derived(app.settings.ai.enabled && aiGates(app.settings.ai).vision);
  const MODE_ICON: Record<Mode, string> = {
    view: 'eye',
    organise: 'layout-grid',
    annotate: 'highlighter',
    fill: 'pen-line',
    edit: 'file-pen',
  };

  let menu = $state<{ items: MenuItem[]; x: number; y: number } | null>(null);
  function open(e: MouseEvent, items: MenuItem[]): void {
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    menu = { items, x: r.left, y: r.bottom + 4 };
  }
  function pick(id: ToolId, e?: MouseEvent): void {
    m.tools.setTool(id, { sticky: !!e?.shiftKey });
  }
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
  const host: FillMenuHost & { activeTool(): ToolId; addImage(): void; replaceImage(): void; imageSelected(): boolean } = {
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
    formData: {
      hasFields: () => m.form.fillableCount > 0,
      export: () => void m.form.exportJson(),
      import: () => void m.form.importJson(),
      reset: () => void m.form.reset(),
    },
    replaceImage: () => void replaceImage(),
    imageSelected: () => session.selection.kind === 'object',
  };
  const layoutMenu = (): MenuItem[] => layoutMenuOf(host);
  const shapeMenu = (): MenuItem[] => shapeMenuOf(host);
  const insertMenu = (): MenuItem[] => insertMenuOf(host);
  const signMenu = (): MenuItem[] => signMenuOf(host);
  const dateMenu = (): MenuItem[] => dateMenuOf(host);
  const stampMenu = (): MenuItem[] => fillStampMenuOf(host);
  const formDataMenu = (): MenuItem[] => formDataMenuOf(host);
  const saveMenu = (): MenuItem[] => saveMenuOf(host);
  const finishMenu = (): MenuItem[] => finishMenuOf(host);
  const extractMenu = (): MenuItem[] => extractMenuOf(host);
  const markupMenu = (): MenuItem[] => markupMenuOf(host);
  const imageMenu = (): MenuItem[] => imageMenuOf(host);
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
  async function removeSignature(id: string): Promise<void> {
    if (await app.prompts.confirm({ key: 'confirm.removeSignature' }, { danger: true, confirmLabel: { key: 'action.delete' } }))
      await sign.remove(id);
  }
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
{#snippet menuBtn(icon: string, label: string, items: () => MenuItem[], shortcut?: string, on = false, reason?: string)}
  <button
    class="tool"
    class:on
    aria-disabled={reason ? 'true' : undefined}
    onclick={(e) => !reason && open(e, items())}
    use:tip={[reason ?? label, shortcut]}
    aria-label={label}
    aria-haspopup="menu"
  >
    <Icon name={icon} /><span class="lbl">{label}</span><span class="chev"><Icon name="chevron-down" /></span>
  </button>
{/snippet}

{#snippet cmdImage()}
  <button class="tool" onclick={() => void addImage()} use:tip={t('tool.image')} aria-label={t('tool.image')}>
    <Icon name="image" /><span class="lbl">{t('tool.image')}</span>
  </button>
{/snippet}
{#snippet group(label: string)}
  <span class="glbl" aria-hidden="true">{label}</span>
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

<div id="toolbar" class:short={mode !== 'organise'} role="toolbar" aria-label={t(`mode.${mode}`)}>
  {#if mode === 'view'}
    {@render toolBtn('select', 'mouse-pointer-2', t('tool.select'), k('Alt+V'))}
    {@render toolBtn('snapshot', 'camera', t('tool.snapshot'))}
    {@render toolBtn('table', 'table', t('tool.table'))}
    <span class="vsep"></span>
    {@render menuBtn('columns-2', t('tool.layout'), layoutMenu)}
    {#if session.view.rotation !== 0}{@render cmdBtn('view.applyRotation', 'rotate-cw-square')}{/if}
  {:else if mode === 'organise'}
    {@render cmdBtn('pages.rotateCcw', 'rotate-ccw', t('tool.rotateLeft'))}
    {@render cmdBtn('pages.rotateCw', 'rotate-cw', t('tool.rotateRight'))}
    {@render cmdBtn('pages.duplicate', 'copy', t('tool.duplicate'))}
    {@render cmdBtn('edit.delete', 'trash-2')}
    <span class="vsep"></span>
    {@render menuBtn('file-plus', t('tool.insert'), insertMenu)}
    {@render menuBtn('file-output', t('tool.extract'), extractMenu)}
    {@render cmdBtn('task.merge', 'files', t('tool.merge'))}
  {:else if mode === 'annotate'}
    {@render toolBtn('select', 'mouse-pointer-2', t('tool.select'), k('Alt+V'))}
    <span class="vsep"></span>
    {@render menuBtn('highlighter', t('tool.markup'), markupMenu, k('Alt+H'), (MARKUP_TOOLS as string[]).includes(tool), toolWhy('highlight'))}
    {@render toolBtn('note', 'message-square', t('tool.note'), k('Alt+N'))}
    {@render toolBtn('textbox', 'type', t('tool.textbox'), k('Alt+T'), t('tool.textboxHint'))}
    {@render menuBtn('square', t('tool.shapes'), shapeMenu, 'S', (SHAPE_TOOLS as string[]).includes(tool))}
  {:else if mode === 'fill'}
    {@render toolBtn('cover-type', 'type', t('tool.coverType'))}
    {@render toolBtn('check', 'check', t('tool.check'))}
    {@render toolBtn('cross', 'x', t('tool.cross'))}
    {@render cmdImage()}
    {@render menuBtn('calendar', t('tool.date'), dateMenu, k('Mod+Shift+D'))}
    {@render menuBtn('signature', t('cmd.sign'), signMenu, k('Alt+G'))}
    {@render menuBtn('stamp', t('tool.stamp'), stampMenu)}
    <span class="grow"></span>
    {@render menuBtn('clipboard-list', t('fillpanel.formData'), formDataMenu)}
    {@render menuBtn('circle-check', t('tool.finish'), finishMenu)}
  {:else}
    {@render toolBtn('select', 'mouse-pointer-2', t('tool.select'), k('Alt+V'))}
    {@render toolBtn('edit-text', 'text-cursor', t('tool.editText'), k('Alt+E'))}
    {@render toolBtn('add-text', 'type', t('tool.addText'), undefined, t('tool.addTextHint'))}
    {@render toolBtn('whiteout', 'eraser', t('tool.whiteout'), undefined, t('tool.whiteoutHint'))}
    <span class="vsep"></span>
    {@render menuBtn('image', t('tool.image'), imageMenu)}
    {@render cmdBtn('edit.delete', 'trash-2')}
  {/if}
</div>

{#if menu}
  <Menu items={menu.items} anchor={menu} onclose={() => (menu = null)}>
    {#snippet custom(id: string)}
      {@const sig = sigOf(id)}
      {@const def = stampDef(id)}
      {#if sig}
        <div class="sigrow">
          <button
            class="sigprev"
            style="flex:1;min-width:0;padding:2px 8px"
            onclick={() => ((menu = null), void sign.place(m.tools, sig))}
            aria-label={sig.name}
          >
            <img use:png={sig.png} alt={sig.name} style="height:28px;max-width:200px;object-fit:contain" />
          </button>
          <button
            class="ib sigdel"
            onclick={() => ((menu = null), void removeSignature(sig.id))}
            use:tip={`${t('action.delete')} ${sig.name}`}
            aria-label="{t('action.delete')} {sig.name}"><Icon name="x" /></button
          >
        </div>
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
