<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref } from "vue";

import { t } from "../i18n";
import { onClipsChanged, ipc } from "../ipc/commands";
import type { ClipSummary, SearchMode } from "../ipc/types";
import AppButton from "../components/AppButton.vue";
import AppCheckbox from "../components/AppCheckbox.vue";
import AppSelect from "../components/AppSelect.vue";
import ClipThumbnail from "../components/ClipThumbnail.vue";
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
  <div class="main-view">
    <header class="toolbar">
      <div v-if="theme.smartis" class="s-search-field search">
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
        class="search"
        :class="{ 'sc-input': theme.clay }"
        type="search"
        :placeholder="t('main.searchPlaceholder')"
        @input="onQueryChanged"
      />
      <AppSelect
        :class="{ 'mode-select': theme.clay, 'smartis-mode': theme.smartis }"
        :model-value="clips.mode"
        :options="modes"
        :aria-label="t('main.searchPlaceholder')"
        @select="onModeSelected"
      />
      <AppCheckbox
        :checked="clips.caseSensitive"
        :label="t('main.caseSensitive')"
        @change="onCaseSensitiveChanged"
      />
      <AppButton small @click="reload">{{ t("common.refresh") }}</AppButton>
      <AppButton small variant="primary" @click="showSettings = true">
        {{ t("common.settings") }}
      </AppButton>
    </header>

    <div v-if="startupWarning" class="error-banner">{{ startupWarning }}</div>

    <div class="body">
      <aside v-if="theme.clay" class="groups panel">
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
      <aside v-else-if="theme.smartis" class="groups panel">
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
      <aside v-else class="groups panel">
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

      <section class="list panel" @keydown.esc="searchInput?.focus()">
        <div v-if="clips.error" class="error-banner">{{ clips.error }}</div>
        <div v-if="clips.loading" class="muted loading">{{ t("common.loading") }}</div>
        <ul v-else-if="theme.clay" class="clay-clip-list sc-list sc-list--interactive">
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
              :title="clip.pinned ? t('main.pin.on') : t('main.pin.off')"
            >
              {{ clip.pinned ? "★" : "☆" }}
            </span>
          </li>
        </ul>
        <ul v-else-if="theme.smartis" class="s-list smartis-clips">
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
              :title="clip.pinned ? t('main.pin.on') : t('main.pin.off')"
            >
              {{ clip.pinned ? "★" : "☆" }}
            </span>
          </li>
        </ul>
        <ul v-else class="clip-list">
          <li
            v-for="clip in clips.items"
            :key="clip.id"
            :class="{ active: clip.id === clips.selectedId, pinned: clip.pinned }"
            tabindex="0"
            @click="clips.select(clip.id)"
            @keydown="onListKeydown($event, clip)"
          >
            <div class="clip-head">
              <span class="pin" :title="clip.pinned ? t('main.pin.on') : t('main.pin.off')">
                {{ clip.pinned ? "★" : "☆" }}
              </span>
              <span class="muted">{{ dateText(clip.date) }}</span>
              <span v-if="clip.isGroup" class="badge">{{ t("main.badge.group") }}</span>
            </div>
            <div class="clip-text">{{ firstLine(clip.text) || (clip.hasImage ? "" : t("main.noTextPreview")) }}</div>
          </li>
        </ul>
        <div v-if="!clips.loading && clips.items.length === 0" class="empty-state">
          <div>{{ t("main.empty.title") }}</div>
          <div class="muted">{{ t("main.empty.hint") }}</div>
        </div>
      </section>

      <section class="preview panel">
        <template v-if="clips.detail">
          <div
            class="preview-actions"
            :class="{ 'preview-actions--wrap': theme.clay || theme.smartis }"
          >
            <AppButton small variant="primary" @click="clips.paste(clips.detail.id, false)">
              {{ t("main.preview.paste") }}
            </AppButton>
            <AppButton small @click="clips.paste(clips.detail.id, true)">
              {{ t("main.preview.pastePlain") }}
            </AppButton>
            <AppButton small @click="clips.copy(clips.detail.id)">
              {{ t("main.preview.copy") }}
            </AppButton>
            <AppButton small @click="clips.togglePinned(clips.detail)">
              {{ t("main.preview.togglePin") }}
            </AppButton>
            <AppButton small variant="danger" @click="clips.remove(clips.detail.id)">
              {{ t("common.delete") }}
            </AppButton>
          </div>
          <div class="clip-text preview-text">{{ previewText }}</div>
          <ClipThumbnail
            v-if="clips.detail.hasImage"
            :id="clips.detail.id"
            class="preview-image"
          />
          <div class="formats">
            <div class="muted">{{ t("main.preview.formats", { count: formatSummary.length }) }}</div>
            <ul>
              <li v-for="format in formatSummary" :key="format.name">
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
.main-view {
  display: flex;
  flex-direction: column;
  height: 100%;
}

