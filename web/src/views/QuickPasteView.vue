<script setup lang="ts">
import { nextTick, onMounted, onUnmounted, ref } from "vue";

import { ipc } from "../ipc/commands";
import type { ClipSummary } from "../ipc/types";
import { useClipsStore } from "../stores/clips";

const clips = useClipsStore();
const searchInput = ref<HTMLInputElement | null>(null);
const activeIndex = ref(0);

function currentList(): ClipSummary[] {
  return clips.items;
}

function clampIndex(): void {
  const count = currentList().length;
  activeIndex.value = count === 0 ? 0 : Math.min(activeIndex.value, count - 1);
}

async function refresh(): Promise<void> {
  await clips.refresh();
  clampIndex();
}

async function move(delta: number): Promise<void> {
  const count = currentList().length;
  if (count === 0) {
    return;
  }
  activeIndex.value = (activeIndex.value + delta + count) % count;
  const active = currentList()[activeIndex.value];
  if (active) {
    await clips.select(active.id);
  }
}

async function pasteActive(plainText: boolean): Promise<void> {
  const active = currentList()[activeIndex.value];
  if (!active) {
    return;
  }
  await clips.paste(active.id, plainText);
  await ipc.hideQuickPaste();
}

async function onKeydown(event: KeyboardEvent): Promise<void> {
  switch (event.key) {
    case "ArrowDown":
      event.preventDefault();
      await move(1);
      break;
    case "ArrowUp":
      event.preventDefault();
      await move(-1);
      break;
    case "Enter":
      event.preventDefault();
      await pasteActive(event.ctrlKey || event.shiftKey);
      break;
    case "Escape":
      event.preventDefault();
      await ipc.hideQuickPaste();
      break;
    default:
      break;
  }
}

onMounted(async () => {
  await refresh();
  await nextTick();
  searchInput.value?.focus();
  window.addEventListener("focus", refresh);
});

onUnmounted(() => {
  window.removeEventListener("focus", refresh);
});

function previewOf(clip: ClipSummary): string {
  const line = (clip.text || clip.quickPasteText).split(/\r?\n/, 1)[0] ?? "";
  return line.length > 120 ? `${line.slice(0, 120)}…` : line;
}
</script>

<template>
  <div class="quick-paste" @keydown="onKeydown">
    <input
      ref="searchInput"
      v-model="clips.query"
      class="quick-search"
      type="search"
      placeholder="搜索并回车粘贴"
      @input="refresh"
    />
    <ul class="quick-list">
      <li
        v-for="(clip, index) in clips.items"
        :key="clip.id"
        :class="{ active: index === activeIndex }"
        @mouseenter="activeIndex = index"
        @click="clips.paste(clip.id, false)"
      >
        <span v-if="clip.isGroup" class="badge">分组</span>
        <span class="text">{{ previewOf(clip) || "（无文本预览）" }}</span>
      </li>
    </ul>
    <div v-if="clips.items.length === 0" class="empty-state small">没有匹配的记录</div>
    <footer class="quick-hint muted">↑↓ 选择 · Enter 粘贴 · Ctrl+Enter 纯文本 · Esc 关闭</footer>
  </div>
</template>

<style scoped>
.quick-paste {
  display: flex;
  flex-direction: column;
  height: 100%;
  background: var(--color-surface);
  border: 1px solid var(--color-border);
  border-radius: var(--radius-md);
  overflow: hidden;
}

.quick-search {
  margin: 8px;
}

.quick-list {
  flex: 1;
  margin: 0;
  padding: 0;
  list-style: none;
  overflow-y: auto;
}

.quick-list li {
  display: flex;
  align-items: center;
  gap: 6px;
  padding: 5px 10px;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.quick-list li.active {
  background: var(--color-accent);
  color: var(--color-accent-contrast);
}

.badge {
  font-size: 11px;
  padding: 0 4px;
  border-radius: var(--radius-sm);
  background: var(--color-surface-alt);
  color: var(--color-text-muted);
}

.text {
  overflow: hidden;
  text-overflow: ellipsis;
}

.quick-hint {
  padding: 4px 10px;
  border-top: 1px solid var(--color-border);
  font-size: 12px;
}

.empty-state.small {
  padding: 12px;
  height: auto;
}
</style>
