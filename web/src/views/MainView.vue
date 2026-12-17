<script setup lang="ts">
import { Star } from "@lucide/vue";
import { computed, onMounted, onUnmounted, ref } from "vue";

import { t } from "../i18n";
import { onClipsChanged, ipc } from "../ipc/commands";
import type { ClipSummary, SearchMode } from "../ipc/types";
import AppButton from "../components/AppButton.vue";
import AppCheckbox from "../components/AppCheckbox.vue";
import AppSelect from "../components/AppSelect.vue";
import { useClipsStore } from "../stores/clips";
import { useStatusStore } from "../stores/status";
import { useThemeStore } from "../stores/theme";
import SettingsView from "./SettingsView.vue";

const clips = useClipsStore();
const status = useStatusStore();
const theme = useThemeStore();

const showSettings = ref(false);
const searchInput = ref<HTMLInputElement | null>(null);
const startupWarning = ref<string | null>(null);
let unlisten: (() => void) | null = null;

const modes = computed<Array<{ value: SearchMode; label: string }>>(() => [
  { value: "plain", label: t("main.mode.plain") },
  { value: "wildcard", label: t("main.mode.wildcard") },
  { value: "regex", label: t("main.mode.regex") },
]);

const previewText = computed(() => {
  const detail = clips.detail;
  if (!detail) {
    return "";
  }
  return detail.text || detail.quickPasteText;
});

const formatSummary = computed(() => {
  const detail = clips.detail;
  if (!detail) {
    return [];
  }
  return detail.formats.map((format) => ({
    name: format.name,
    size: format.data.length,
  }));
});

onMounted(async () => {
  await Promise.all([clips.refresh(), clips.refreshGroups(), status.refresh()]);
  try {
    startupWarning.value = (await ipc.startupStatus()).warning;
  } catch (cause) {
    startupWarning.value = String((cause as { message?: string })?.message ?? cause);
  }
  unlisten = await onClipsChanged(() => {
    void clips.refresh();
    void clips.refreshGroups();
    void status.refresh();
  });
  searchInput.value?.focus();
});

onUnmounted(() => {
  unlisten?.();
});

function dateText(epochMs: number): string {
  if (!epochMs) {
    return "";
  }
  return new Date(epochMs).toLocaleString();
}

function sizeText(bytes: number): string {
  if (bytes < 1024) {
    return `${bytes} B`;
  }
  if (bytes < 1024 * 1024) {
    return `${(bytes / 1024).toFixed(1)} KB`;
  }
  return `${(bytes / (1024 * 1024)).toFixed(1)} MB`;
}

function firstLine(text: string): string {
  const line = text.split(/\r?\n/, 1)[0] ?? "";
  return line.length > 160 ? `${line.slice(0, 160)}…` : line;
}

async function onQueryChanged(): Promise<void> {
  await clips.refresh();
}

async function onModeSelected(value: string): Promise<void> {
  clips.mode = value as SearchMode;
  await onQueryChanged();
}

async function onCaseSensitiveChanged(value: boolean): Promise<void> {
  clips.caseSensitive = value;
  await onQueryChanged();
}

async function onListKeydown(event: KeyboardEvent, clip: ClipSummary): Promise<void> {
  if (event.key === "Enter") {
    event.preventDefault();
    await clips.paste(clip.id, false);
  } else if (event.key === "Delete") {
    event.preventDefault();
    await clips.remove(clip.id);
  }
}

async function reload(): Promise<void> {
  await Promise.all([clips.refresh(), clips.refreshGroups(), status.refresh()]);
}

async function backToRoot(): Promise<void> {
  await clips.enterGroup(-1);
}
</script>

