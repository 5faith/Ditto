<script setup lang="ts">
import { computed, onMounted, ref } from "vue";

import { useSettingsStore } from "../stores/settings";
import { useStatusStore } from "../stores/status";

const emit = defineEmits<{ (event: "close"): void }>();

const settings = useSettingsStore();
const status = useStatusStore();

type TabId = "general" | "quickpaste" | "capture" | "appearance" | "sync" | "diagnostics";

const activeTab = ref<TabId>("general");

const tabs: Array<{ id: TabId; label: string }> = [
  { id: "general", label: "常规" },
  { id: "quickpaste", label: "快速粘贴" },
  { id: "capture", label: "采集" },
  { id: "appearance", label: "外观" },
  { id: "sync", label: "同步" },
  { id: "diagnostics", label: "诊断" },
];

const themes = ["Classic", "System"];
const languages = computed(() => ["English", "简体中文"]);

onMounted(async () => {
  await Promise.all([settings.load(), status.refresh()]);
});

async function save(): Promise<void> {
  await settings.save();
  await status.refresh();
}
</script>

<template>
  <div class="overlay" role="dialog" aria-modal="true" aria-label="设置">
    <div class="dialog panel">
      <header class="dialog-header">
        <nav class="tabs">
          <button
            v-for="tab in tabs"
            :key="tab.id"
            :class="{ active: activeTab === tab.id }"
            @click="activeTab = tab.id"
          >
            {{ tab.label }}
          </button>
        </nav>
        <button class="close" aria-label="关闭" @click="emit('close')">✕</button>
      </header>

      <div class="dialog-body">
        <div v-if="settings.error" class="error-banner">{{ settings.error }}</div>

        <section v-if="activeTab === 'general'" class="form">
          <label class="row">
            <span>登录时自动启动</span>
            <input
              v-model="settings.form.autoStart"
              type="checkbox"
              @change="settings.markDirty('autoStart')"
            />
          </label>
          <label class="row">
            <span>最大记录数（0 表示不限）</span>
            <input
              v-model.number="settings.form.maxClips"
              type="number"
              min="0"
              @input="settings.markDirty('maxClips')"
            />
          </label>
          <label class="row">
            <span>最大占用空间 MB（0 表示不限）</span>
            <input
              v-model.number="settings.form.maxTotalMb"
              type="number"
              min="0"
              @input="settings.markDirty('maxTotalMb')"
            />
          </label>
          <label class="row">
            <span>复制缓冲区数量</span>
            <input
              v-model.number="settings.form.copyBufferCount"
              type="number"
              min="1"
              max="9"
              @input="settings.markDirty('copyBufferCount')"
            />
          </label>
        </section>

        <section v-else-if="activeTab === 'quickpaste'" class="form">
          <label class="row">
            <span>呼出热键</span>
            <input
              v-model="settings.form.quickPasteHotkey"
              type="text"
              placeholder="Ctrl+`"
              @input="settings.markDirty('quickPasteHotkey')"
            />
          </label>
          <label class="row">
            <span>选中后自动粘贴到前台应用</span>
            <input
              v-model="settings.form.autoPaste"
              type="checkbox"
              @change="settings.markDirty('autoPaste')"
            />
          </label>
          <p class="muted hint">
            热键格式与旧版配置一致，例如 Ctrl+`、Ctrl+Shift+V。
            {{ status.isSupported("hotkey") ? "" : "当前平台不支持全局热键：" + status.note("hotkey") }}
          </p>
        </section>

        <section v-else-if="activeTab === 'capture'" class="form">
          <label class="row">
            <span>忽略的格式（逗号分隔）</span>
            <input
              v-model="settings.form.ignoredFormats"
              type="text"
              @input="settings.markDirty('ignoredFormats')"
            />
          </label>
          <label class="row">
            <span>忽略的应用（逗号分隔）</span>
            <input
              v-model="settings.form.ignoredApps"
              type="text"
              @input="settings.markDirty('ignoredApps')"
            />
          </label>
          <label class="row">
            <span>单条最大采集 MB（0 表示不限）</span>
            <input
              v-model.number="settings.form.maxCaptureMb"
              type="number"
              min="0"
              @input="settings.markDirty('maxCaptureMb')"
            />
          </label>
        </section>

        <section v-else-if="activeTab === 'appearance'" class="form">
          <label class="row">
            <span>主题</span>
            <select v-model="settings.form.theme" @change="settings.markDirty('theme')">
              <option v-for="theme in themes" :key="theme" :value="theme">{{ theme }}</option>
            </select>
          </label>
          <label class="row">
            <span>语言</span>
            <select v-model="settings.form.language" @change="settings.markDirty('language')">
              <option v-for="language in languages" :key="language" :value="language">
                {{ language }}
              </option>
            </select>
          </label>
        </section>

        <section v-else-if="activeTab === 'sync'" class="form">
          <label class="row">
            <span>启用局域网同步（首期未实现，仅保留配置）</span>
            <input
              v-model="settings.form.syncEnabled"
              type="checkbox"
              @change="settings.markDirty('syncEnabled')"
            />
          </label>
          <label class="row">
            <span>端口</span>
            <input
              v-model.number="settings.form.syncPort"
              type="number"
              min="1"
              max="65535"
              @input="settings.markDirty('syncPort')"
            />
          </label>
        </section>

        <section v-else class="diagnostics">
          <h3>平台能力</h3>
          <ul>
            <li v-for="capability in status.capabilities" :key="capability.name">
              <strong>{{ capability.name }}</strong>
              <span :class="capability.supported ? 'ok' : 'bad'">
                {{ capability.supported ? "可用" : "不可用" }}
              </span>
              <span class="muted">{{ capability.note }}</span>
            </li>
          </ul>
          <h3>数据库统计</h3>
          <ul v-if="status.stats">
            <li>记录数：{{ status.stats.clipCount }}</li>
            <li>分组数：{{ status.stats.groupCount }}</li>
            <li>格式数据：{{ status.stats.formatBytes }} 字节</li>
            <li>复制缓冲区条目：{{ status.stats.copyBufferEntryCount }}</li>
          </ul>
          <p v-else class="muted">尚未读取</p>
        </section>
      </div>

      <footer class="dialog-footer">
        <span class="muted">
          {{ settings.isDirty ? "有未保存的修改" : "配置已同步到 RDitto.ini" }}
        </span>
        <span class="spacer" />
        <button @click="emit('close')">关闭</button>
        <button class="primary" :disabled="settings.saving || !settings.isDirty" @click="save">
          保存
        </button>
      </footer>
    </div>
  </div>
</template>

<style scoped>
.overlay {
  position: fixed;
  inset: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  background: rgba(12, 16, 22, 0.45);
  z-index: 20;
}

.dialog {
  display: flex;
  flex-direction: column;
  width: min(760px, 92vw);
  height: min(560px, 88vh);
  overflow: hidden;
}

.dialog-header {
  display: flex;
  align-items: center;
  border-bottom: 1px solid var(--color-border);
}

.tabs {
  display: flex;
  flex: 1;
  gap: 2px;
  padding: 6px;
}

.tabs button {
  background: transparent;
  border-color: transparent;
}

.tabs button.active {
  background: var(--color-surface-alt);
  border-color: var(--color-accent);
}

.close {
  margin: 6px;
  background: transparent;
  border-color: transparent;
}

.dialog-body {
  flex: 1;
  overflow-y: auto;
  padding: 14px 16px;
}

.form {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.row {
  display: grid;
  grid-template-columns: 1fr 220px;
  align-items: center;
  gap: 10px;
}

.hint {
  margin: 0;
  font-size: 12px;
}

.diagnostics h3 {
  margin: 10px 0 6px;
  font-size: 13px;
}

.diagnostics ul {
  margin: 0;
  padding-left: 18px;
  display: flex;
  flex-direction: column;
  gap: 4px;
}

.ok {
  color: var(--color-accent);
  margin: 0 6px;
}

.bad {
  color: var(--color-danger);
  margin: 0 6px;
}

.dialog-footer {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 8px 12px;
  border-top: 1px solid var(--color-border);
  background: var(--color-surface-alt);
}

.spacer {
  flex: 1;
}

.error-banner {
  margin-bottom: 10px;
  padding: 6px 8px;
  border-radius: var(--radius-sm);
  background: color-mix(in srgb, var(--color-danger) 12%, transparent);
  color: var(--color-danger);
}
</style>
