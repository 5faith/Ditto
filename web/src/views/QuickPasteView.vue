<script setup lang="ts">
import { nextTick, onMounted, onUnmounted, ref } from "vue";

import { syncLanguageFromSettings, t } from "../i18n";
import { ipc } from "../ipc/commands";
import type { ClipSummary } from "../ipc/types";
import ClipThumbnail from "../components/ClipThumbnail.vue";
import { useClipsStore } from "../stores/clips";
import { useThemeStore } from "../stores/theme";

const clips = useClipsStore();
const theme = useThemeStore();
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

async function onWindowShown(): Promise<void> {
  await refresh();
  // 主题/语言可能在主窗口被改过，呼出时按 INI 重新应用一次。
  await theme.syncFromSettings();
  await syncLanguageFromSettings();
}

onMounted(async () => {
  await refresh();
  await nextTick();
  searchInput.value?.focus();
  window.addEventListener("focus", onWindowShown);
});

onUnmounted(() => {
  window.removeEventListener("focus", onWindowShown);
});

function previewOf(clip: ClipSummary): string {
  const line = (clip.text || clip.quickPasteText).split(/\r?\n/, 1)[0] ?? "";
  return line.length > 120 ? `${line.slice(0, 120)}…` : line;
}
</script>

<template>
  <div class="quick-paste" @keydown="onKeydown">
    <div v-if="theme.smartis" class="s-search-field quick-search">
      <input
        ref="searchInput"
        v-model="clips.query"
        type="search"
        :placeholder="t('quick.searchPlaceholder')"
        @input="refresh"
      />
    </div>
    <input
      v-else
      ref="searchInput"
      v-model="clips.query"
      class="quick-search"
      :class="{ 'sc-input': theme.clay }"
      type="search"
      :placeholder="t('quick.searchPlaceholder')"
      @input="refresh"
    />
    <ul v-if="theme.clay" class="clay-quick-list sc-list sc-list--interactive">
      <li
        v-for="(clip, index) in clips.items"
        :key="clip.id"
        class="sc-list__item"
        :aria-current="index === activeIndex ? 'true' : undefined"
        @mouseenter="activeIndex = index"
        @click="clips.paste(clip.id, false)"
      >
        <span class="sc-list__main">
          <span class="sc-list__title">{{ previewOf(clip) || t("main.noTextPreview") }}</span>
          <!-- 图片只在当前选中项上预览，避免一次拉取整页缩略图 -->
          <ClipThumbnail
            v-if="clip.hasImage && index === activeIndex"
            :id="clip.id"
            class="quick-thumb"
          />
        </span>
        <span v-if="clip.isGroup" class="sc-list__trailing">
          <span class="sc-tag">{{ t("main.badge.group") }}</span>
        </span>
      </li>
    </ul>
    <ul v-else-if="theme.smartis" class="s-list quick-smartis-list">
      <li
        v-for="(clip, index) in clips.items"
        :key="clip.id"
        class="s-list-item"
        :aria-selected="index === activeIndex"
        data-pressable
        @mouseenter="activeIndex = index"
        @click="clips.paste(clip.id, false)"
      >
        <span class="s-list-item__text">
          <span class="s-list-item__title">{{ previewOf(clip) || t("main.noTextPreview") }}</span>
        </span>
        <!-- 图片只在当前选中项上预览，避免一次拉取整页缩略图 -->
        <ClipThumbnail
          v-if="clip.hasImage && index === activeIndex"
          :id="clip.id"
          class="quick-thumb"
        />
        <span v-if="clip.isGroup" class="s-list-item__detail">
          {{ t("main.badge.group") }}
        </span>
      </li>
    </ul>
    <ul v-else class="quick-list">
      <li
        v-for="(clip, index) in clips.items"
        :key="clip.id"
        :class="{ active: index === activeIndex }"
        @mouseenter="activeIndex = index"
        @click="clips.paste(clip.id, false)"
      >
        <div class="row">
          <span v-if="clip.isGroup" class="badge">{{ t("main.badge.group") }}</span>
          <span class="text">{{ previewOf(clip) || t("main.noTextPreview") }}</span>
        </div>
        <!-- 图片只在当前选中项上预览，避免一次拉取整页缩略图 -->
        <ClipThumbnail
          v-if="clip.hasImage && index === activeIndex"
          :id="clip.id"
          class="quick-thumb"
        />
      </li>
    </ul>
    <div v-if="clips.items.length === 0" class="empty-state small">{{ t("quick.empty") }}</div>
    <footer class="quick-hint muted">{{ t("quick.hint") }}</footer>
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
  flex: none;
  margin: 8px;
  width: auto;
}

.clay-quick-list {
  flex: 1;
  min-height: 0;
  padding: 6px;
  overflow-y: auto;
}

.quick-smartis-list {
  flex: 1;
  min-height: 0;
  margin: 8px;
  overflow-y: auto;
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
  flex-direction: column;
  gap: 4px;
  padding: 5px 10px;
  overflow: hidden;
}

.quick-list li .row {
  display: flex;
  align-items: center;
  gap: 6px;
  white-space: nowrap;
  overflow: hidden;
}

.quick-thumb {
  max-height: 96px;
  align-self: flex-start;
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