<template>
  <div class="flex h-full flex-col">
    <header class="toolbar flex items-center gap-2 border-b border-app-border bg-app-surface px-2.5 py-2">
      <div v-if="theme.smartis" class="s-search-field min-w-40 flex-1">
        <input
          ref="searchInput"
          v-model="clips.query"
          type="search"
          :placeholder="t('main.searchPlaceholder')"
          @input="onQueryChanged"
        />
      </div>
      <input
        v-else
        ref="searchInput"
        v-model="clips.query"
        class="min-w-40 flex-1"
        :class="{ 'sc-input': theme.clay }"
        type="search"
        :placeholder="t('main.searchPlaceholder')"
        @input="onQueryChanged"
      />
      <div class="w-[132px] shrink-0">
        <AppSelect
          :model-value="clips.mode"
          :options="modes"
          :aria-label="t('main.searchPlaceholder')"
          @select="onModeSelected"
        />
      </div>
      <AppCheckbox
        :checked="clips.caseSensitive"
        :label="t('main.caseSensitive')"
        @change="onCaseSensitiveChanged"
      />
      <AppButton @click="reload">{{ t("common.refresh") }}</AppButton>
      <AppButton variant="primary" @click="showSettings = true">
        {{ t("common.settings") }}
      </AppButton>
    </header>

    <div
      v-if="startupWarning"
      class="error-banner mx-2.5 mt-2.5 rounded-sm bg-app-danger/10 px-2 py-1.5 text-app-danger"
    >
      {{ startupWarning }}
    </div>

    <div class="grid min-h-0 flex-1 grid-cols-[180px_minmax(240px,1fr)_minmax(260px,1.1fr)] gap-2.5 p-2.5">
      <aside v-if="theme.clay" class="groups panel flex flex-col gap-0.5 overflow-y-auto p-1.5">
        <ul class="sc-list sc-list--interactive">
          <li
            class="sc-list__item"
            :aria-current="clips.parentId === -1 ? 'true' : undefined"
            @click="backToRoot"
          >
            <span class="sc-list__main">
              <span class="sc-list__title">{{ t("main.groups.all") }}</span>
            </span>
          </li>
          <li
            v-for="group in clips.groups.filter((item) => item.isGroup)"
            :key="group.id"
            class="sc-list__item"
            :aria-current="clips.parentId === group.id ? 'true' : undefined"
            @click="clips.enterGroup(group.id)"
          >
            <span class="sc-list__main">
              <span class="sc-list__title">{{ group.text }}</span>
            </span>
          </li>
        </ul>
      </aside>
      <aside
        v-else-if="theme.smartis"
        class="groups panel flex flex-col gap-0 overflow-y-auto p-1.5"
      >
        <div class="s-list smartis-groups">
          <div
            class="s-list-item"
            :aria-selected="clips.parentId === -1"
            data-pressable
            @click="backToRoot"
          >
            <span class="s-list-item__text">
              <span class="s-list-item__title">{{ t("main.groups.all") }}</span>
            </span>
          </div>
          <div
            v-for="group in clips.groups.filter((item) => item.isGroup)"
            :key="group.id"
            class="s-list-item"
            :aria-selected="clips.parentId === group.id"
            data-pressable
            @click="clips.enterGroup(group.id)"
          >
            <span class="s-list-item__text">
              <span class="s-list-item__title">{{ group.text }}</span>
            </span>
          </div>
        </div>
      </aside>
      <aside v-else class="groups panel flex flex-col gap-0.5 overflow-y-auto p-1.5">
        <button class="group-item" :class="{ active: clips.parentId === -1 }" @click="backToRoot">
          {{ t("main.groups.all") }}
        </button>
        <button
          v-for="group in clips.groups.filter((item) => item.isGroup)"
          :key="group.id"
          class="group-item"
          :class="{ active: clips.parentId === group.id }"
          @click="clips.enterGroup(group.id)"
        >
          {{ group.text }}
        </button>
      </aside>

      <section class="list panel relative flex min-h-0 flex-col overflow-hidden" @keydown.esc="searchInput?.focus()">
        <div
          v-if="clips.error"
          class="error-banner mx-2.5 mt-2.5 rounded-sm bg-app-danger/10 px-2 py-1.5 text-app-danger"
        >
          {{ clips.error }}
        </div>
        <div v-if="clips.loading" class="muted p-3">{{ t("common.loading") }}</div>
        <ul v-else-if="theme.clay" class="clay-clip-list sc-list sc-list--interactive overflow-y-auto p-1.5">
          <li
            v-for="clip in clips.items"
            :key="clip.id"
            class="sc-list__item"
            :aria-current="clip.id === clips.selectedId ? 'true' : undefined"
            tabindex="0"
            @click="clips.select(clip.id)"
            @keydown="onListKeydown($event, clip)"
          >
            <span class="sc-list__main">
              <span class="sc-list__title">
                {{ firstLine(clip.text) || (clip.hasImage ? "" : t("main.noTextPreview")) }}
              </span>
              <span class="sc-list__desc">
                {{ dateText(clip.date) }}
                <template v-if="clip.isGroup"> · {{ t("main.badge.group") }}</template>
              </span>
            </span>
            <span
              class="sc-list__meta"
              :class="{ 'text-app-accent': clip.pinned }"
              :title="clip.pinned ? t('main.pin.on') : t('main.pin.off')"
            >
              <Star :size="14" :fill="clip.pinned ? 'currentColor' : 'none'" />
            </span>
          </li>
        </ul>
        <ul v-else-if="theme.smartis" class="s-list smartis-clips overflow-y-auto">
          <li
            v-for="clip in clips.items"
            :key="clip.id"
            class="s-list-item"
            :aria-selected="clip.id === clips.selectedId"
            data-pressable
            tabindex="0"
            @click="clips.select(clip.id)"
            @keydown="onListKeydown($event, clip)"
          >
            <span class="s-list-item__text">
              <span class="s-list-item__title">
                {{ firstLine(clip.text) || (clip.hasImage ? "" : t("main.noTextPreview")) }}
              </span>
              <span class="s-list-item__subtitle">
                {{ dateText(clip.date) }}
                <template v-if="clip.isGroup"> · {{ t("main.badge.group") }}</template>
              </span>
            </span>
            <span
              class="s-list-item__detail"
              :class="{ 'text-app-accent': clip.pinned }"
              :title="clip.pinned ? t('main.pin.on') : t('main.pin.off')"
            >
              <Star :size="14" :fill="clip.pinned ? 'currentColor' : 'none'" />
            </span>
          </li>
        </ul>
        <ul v-else class="clip-list m-0 list-none overflow-y-auto p-0">
          <li
            v-for="clip in clips.items"
            :key="clip.id"
            class="clip-row"
            :class="{ active: clip.id === clips.selectedId, pinned: clip.pinned }"
            tabindex="0"
            @click="clips.select(clip.id)"
            @keydown="onListKeydown($event, clip)"
          >
            <div class="clip-head flex items-center gap-2 text-meta">
              <span class="pin flex items-center" :title="clip.pinned ? t('main.pin.on') : t('main.pin.off')">
                <Star :size="13" :fill="clip.pinned ? 'currentColor' : 'none'" />
              </span>
              <span class="muted">{{ dateText(clip.date) }}</span>
              <span v-if="clip.isGroup" class="badge rounded-sm bg-app-surface-alt px-1">
                {{ t("main.badge.group") }}
              </span>
            </div>
            <div class="clip-text mt-0.5 line-clamp-3">
              {{ firstLine(clip.text) || (clip.hasImage ? "" : t("main.noTextPreview")) }}
            </div>
          </li>
        </ul>
        <div v-if="!clips.loading && clips.items.length === 0" class="empty-state">
          <div>{{ t("main.empty.title") }}</div>
          <div class="muted">{{ t("main.empty.hint") }}</div>
        </div>
      </section>

      <section class="preview panel flex min-h-0 flex-col gap-2.5 overflow-hidden p-2.5">
        <template v-if="clips.detail">
          <div class="preview-actions flex flex-nowrap gap-1.5 overflow-x-auto">
            <AppButton small dense variant="primary" @click="clips.paste(clips.detail.id, false)">
              {{ t("main.preview.paste") }}
            </AppButton>
            <AppButton small dense @click="clips.paste(clips.detail.id, true)">
              {{ t("main.preview.pastePlain") }}
            </AppButton>
            <AppButton small dense @click="clips.copy(clips.detail.id)">
              {{ t("main.preview.copy") }}
            </AppButton>
            <AppButton small dense @click="clips.togglePinned(clips.detail)">
              {{ t("main.preview.togglePin") }}
            </AppButton>
            <AppButton small dense variant="danger" @click="clips.remove(clips.detail.id)">
              {{ t("common.delete") }}
            </AppButton>
          </div>
          <div class="clip-text preview-text flex-1 overflow-auto rounded-ctl p-2.5 font-mono">
            {{ previewText }}
          </div>
          <div>
            <div class="muted">{{ t("main.preview.formats", { count: formatSummary.length }) }}</div>
            <ul class="mt-1 max-h-[120px] list-none overflow-y-auto p-0">
              <li
                v-for="format in formatSummary"
                :key="format.name"
                class="flex justify-between gap-3 text-meta"
              >
                <span>{{ format.name }}</span>
                <span class="muted">{{ sizeText(format.size) }}</span>
              </li>
            </ul>
          </div>
        </template>
        <div v-else class="empty-state">
          <div>{{ t("main.preview.empty") }}</div>
        </div>
      </section>
    </div>

    <footer class="status-bar">
      <span v-if="status.stats">
        {{
          t("main.status.summary", {
            clips: status.stats.clipCount,
            groups: status.stats.groupCount,
            size: sizeText(status.stats.formatBytes),
          })
        }}
      </span>
      <span class="muted">
        {{
          t("main.status.clipboard", {
            state: status.isSupported("clipboard") ? t("common.available") : t("common.unavailable"),
          })
        }}
      </span>
      <span v-if="status.note('clipboard')" class="muted">{{ status.note("clipboard") }}</span>
    </footer>

    <SettingsView v-if="showSettings" @close="showSettings = false" />
  </div>
</template>

<style scoped>
/* 让 scoped 样式里的 @apply 能读到 main.css 里的 @theme token */
@reference "../styles/main.css";

/* 状态类无法用工具类表达（父级状态 + 子元素），这里用 @apply 保持同一套刻度 */

.group-item {
  @apply truncate border-transparent bg-transparent text-left;
}

.group-item.active {
  @apply border-app-accent bg-app-surface-alt;
}

.clip-row {
  @apply min-h-row border-b border-app-border px-3 py-1.5;
}

.clip-row:nth-child(even) {
  @apply bg-app-surface-alt;
}

.clip-row.active {
  @apply bg-app-accent text-app-accent-text;
}

.clip-row.active .muted {
  @apply text-inherit opacity-85;
}

.clip-row.pinned .pin {
  @apply text-app-accent;
}

.preview-actions button {
  @apply whitespace-nowrap;
}
</style>
