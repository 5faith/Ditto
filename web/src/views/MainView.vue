<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref } from "vue";

import { onClipsChanged, ipc } from "../ipc/commands";
import type { ClipSummary, SearchMode } from "../ipc/types";
import { useClipsStore } from "../stores/clips";
import { useStatusStore } from "../stores/status";
import SettingsView from "./SettingsView.vue";

const clips = useClipsStore();
const status = useStatusStore();

const showSettings = ref(false);
const searchInput = ref<HTMLInputElement | null>(null);
const startupWarning = ref<string | null>(null);
let unlisten: (() => void) | null = null;

const modes: Array<{ value: SearchMode; label: string }> = [
  { value: "plain", label: "普通" },
  { value: "wildcard", label: "通配符" },
  { value: "regex", label: "正则" },
];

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
      <input
        ref="searchInput"
        v-model="clips.query"
        class="search"
        type="search"
        placeholder="搜索剪贴板历史（Ctrl+F）"
        @input="onQueryChanged"
      />
      <select v-model="clips.mode" @change="onQueryChanged">
        <option v-for="mode in modes" :key="mode.value" :value="mode.value">
          {{ mode.label }}
        </option>
      </select>
      <label class="checkbox">
        <input v-model="clips.caseSensitive" type="checkbox" @change="onQueryChanged" />
        区分大小写
      </label>
      <label class="checkbox">
        <input
          :checked="status.monitoring"
          type="checkbox"
          @change="status.setMonitoring(($event.target as HTMLInputElement).checked)"
        />
        采集
      </label>
      <button @click="reload">刷新</button>
      <button class="primary" @click="showSettings = true">设置</button>
    </header>

    <div v-if="startupWarning" class="error-banner">{{ startupWarning }}</div>

    <div class="body">
      <aside class="groups panel">        <button class="group-item" :class="{ active: clips.parentId === -1 }" @click="backToRoot">
          全部记录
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
        <div v-if="clips.loading" class="muted loading">加载中…</div>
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
              <span class="pin" :title="clip.pinned ? '已置顶' : '未置顶'">
                {{ clip.pinned ? "★" : "☆" }}
              </span>
              <span class="muted">{{ dateText(clip.date) }}</span>
              <span v-if="clip.isGroup" class="badge">分组</span>
            </div>
            <div class="clip-text">{{ firstLine(clip.text) || "（无文本预览）" }}</div>
          </li>
        </ul>
        <div v-if="!clips.loading && clips.items.length === 0" class="empty-state">
          <div>暂无记录</div>
          <div class="muted">复制任意内容后会自动出现在这里</div>
        </div>
      </section>

      <section class="preview panel">
        <template v-if="clips.detail">
          <div class="preview-actions">
            <button class="primary" @click="clips.paste(clips.detail.id, false)">粘贴</button>
            <button @click="clips.paste(clips.detail.id, true)">纯文本粘贴</button>
            <button @click="clips.copy(clips.detail.id)">复制到剪贴板</button>
            <button @click="clips.togglePinned(clips.detail)">置顶切换</button>
            <button class="danger" @click="clips.remove(clips.detail.id)">删除</button>
          </div>
          <div class="clip-text preview-text">{{ previewText }}</div>
          <div class="formats">
            <div class="muted">格式（{{ formatSummary.length }}）</div>
            <ul>
              <li v-for="format in formatSummary" :key="format.name">
                <span>{{ format.name }}</span>
                <span class="muted">{{ sizeText(format.size) }}</span>
              </li>
            </ul>
          </div>
        </template>
        <div v-else class="empty-state">
          <div>选择一条记录查看详情</div>
        </div>
      </section>
    </div>

    <footer class="status-bar">
      <span v-if="status.stats">
        {{ status.stats.clipCount }} 条记录 / {{ status.stats.groupCount }} 个分组 /
        {{ sizeText(status.stats.formatBytes) }}
      </span>
      <span class="muted">
        剪贴板能力：{{ status.isSupported("clipboard") ? "可用" : "不可用" }}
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
  min-width: 160px;
}

.checkbox {
  display: flex;
  align-items: center;
  gap: 4px;
  color: var(--color-text-muted);
  white-space: nowrap;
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

.clip-list li.active {
  background: var(--color-surface-alt);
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
  flex-wrap: wrap;
  gap: 6px;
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
