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
  <div
    class="quick-paste flex h-full flex-col overflow-hidden rounded-panel border border-app-border bg-app-surface"
    @keydown="onKeydown"
  >
    <div v-if="theme.smartis" class="s-search-field m-2 shrink-0">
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
      class="m-2 w-auto shrink-0"
      :class="{ 'sc-input': theme.clay }"
      type="search"
      :placeholder="t('quick.searchPlaceholder')"
      @input="refresh"
    />
    <ul
      v-if="theme.clay"
      class="clay-quick-list sc-list sc-list--interactive min-h-0 flex-1 overflow-y-auto p-1.5"
    >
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
            class="max-h-24 self-start"
          />
        </span>
        <span v-if="clip.isGroup" class="sc-list__trailing">
          <span class="sc-tag">{{ t("main.badge.group") }}</span>
        </span>
      </li>
    </ul>
    <ul
      v-else-if="theme.smartis"
      class="s-list quick-smartis-list m-2 min-h-0 flex-1 overflow-y-auto"
    >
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
          class="max-h-24 self-start"
        />
        <span v-if="clip.isGroup" class="s-list-item__detail">
          {{ t("main.badge.group") }}
        </span>
      </li>
    </ul>
    <ul v-else class="m-0 min-h-0 flex-1 list-none overflow-y-auto p-0">
      <li
        v-for="(clip, index) in clips.items"
        :key="clip.id"
        class="quick-row flex flex-col gap-1 overflow-hidden px-3 py-1.5"
        :class="{ active: index === activeIndex }"
        @mouseenter="activeIndex = index"
        @click="clips.paste(clip.id, false)"
      >
        <div class="flex items-center gap-1.5 overflow-hidden whitespace-nowrap">
          <span
            v-if="clip.isGroup"
            class="rounded-sm bg-app-surface-alt px-1 text-tiny text-app-muted"
          >
            {{ t("main.badge.group") }}
          </span>
          <span class="truncate">{{ previewOf(clip) || t("main.noTextPreview") }}</span>
        </div>
        <!-- 图片只在当前选中项上预览，避免一次拉取整页缩略图 -->
        <ClipThumbnail
          v-if="clip.hasImage && index === activeIndex"
          :id="clip.id"
          class="max-h-24 self-start"
        />
      </li>
    </ul>
    <div v-if="clips.items.length === 0" class="empty-state h-auto p-3">{{ t("quick.empty") }}</div>
    <footer class="quick-hint muted border-t border-app-border px-2.5 py-1 text-meta">
      {{ t("quick.hint") }}
    </footer>
  </div>
</template>

<style scoped>
/* 让 scoped 样式里的 @apply 能读到 main.css 里的 @theme token */
@reference "../styles/main.css";

/* 选中行只换皮肤，行高与内边距来自模板里的工具类 */
.quick-row.active {
  @apply bg-app-accent text-app-accent-text;
}
</style>