.toolbar {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 8px 10px;
  border-bottom: 1px solid var(--color-border);
  background: var(--color-surface);
}

.search {
  flex: 1;
  width: auto;
  min-width: 160px;
}

.mode-select {
  flex: 0 0 auto;
  width: 132px;
}

/* smartis：官方 s-* 组件的布局适配 */
.smartis-mode {
  flex: 0 0 auto;
  width: 132px;
}

.smartis-groups {
  gap: 0;
}

.smartis-clips {
  overflow-y: auto;
}

.body {
  flex: 1;
  display: grid;
  grid-template-columns: 180px minmax(240px, 1fr) minmax(260px, 1.1fr);
  gap: 10px;
  padding: 10px;
  min-height: 0;
}

.groups {
  display: flex;
  flex-direction: column;
  gap: 2px;
  padding: 6px;
  overflow-y: auto;
}

.group-item {
  text-align: left;
  background: transparent;
  border-color: transparent;
  padding: 6px 8px;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.group-item.active {
  background: var(--color-surface-alt);
  border-color: var(--color-accent);
}

.list {
  display: flex;
  flex-direction: column;
  min-height: 0;
  overflow: hidden;
  position: relative;
}

.loading {
  padding: 12px;
}

.clip-list {
  margin: 0;
  padding: 0;
  list-style: none;
  overflow-y: auto;
}

.clip-list li {
  padding: 6px 10px;
  border-bottom: 1px solid var(--color-border);
  cursor: default;
}

/* SoftClay：官方 sc-list 自己带行影与间距，只补滚动与外层留白 */
.clay-clip-list {
  padding: 6px;
  overflow-y: auto;
}

.clip-list li:nth-child(even) {
  background: var(--color-surface-alt);
}

.clip-list li.active {
  background: var(--color-accent);
  color: var(--color-accent-contrast);
}

.clip-list li.active .muted {
  color: inherit;
  opacity: 0.85;
}

.clip-list li.pinned .pin {
  color: var(--color-accent);
}

.clip-head {
  display: flex;
  align-items: center;
  gap: 8px;
  font-size: 12px;
}

.badge {
  background: var(--color-surface-alt);
  border-radius: var(--radius-sm);
  padding: 0 4px;
}

.clip-text {
  margin-top: 2px;
  max-height: 3.6em;
  overflow: hidden;
}

.preview-image {
  max-height: 240px;
  margin: 0 auto;
}

.preview {
  display: flex;
  flex-direction: column;
  gap: 10px;
  padding: 10px;
  min-height: 0;
  overflow: hidden;
}

.preview-actions {
  display: flex;
  flex-wrap: nowrap;
  gap: 6px;
  overflow-x: auto;
}

.preview-actions button {
  white-space: nowrap;
}

/* 官方按钮比原来的裸按钮宽，放不下时换行而不是横向截断 */
.preview-actions--wrap {
  flex-wrap: wrap;
  overflow-x: visible;
  row-gap: 6px;
}

.preview-text {
  flex: 1;
  overflow: auto;
  font-family: var(--font-mono);
  white-space: pre-wrap;
  word-break: break-word;
  user-select: text;
}

.formats ul {
  margin: 4px 0 0;
  padding: 0;
  list-style: none;
  max-height: 120px;
  overflow-y: auto;
}

.formats li {
  display: flex;
  justify-content: space-between;
  gap: 12px;
  font-size: 12px;
}

.error-banner {
  margin: 8px;
  padding: 6px 8px;
  border-radius: var(--radius-sm);
  background: color-mix(in srgb, var(--color-danger) 12%, transparent);
  color: var(--color-danger);
}
</style>
