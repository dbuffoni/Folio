<script lang="ts">
  import type { Snippet } from 'svelte';
  import Icon from './Icon.svelte';

  /** A side panel with nothing in it yet: what it is for, and the next step as a button (card 200). */
  let {
    icon,
    title,
    text,
    action,
    onaction,
    children,
  }: { icon: string; title: string; text: string; action?: string; onaction?: () => void; children?: Snippet } = $props();
</script>

<div class="empty" role="status">
  <span class="ei" aria-hidden="true"><Icon name={icon} /></span>
  <b>{title}</b>
  <p class="note">{text}</p>
  {#if action && onaction}<button class="btn sm primary" onclick={onaction}>{action}</button>{/if}
  {@render children?.()}
</div>
