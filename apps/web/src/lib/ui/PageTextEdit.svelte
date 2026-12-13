<script lang="ts">
  import type { Rect } from '@folio/ports';
  import type { InlineEdit, ToolController, Typing, EditNotice } from '@folio/app';
  import type { EditableLine } from '@folio/services';
  import { untrack } from 'svelte';
  import { t, tm } from '#lib/i18n/index.ts';
  import Icon from './Icon.svelte';
  import { colorToHex } from './raster.ts';
  import { tip } from './tip.ts';

  /** Text-editing overlays of one page: hover badge, inline line editor, font notice and typed text (FR-EDT-01…08, FR-ANN-03). */
  let {
    tools,
    tool,
    zoom,
    vr,
    hover,
    edit,
    notice,
    typing,
    lines,
  }: {
    tools: ToolController;
    tool: string;
    zoom: number;
    vr: (r: Rect) => Rect;
    hover: NonNullable<ToolController['hoverLine']>['line'] | null;
    edit: InlineEdit | null;
    notice: EditNotice | null;
    typing: Typing | null;
    lines: EditableLine[];
  } = $props();

  let editValue = $state('');
  let typed = $state('');
  $effect(() => {
    const e = edit;
    untrack(() => {
      if (!e) return;
      editValue = e.text;
      tools.rememberEditSize(e.line.fontSize);
    });
  });
  $effect(() => {
    const ty = typing;
    typed = untrack(() => ty?.editing?.contents ?? '');
  });
  function focusAt(node: HTMLInputElement, caret: number) {
    node.focus();
    node.setSelectionRange(caret, caret);
  }
  function autofocus(node: HTMLElement) {
    node.focus();
  }
  const fontCss = (name: string): string =>
    /Times|Serif|Georgia|Roman/i.test(name) && !/Sans/i.test(name)
      ? '"Liberation Serif","Times New Roman",serif'
      : /Courier|Mono/i.test(name)
        ? '"Liberation Mono","Courier New",monospace'
        : '"Liberation Sans",Arial,Helvetica,sans-serif';
  // fixed: text typed over a white cover is dark in both themes, like the page under it.
  const COVER_INK = '#111';
</script>

{#if tool === 'edit-text' && !edit}
  {#if hover}
    {@const r = vr(hover.line.rect)}
    <div
      class="lineh"
      class:blocked={!!hover.blocked}
      style="left:{r.x}px;top:{r.y}px;width:{r.width}px;height:{r.height}px"
    ></div>
    <div
      class="fl fbadge"
      style="left:{r.x}px;top:{Math.max(
        0,
        r.y - 28,
      )}px;background:var(--color-surface);color:var(--color-fg-2);border-color:var(--color-border);pointer-events:none"
    >
      <Icon name={hover.blocked ? 'lock' : 'type'} /><span
        >{hover.blocked
          ? tm(hover.blocked)
          : `${hover.fontName} ${Math.round(hover.fontSize * 10) / 10} pt`}</span
      >
    </div>
  {/if}
{/if}
{#if edit}
  {@const r = vr(edit.line.line.rect)}
  <input
    class="inl"
    type="text"
    aria-label={t('tool.editText')}
    style="left:{r.x}px;top:{r.y}px;width:{Math.max(
      r.width + 40,
      editValue.length * edit.line.fontSize * zoom * 0.6,
    )}px;height:{r.height}px;font-size:{edit.line.fontSize *
      zoom}px;line-height:{r.height}px;font-family:{fontCss(edit.line.fontName)};font-weight:{/bold/i.test(
      edit.line.fontName,
    )
      ? 700
      : 400}"
    bind:value={editValue}
    use:focusAt={edit.caret}
    onkeydown={(e) => {
      e.stopPropagation();
      if (e.key === 'Enter') void tools.commitInlineEdit(editValue);
      else if (e.key === 'Escape') tools.cancel();
    }}
    onblur={() => tools.inlineEdit && void tools.commitInlineEdit(editValue)}
  />
  <div
    class="fl fbadge"
    style="left:{r.x}px;top:{Math.max(
      0,
      r.y - 30,
    )}px;background:var(--color-surface);color:var(--color-fg-2);border-color:var(--color-border)"
  >
    <Icon name="type" /><span>{edit.badge.text}</span>
  </div>
{/if}
{#if notice}
  {@const r = vr(
    notice.rect ??
      lines.find((l) => l.text === notice.result.text)?.line.rect ?? {
        x: 40,
        y: 40,
        width: 10,
        height: 10,
      },
  )}
  <div class="fl fbadge" role="status" style="left:{Math.max(4, r.x)}px;top:{Math.max(0, r.y - 30)}px">
    <Icon name="triangle-alert" /><span
      >{notice.kind === 'substituted'
        ? `${notice.result.font.kind === 'substituted' ? notice.result.font.from : ''} → ${notice.result.font.kind === 'substituted' ? notice.result.font.to : ''}`
        : tm(notice.message)}</span
    >
    {#if notice.kind === 'substituted'}<button class="link" use:tip={t('edit.fontSubstitutedWhy')}
        >{t('action.why')}</button
      >{/if}
    {#if notice.kind === 'overflow' && notice.result.shrinkFactor}<button
        class="link"
        onclick={() => tools.shrinkToFit()}>{t('edit.shrink')}</button
      >{/if}
    <button class="link" onclick={() => ((tools.notice = null), tools.changed.emit())}
      >{notice.kind === 'overflow' ? t('edit.keep') : t('action.dismiss')}</button
    >
  </div>
{/if}
{#if typing}
  {@const r = vr(typing.rect)}
  <textarea
    class="typing"
    aria-label={t('ui.typeHere')}
    placeholder={t('ui.typeHere')}
    style="left:{r.x}px;top:{r.y}px;width:{Math.max(
      r.width,
      120,
    )}px;min-height:{r.height}px;font-size:{typing.fontSize * zoom}px;font-family:{fontCss(
      tools.options.fontFamily === 'serif' ? 'Serif' : tools.options.fontFamily === 'mono' ? 'Mono' : '',
    )};color:{typing.kind === 'cover' ? COVER_INK : colorToHex(tools.options.textColor)}"
    rows={typing.kind === 'cover' ? 1 : 2}
    bind:value={typed}
    use:autofocus
    onkeydown={(e) => {
      e.stopPropagation();
      if (e.key === 'Escape') tools.cancel();
      else if (e.key === 'Tab' && typing.kind === 'cover') {
        e.preventDefault();
        void tools.advanceTyping(typed, e.shiftKey ? -1 : 1);
      } else if (e.key === 'Enter' && (typing.kind !== 'textbox' || e.ctrlKey || e.metaKey))
        (e.preventDefault(), void tools.commitTyping(typed));
    }}
    onblur={() => tools.typing && void tools.commitTyping(typed)}></textarea>
{/if}
