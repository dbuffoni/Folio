<script lang="ts">
  import { aiGates, CHOOSABLE_DOC_TYPES, guessDocType, type DocumentSession } from '@folio/app';
  import type { FormField } from '@folio/ports';
  import { FIELD_TOOLS, isFillable } from '@folio/services';
  import { t } from '#lib/i18n/index.ts';
  import { dep, app, models, track, ui } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';
  import Menu, { type MenuItem } from './Menu.svelte';
  import FieldAuthorPanel from './FieldAuthorPanel.svelte';
  import EditStrip from './EditStrip.svelte';
  import { onMount } from 'svelte';

  /**
   * The Fill & Sign panel, main view: what the document is, the steps from a scan or flat PDF to a filled form,
   * the field list and the form data. Tool details replace it (Inspector) and Back returns here.
   */
  let { session }: { session: DocumentSession } = $props();
  const m = $derived(models(session));
  const v = $derived(track());
  const fields = $derived(dep(v, m.form.fields.filter(isFillable)));
  const filled = $derived(dep(v, fields.filter((f) => f.value !== '' && f.value !== 'Off').length));
  const xfaOnly = $derived(dep(v, m.form.banner.kind === 'xfa' && m.form.banner.count === 0));
  const scanned = $derived(dep(v, m.ocr.available && m.ocr.scannedHere));
  /** What Folio thinks the document is, and what the user chose instead (kept per document while the app runs). */
  const guess = $derived<DocType>(guessDocType({ fieldCount: fields.length, xfaOnly, scanned }));
  let choices = $state<Record<string, DocType>>({ ...CHOSEN });
  let changing = $state(false);
  const sid = $derived(session.id);
  const type = $derived<DocType>(guess === 'xfa' ? 'xfa' : (choices[sid] ?? guess));
  const confirmed = $derived(type === 'xfa' || choices[sid] !== undefined);
  function choose(t: DocType): void {
    choices[sid] = CHOSEN[sid] = t;
    changing = false;
  }
  /** Collapsible sections remember their state; without a choice the one that matters for this document is open. */
  let folded = $state<Record<string, boolean>>(loadFolded());
  const isOpen = (id: string, dflt: boolean): boolean => folded[id] ?? dflt;
  function fold(id: string, dflt: boolean): void {
    folded[id] = !isOpen(id, dflt);
    try {
      localStorage.setItem(FOLD_KEY, JSON.stringify(folded));
    } catch {
      /* storage unavailable: the choice lasts until the app closes */
    }
  }
  const profiles = $derived(dep(v, m.smart.profiles));
  const profileId = $derived(dep(v, m.smart.profile?.id ?? ''));
  onMount(() => void m.smart.loadProfiles());
  const detecting = $derived(dep(v, m.author.detecting));
  const aiAvailable = $derived(dep(v, app.settings.ai.enabled && aiGates(app.settings.ai).vision));
  const ICON: Record<string, string> = {
    text: 'text-cursor-input',
    checkbox: 'square-check',
    radio: 'circle-dot',
    dropdown: 'chevrons-up-down',
    listbox: 'list',
    signature: 'signature',
    button: 'rectangle-horizontal',
  };
  /** A field always has a name: the last part of its qualified name, else its type and number. */
  const nameOf = (f: FormField, i: number): string => f.label?.trim() || f.name.split('.').pop()?.trim() || `${t(`author.type.${f.type}`)} ${i + 1}`;
  const isFilled = (f: FormField): boolean => f.value !== '' && f.value !== 'Off';
  const author = $derived(dep(v, m.author));
  const proposals = $derived(dep(v, author.proposals));
  const accepted = $derived(proposals.filter((p) => p.accepted).length);
  const blocked = $derived(dep(v, author.blocked));
  const details = $derived(dep(v, author.active && author.field !== null));
  /** A form that already has fields is not offered detection again (it only finds what is missing). */
  const showDetect = $derived(type !== 'form' || proposals.length > 0 || detecting);
  const editing = $derived(dep(v, author.active));
  const FIELD_ICON: Record<string, string> = { text: 'text-cursor-input', multiline: 'align-left', checkbox: 'square-check', radio: 'circle-dot', dropdown: 'chevrons-up-down', listbox: 'list', signature: 'signature', button: 'rectangle-horizontal' };
  /** Which of the two detect buttons was pressed, so its icon becomes the busy spinner while it works. */
  let aiDetecting = $state(false);
  async function detect(ai: boolean): Promise<void> {
    aiDetecting = ai;
    await author.detect([session.view.page], ai);
  }
  function goTo(f: FormField): void {
    const w = f.widgets[0];
    if (w) session.goToPage(w.page);
  }
  function pick(f: FormField): void {
    goTo(f);
    author.selectField(f.id);
  }
  function pickProposal(id: string, page: number): void {
    session.goToPage(page);
    author.selectProposal(id);
  }
  /** Inline rename: a field of the document or a candidate. Enter confirms, Esc cancels. */
  let renaming = $state<{ kind: 'field' | 'cand'; id: string } | null>(null);
  let draftName = $state('');
  function startRename(kind: 'field' | 'cand', id: string, current: string): void {
    renaming = { kind, id };
    draftName = current;
  }
  async function commitRename(): Promise<void> {
    const r = renaming;
    renaming = null;
    if (!r) return;
    if (r.kind === 'cand') return author.renameProposal(r.id, draftName);
    const f = fields.find((x) => x.id === r.id);
    if (f && draftName.trim() && draftName.trim() !== f.name.split('.').pop()) {
      author.selectField(r.id);
      await author.rename(draftName);
    }
  }
  function renameKeys(e: KeyboardEvent): void {
    if (e.key === 'Enter') (e.preventDefault(), void commitRename());
    else if (e.key === 'Escape') (e.preventDefault(), e.stopPropagation(), (renaming = null));
  }
  const focusOnMount = (n: HTMLInputElement): void => (n.focus(), n.select());
  async function editField(f: FormField): Promise<void> {
    if (!author.active && !(await author.toggle())) return;
    goTo(f);
    author.selectField(f.id);
  }
  async function removeField(f: FormField): Promise<void> {
    author.selectField(f.id);
    await author.remove();
  }
  let menu = $state<{ x: number; y: number; items: MenuItem[] } | null>(null);
  function openAdd(e: MouseEvent): void {
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    const closeDrawer = (): void => {
      if (window.innerWidth < 1100 && ui.inspectorOpen) ui.toggleInspector();
    };
    menu = {
      x: r.left,
      y: r.bottom + 4,
      items: FIELD_TOOLS.map((ft) => ({
        icon: FIELD_ICON[ft] ?? 'square',
        label: t(`author.tool.${ft}`),
        run: () => void author.armType(ft).then((ok) => ok && closeDrawer()),
      })),
    };
  }
  const candName = (p: { label?: string; type: string }, i: number): string => p.label?.trim() || `${t(`author.type.${p.type}`)} ${i + 1}`;
