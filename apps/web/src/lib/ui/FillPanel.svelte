<script lang="ts">
  import { aiGates, type DocumentSession } from '@folio/app';
  import type { FormField } from '@folio/ports';
  import { isFillable } from '@folio/services';
  import { t } from '#lib/i18n/index.ts';
  import { dep, app, models, track, ui } from '#lib/state.svelte.ts';
  import Icon from './Icon.svelte';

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
  const type = $derived<'form' | 'xfa' | 'scan' | 'flat'>(
    xfaOnly ? 'xfa' : fields.length > 0 ? 'form' : scanned ? 'scan' : 'flat',
  );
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
  async function detect(ai: boolean): Promise<void> {
    if (!m.author.active && !(await m.author.toggle())) return;
    await m.author.detect([session.view.page], ai);
  }
  function goTo(f: FormField): void {
    const w = f.widgets[0];
    if (w) session.goToPage(w.page);
  }
  const step = (done: boolean, current: boolean): string => (done ? 'done' : current ? 'cur' : 'todo');
  const detectDone = $derived(fields.length > 0);
  const ocrDone = $derived(type !== 'scan');
</script>

<div class="ins-h"><Icon name="pen-line" /><span class="grow">{t('mode.fill')}</span><button class="ib" onclick={() => ui.toggleInspector()} aria-label={t('cmd.toggleInspector')}><Icon name="panel-right-close" /></button></div>

<div class="ins-s" data-testid="doctype">
  <h4>{t('fillpanel.type')}</h4>
  <div class="callout info" role="status"><Icon name={type === 'form' ? 'text-cursor-input' : type === 'scan' ? 'scan-text' : 'file-text'} />
    <span>
      <b>{t(`fillpanel.type.${type}`)}</b>
      {#if type === 'form'}· {t('fillpanel.filled', { filled, count: fields.length })}{/if}
      <br />{t(`fillpanel.type.${type}.hint`)}
    </span>
  </div>
</div>

{#if type !== 'xfa'}
  <div class="ins-s" data-testid="journey">
    <h4>{t('fillpanel.steps')}</h4>
    <ol class="steps">
      {#if type === 'scan' || type === 'flat'}
        {#if type === 'scan'}
        <li class={step(ocrDone, true)}>
          <span class="n">{ocrDone ? '✓' : '1'}</span>
          <div class="grow">
            <b>{t('fillpanel.step.ocr')}</b>
            {#if !ocrDone}
              <p class="note">{t('fillpanel.step.ocrHint')}</p>
              <button class="btn sm primary" onclick={() => ui.openDialog('ocr')}><Icon name="scan-text" />{t('ocr.bannerAction')}</button>
            {/if}
          </div>
        </li>
        {/if}
        <li class={step(detectDone, type === 'flat')}>
          <span class="n">{detectDone ? '✓' : type === 'scan' ? '2' : '1'}</span>
          <div class="grow">
            <b>{t('fillpanel.step.detect')}</b>
            {#if !detectDone}
              <p class="note">{t('fillpanel.step.detectHint')}</p>
              <div class="row">
                <button class="btn sm primary" disabled={detecting} onclick={() => detect(false)}><Icon name="scan-line" />{t('author.detect')}</button>
                {#if aiAvailable}<button class="btn sm" disabled={detecting} onclick={() => detect(true)}><Icon name="sparkles" />{t('author.detectAi')}</button>{/if}
              </div>
              <button class="link" onclick={() => m.author.toggle()}>{t('fillpanel.drawByHand')}</button>
            {/if}
          </div>
        </li>
      {/if}
      <li class={step(false, fields.length > 0)}>
        <span class="n">{type === 'form' ? '1' : type === 'scan' ? '3' : '2'}</span>
        <div class="grow">
          <b>{t('fillpanel.step.autofill')}</b>
          <p class="note">{t('fillpanel.step.autofillHint')}</p>
          <button class="btn sm primary" data-smartfill-origin="inspector" onclick={() => m.smart.start('inspector')}><Icon name="sparkles" />{t('banner.autoFill')}</button>
        </div>
      </li>
      <li class="todo">
        <span class="n">{type === 'form' ? '2' : type === 'scan' ? '4' : '3'}</span>
        <div class="grow"><b>{t('fillpanel.step.finish')}</b><p class="note">{t('fillpanel.step.finishHint')}</p></div>
      </li>
    </ol>
  </div>
{:else}
  <div class="ins-s"><p class="note">{t('fillpanel.xfaHint')}</p></div>
{/if}

{#if fields.length > 0}
  <div class="ins-s" style="gap:0" data-testid="fieldlist">
    <div class="kv" style="padding-bottom:6px"><h4 style="margin:0">{t('form.fields')}</h4>
      <button class="btn sm" onclick={() => m.author.toggle()}><Icon name="pencil-ruler" />{t('fillpanel.editFields')}</button></div>
    <ul class="fieldlist" aria-label={t('form.fields')}>
      {#each fields as f, i (f.id)}
        <li>
          <button class="frow" onclick={() => goTo(f)} use:titleOf={f.label}>
            <Icon name={ICON[f.type] ?? 'square'} size={14} />
            <span class="nm">{nameOf(f, i)}</span>
            <span class="st" class:ok={isFilled(f)}>{isFilled(f) ? t('fillpanel.field.filled') : t('fillpanel.field.empty')}</span>
          </button>
        </li>
      {/each}
    </ul>
  </div>
  <div class="ins-s" data-testid="formdata">
    <h4>{t('fillpanel.formData')}</h4>
    <div class="row"><button class="btn sm" onclick={() => m.form.exportJson()}>{t('form.export')}</button><button class="btn sm" onclick={() => m.form.importJson()}>{t('form.import')}</button></div>
    <button class="btn sm danger" onclick={() => m.form.reset()}>{t('form.reset')}</button>
  </div>
{/if}
{#if session.meta.hasSignatures}<div class="ins-s"><div class="callout"><Icon name="triangle-alert" /><span>{t('banner.signed')}</span></div></div>{/if}

<script module lang="ts">
  /** Native tooltip with the field's own hint when it has one. */
  function titleOf(node: HTMLElement, text?: string): void {
    if (text) node.title = text;
  }
</script>