</script>

{#snippet sec(id: string, dflt: boolean, title: string, extra?: string)}
  <h4 class="sec-t"><button class="sec-h" aria-expanded={isOpen(id, dflt)} aria-controls="sec-{id}" onclick={() => fold(id, dflt)}>
    <Icon name={isOpen(id, dflt) ? 'chevron-down' : 'chevron-right'} size={14} /><span class="grow">{title}</span>{#if extra}<span class="cnt">{extra}</span>{/if}
  </button></h4>
{/snippet}

{#if details}
  <FieldAuthorPanel {session} />
{:else}
<div class="ins-h"><Icon name="pen-line" /><span class="grow">{t('mode.fill')}</span><button class="ib" onclick={() => ui.toggleInspector()} aria-label={t('cmd.toggleInspector')}><Icon name="panel-right-close" /></button></div>
<EditStrip {session} done={false} />

<div class="ins-s tight" data-testid="doctype">
  {#if changing}
    <div role="radiogroup" aria-label={t('fillpanel.guess.pick')} class="kinds">
      <span class="note">{t('fillpanel.guess.pick')}</span>
      {#each CHOOSABLE_DOC_TYPES as k (k)}
        <button class="btn sm" role="radio" aria-checked={type === k} class:primary={type === k} onclick={() => choose(k)}>{t(`fillpanel.type.${k}`)}</button>
      {/each}
    </div>
  {:else}
    <div class="kindrow" role="status"><Icon name={type === 'form' ? 'text-cursor-input' : type === 'scan' ? 'scan-text' : 'file-text'} size={16} />
      <span class="grow"><b>{t(`fillpanel.type.${type}`)}</b>{#if type === 'form'}{' '}· {t('fillpanel.filled', { filled, count: fields.length })}{/if}</span>
      {#if type !== 'xfa'}<button class="link" onclick={() => (changing = true)}>{t('fillpanel.guess.change')}</button>{/if}
    </div>
    {#if !confirmed}
      <p class="note">{t(`fillpanel.type.${type}.hint`)}</p>
      <div class="row wrap"><span class="note grow">{t('fillpanel.guess')}</span><button class="btn sm" onclick={() => choose(type)}><Icon name="check" size={14} />{t('fillpanel.guess.yes')}</button></div>
    {:else if type === 'xfa'}
      <p class="note">{t('fillpanel.type.xfa.hint')}</p>
    {/if}
  {/if}
</div>

{#if type !== 'xfa'}
  <div class="ins-s sec" data-testid="tools">
    {@render sec('tools', !editing, t('fillpanel.tools'))}
    {#if isOpen('tools', !editing)}
    <ul class="tools" id="sec-tools">
      {#if type === 'scan'}
        <li>
          <Icon name="scan-text" size={16} />
          <div class="grow">
            <b>{t('fillpanel.step.ocr')}</b>
            <p class="note">{t('fillpanel.step.ocrHint')}</p>
            <button class="btn sm" onclick={() => ui.openDialog('ocr')}>{t('ocr.bannerAction')}</button>
          </div>
        </li>
      {/if}
      <li>
        <Icon name="sparkles" size={16} />
        <div class="grow">
          <p class="note" style="margin-top:0">{t('fillpanel.step.autofillHint')}</p>
          <div class="afrow">
            <button class="btn sm" data-smartfill-origin="inspector" onclick={() => m.smart.start('inspector')}>{t('banner.autoFill')}</button>
            {#if profiles.length > 0}
              <label class="vh" for="fp-profile">{t('fillpanel.profile')}</label>
              <select id="fp-profile" class="sm" value={profileId} title={t('fillpanel.profile')} onchange={(e) => m.smart.setProfile(e.currentTarget.value)}>
                {#each profiles as p (p.id)}<option value={p.id}>{p.name}</option>{/each}
              </select>
            {/if}
          </div>
        </div>
      </li>
    </ul>
    {/if}
  </div>

  <div class="ins-s sec" style="gap:8px" data-testid="fieldlist">
    {@render sec('fields', true, t('form.fields'), fields.length ? String(fields.length) : undefined)}
    {#if isOpen('fields', true)}
    <div class="row wrap" id="sec-fields">
      <button class="btn sm primary" class:grow={fields.length === 0} disabled={!!blocked} aria-haspopup="menu" onclick={openAdd}><Icon name="plus" />{t('fillpanel.addField')}</button>
      {#if showDetect}<button class="btn sm" disabled={detecting || !!blocked} onclick={() => detect(false)}>{#if detecting && !aiDetecting}<span class="spin"><Icon name="loader-circle" /></span>{:else}<Icon name="scan-line" />{/if}{t('author.detect')}</button>{/if}
      {#if showDetect && aiAvailable}<button class="btn sm" disabled={detecting || !!blocked} onclick={() => detect(true)}>{#if detecting && aiDetecting}<span class="spin"><Icon name="loader-circle" /></span>{:else}<Icon name="sparkles" />{/if}{t('author.detectAi')}</button>{/if}
    </div>
    {#if author.detecting && author.reading}
      <div class="callout" role="status"><Icon name="scan-text" /><span>{author.reading.total > 1 ? t('author.reading', { done: author.reading.done + 1, total: author.reading.total }) : t('author.readingPage')}</span><button class="link" onclick={() => author.cancelReading()}>{t('action.cancel')}</button></div>
    {/if}
    {#if author.notice}
      <div class="callout"><Icon name="info" /><span>{t(`author.notice.${author.notice}`)}</span></div>
    {/if}

    {#if proposals.length}
      <div data-testid="proposals">
        <div class="kv" style="padding-bottom:6px"><span>{t('author.proposals', { count: proposals.length })}</span>
          <button class="link" onclick={() => author.acceptAll(accepted < proposals.length)}>{accepted < proposals.length ? t('author.selectAll') : t('author.selectNone')}</button></div>
        <ul class="fieldlist cands" aria-label={t('author.proposals', { count: proposals.length })}>
          {#each proposals as p, i (p.id)}
            <li class:sel={author.selectedProposal === p.id}>
              <input type="checkbox" checked={p.accepted} aria-label={t('author.accept', { name: candName(p, i) })} onchange={(e) => author.toggleProposal(p.id, e.currentTarget.checked)} />
              {#if renaming?.kind === 'cand' && renaming.id === p.id}
                <input class="rn" type="text" bind:value={draftName} aria-label={t('fillpanel.rename')} placeholder={`${t(`author.type.${p.type}`)} ${i + 1}`} onkeydown={renameKeys} onblur={commitRename} use:focusOnMount />
              {:else}
                <button class="frow" aria-pressed={author.selectedProposal === p.id} onclick={() => pickProposal(p.id, p.page)}>
                  <span class="conf {p.confidence >= 0.85 ? 'h' : p.confidence >= 0.6 ? 'm' : 'l'}"></span>
                  <span class="nm" class:unnamed={!p.label}>{candName(p, i)} · {t(`author.type.${p.type}`)}{p.source === 'ai' ? ' · AI' : ''}</span>
                </button>
                <span class="acts"><button class="ib sm" aria-label={t('fillpanel.renameName', { name: candName(p, i) })} title={t('fillpanel.rename')} onclick={() => startRename('cand', p.id, p.label ?? '')}><Icon name="pencil" size={14} /></button></span>
              {/if}
            </li>
          {/each}
        </ul>
        <div class="row wrap" style="margin-top:8px">
          <button class="btn primary" disabled={accepted === 0} onclick={() => author.createProposals()}>{t('author.createN', { count: accepted })}</button>
          <button class="btn" onclick={() => author.cancelProposals()}>{t('action.cancel')}</button>
        </div>
      </div>
    {/if}

    {#if fields.length > 0}
      <ul class="fieldlist main" aria-label={t('form.fields')}>
        {#each fields as f, i (f.id)}
          <li class:sel={author.selected?.id === f.id}>
            {#if renaming?.kind === 'field' && renaming.id === f.id}
              <input class="rn" type="text" bind:value={draftName} aria-label={t('fillpanel.rename')} onkeydown={renameKeys} onblur={commitRename} use:focusOnMount />
            {:else}
              <button class="frow" aria-pressed={author.selected?.id === f.id} onclick={() => pick(f)} ondblclick={() => startRename('field', f.id, f.name.split('.').pop() ?? '')} use:titleOf={f.label}>
                <Icon name={ICON[f.type] ?? 'square'} size={14} />
                <span class="nm">{nameOf(f, i)}</span>
                <span class="st" class:ok={isFilled(f)}>{isFilled(f) ? t('fillpanel.field.filled') : t('fillpanel.field.empty')}</span>
              </button>
              <span class="acts">
                <button class="ib sm" aria-label={t('fillpanel.renameName', { name: nameOf(f, i) })} title={t('fillpanel.rename')} onclick={() => startRename('field', f.id, f.name.split('.').pop() ?? '')}><Icon name="pencil" size={14} /></button>
                <button class="ib sm" aria-label={t('fillpanel.editName', { name: nameOf(f, i) })} title={t('fillpanel.edit')} disabled={!!blocked} onclick={() => editField(f)}><Icon name="sliders-horizontal" size={14} /></button>
                <button class="ib sm" aria-label={t('fillpanel.deleteName', { name: nameOf(f, i) })} title={t('action.delete')} disabled={!!blocked} onclick={() => removeField(f)}><Icon name="trash-2" size={14} /></button>
              </span>
            {/if}
          </li>
        {/each}
      </ul>
    {:else if proposals.length === 0}
      <p class="note" data-testid="nofields">{t('fillpanel.noFields')}</p>
    {/if}
    {/if}
    {#if editing}
      <div class="row" data-testid="done-editing"><button class="btn sm primary grow" onclick={() => author.toggle()} title={t('fillpanel.editingDoneKey')}><Icon name="check" size={14} />{t('author.fillForm')}</button></div>
    {/if}
  </div>
{:else}
  <div class="ins-s"><p class="note">{t('fillpanel.xfaHint')}</p></div>
{/if}
{#if session.meta.hasSignatures}<div class="ins-s"><div class="callout"><Icon name="triangle-alert" /><span>{t('banner.signed')}</span></div></div>{/if}
{#if menu}<Menu items={menu.items} anchor={menu} onclose={() => (menu = null)} />{/if}
{/if}

<script module lang="ts">
  import type { DocType } from '@folio/app';
  /** The type each document was confirmed or changed to; lasts while the app runs. */
  const CHOSEN: Record<string, DocType> = {};
  const FOLD_KEY = 'folio.panel.sections';
  function loadFolded(): Record<string, boolean> {
    try {
      return JSON.parse(localStorage.getItem(FOLD_KEY) ?? '{}') as Record<string, boolean>;
    } catch {
      return {};
    }
  }
  /** Native tooltip with the field's own hint when it has one. */
  function titleOf(node: HTMLElement, text?: string): void {
    if (text) node.title = text;
  }
</script>
