<script setup lang="ts">
import { computed, onMounted, ref } from "vue";

import { applyLanguage, languages, locale, t } from "../i18n";
import { ipc } from "../ipc/commands";
import type { SyncResult, SyncStatus, UpdateInfo } from "../ipc/types";
import { useSettingsStore } from "../stores/settings";
import { useStatusStore } from "../stores/status";
import { useThemeStore } from "../stores/theme";

const emit = defineEmits<{ (event: "close"): void }>();

const settings = useSettingsStore();
const status = useStatusStore();
const theme = useThemeStore();

type TabId = "general" | "quickpaste" | "capture" | "appearance" | "sync" | "diagnostics";

const activeTab = ref<TabId>("general");

/** Tab labels are translated through `settings.tab.<id>`. */
const tabs: TabId[] = ["general", "quickpaste", "capture", "appearance", "sync", "diagnostics"];

const themes = computed(() => theme.available);

onMounted(async () => {
  await Promise.all([
    settings.load(),
    status.refresh(),
    theme.refreshAvailable(),
    refreshSync(),
    refreshDataDir(),
  ]);
});

/** 数据目录（默认与 RDitto.exe 同目录），可通过系统对话框改到别处。 */
const dataDir = ref("");

async function refreshDataDir(): Promise<void> {
  try {
    dataDir.value = (await ipc.startupStatus()).dataDir;
  } catch {
    // 读不到时留空，不影响其它设置。
  }
}

async function chooseDataDir(): Promise<void> {
  try {
    const picked = await ipc.pickDataDir();
    if (picked) {
      settings.form.dataDir = picked;
      settings.markDirty("dataDir");
    }
  } catch (error) {
    settings.error = messageOf(error);
  }
}

/** 开关按钮（开/关）代替复选框。 */
type ToggleKey = "autoStart" | "autoPaste" | "syncEnabled" | "autoSync";

function toggle(key: ToggleKey): void {
  settings.form[key] = !settings.form[key];
  settings.markDirty(key);
}

/** 「自动记录剪贴板」是运行时开关，立即生效，不写入 RDitto.ini。 */
function toggleMonitoring(): void {
  void status.setMonitoring(!status.monitoring);
}

/** Theme changes apply immediately; persisting still happens on 保存. */
async function onThemeChanged(): Promise<void> {
  settings.markDirty("theme");
  await theme.apply(settings.form.theme);
}

async function onLanguageChanged(): Promise<void> {
  settings.markDirty("language");
  await applyLanguage(settings.form.language);
}

async function save(): Promise<void> {
  await settings.save();
  await Promise.all([status.refresh(), refreshSync()]);
}

/**
 * LAN sync: 服务端跟随 `Sync/Enabled`，心跳拉取跟随 `Sync/AutoEnabled` / `Peer` /
 * `Interval`，都要保存后才生效，所以写盘后统一刷新状态。
 */
const syncStatus = ref<SyncStatus | null>(null);
const syncRunning = ref(false);
const syncResult = ref<SyncResult | null>(null);
const syncError = ref<string | null>(null);

const lastSyncText = computed(() => {
  const lastSync = syncStatus.value?.lastSync ?? 0;
  if (!lastSync) {
    return t("settings.syncNever");
  }
  return t("settings.syncLast", {
    time: new Date(lastSync).toLocaleTimeString(locale.value),
  });
});

async function refreshSync(): Promise<void> {
  try {
    syncStatus.value = await ipc.syncStatus();
  } catch {
    // 状态查询失败不影响设置页其它内容。
  }
}

async function runSync(): Promise<void> {
  syncRunning.value = true;
  syncResult.value = null;
  syncError.value = null;
  try {
    syncResult.value = await ipc.syncNow(settings.form.syncPeer);
    await Promise.all([status.refresh(), refreshSync()]);
  } catch (error) {
    syncError.value = messageOf(error);
  } finally {
    syncRunning.value = false;
  }
}

type UpdateState = "idle" | "checking" | "latest" | "available" | "installing";
const updateInfo = ref<UpdateInfo | null>(null);
const updateState = ref<UpdateState>("idle");
const updateError = ref<string | null>(null);

function messageOf(error: unknown): string {
  if (typeof error === "object" && error !== null && "message" in error) {
    return String((error as { message: unknown }).message);
  }
  return String(error);
}

async function checkUpdate(): Promise<void> {
  updateState.value = "checking";
  updateError.value = null;
  try {
    updateInfo.value = await ipc.checkForUpdate();
    updateState.value = updateInfo.value ? "available" : "latest";
  } catch (error) {
    updateState.value = "idle";
    updateError.value = messageOf(error);
  }
}

async function installUpdate(): Promise<void> {
  updateState.value = "installing";
  updateError.value = null;
  try {
    // The Rust side restarts the app once the installer finished.
    await ipc.installUpdate();
  } catch (error) {
    updateState.value = updateInfo.value ? "available" : "idle";
    updateError.value = messageOf(error);
  }
}

/**
 * Hotkey recording. The global shortcut has to be released first, otherwise
 * pressing the current combination would open the quick paste window instead
 * of reaching this dialog.
 */
const recordingHotkey = ref(false);

const MODIFIER_KEYS = ["Control", "Alt", "Shift", "Meta"];

async function startHotkeyRecording(): Promise<void> {
  recordingHotkey.value = true;
  await ipc.suspendHotkeys();
}

async function stopHotkeyRecording(): Promise<void> {
  if (!recordingHotkey.value) {
    return;
  }
  recordingHotkey.value = false;
  await ipc.resumeHotkeys();
}

function keyName(event: KeyboardEvent): string | null {
  if (MODIFIER_KEYS.includes(event.key)) {
    return null;
  }
  if (event.key === " ") {
    return "Space";
  }
  if (/^[a-zA-Z]$/.test(event.key)) {
    return event.key.toUpperCase();
  }
  if (/^F\d{1,2}$/.test(event.key)) {
    return event.key.toUpperCase();
  }
  return event.key;
}

async function onHotkeyKeydown(event: KeyboardEvent): Promise<void> {
  if (!recordingHotkey.value) {
    return;
  }
  event.preventDefault();
  event.stopPropagation();
  if (event.key === "Escape") {
    await stopHotkeyRecording();
    return;
  }
  const key = keyName(event);
  if (!key) {
    return; // 只按下了修饰键，继续等主键
  }
  const modifiers: string[] = [];
  if (event.ctrlKey) modifiers.push("Ctrl");
  if (event.altKey) modifiers.push("Alt");
  if (event.shiftKey) modifiers.push("Shift");
  if (event.metaKey) modifiers.push("Meta");
  settings.form.quickPasteHotkey = [...modifiers, key].join("+");
  settings.markDirty("quickPasteHotkey");
  await stopHotkeyRecording();
}
</script>

<template>
  <div class="overlay" role="dialog" aria-modal="true" :aria-label="t('common.settings')">
    <div class="dialog panel">
      <header class="dialog-header">
        <nav class="tabs">
          <button
            v-for="tab in tabs"
            :key="tab"
            :class="{ active: activeTab === tab }"
            @click="activeTab = tab"
          >
            {{ t(`settings.tab.${tab}`) }}
          </button>
        </nav>
        <button class="close" :aria-label="t('common.close')" @click="emit('close')">✕</button>
      </header>

      <div class="dialog-body">
        <div v-if="settings.error" class="error-banner">{{ settings.error }}</div>

        <section v-if="activeTab === 'general'" class="form">
          <div class="row">
            <span>{{ t("settings.recordClipboard") }}</span>
            <button
              type="button"
              class="switch"
              :class="{ on: status.monitoring }"
              role="switch"
              :aria-checked="status.monitoring"
              @click="toggleMonitoring"
            >
              <span class="track"><span class="knob" /></span>
              <span class="switch-label">
                {{ status.monitoring ? t("common.on") : t("common.off") }}
              </span>
            </button>
          </div>
          <p class="muted hint">{{ t("settings.recordClipboardHint") }}</p>
          <div class="row">
            <span>{{ t("settings.autoStart") }}</span>
            <button
              type="button"
              class="switch"
              :class="{ on: settings.form.autoStart }"
              role="switch"
              :aria-checked="settings.form.autoStart"
              @click="toggle('autoStart')"
            >
              <span class="track"><span class="knob" /></span>
              <span class="switch-label">
                {{ settings.form.autoStart ? t("common.on") : t("common.off") }}
              </span>
            </button>
          </div>
          <label class="row">
            <span>{{ t("settings.maxClips") }}</span>
            <input
              v-model.number="settings.form.maxClips"
              type="number"
              min="1"
              @input="settings.markDirty('maxClips')"
            />
          </label>
          <div class="row">
            <span>{{ t("settings.dataDir") }}</span>
            <div class="path-picker">
              <input
                :value="settings.form.dataDir || dataDir"
                type="text"
                readonly
                :title="settings.form.dataDir || dataDir"
              />
              <button type="button" @click="chooseDataDir">{{ t("settings.browse") }}</button>
            </div>
          </div>
          <p class="muted hint">{{ t("settings.dataDirHint") }}</p>
          <p
            v-if="settings.form.dataDir && settings.form.dataDir !== dataDir"
            class="muted hint"
          >
            {{ t("settings.dataDirRestart") }}
          </p>
        </section>

        <section v-else-if="activeTab === 'quickpaste'" class="form">
          <div class="row">
            <span>{{ t("settings.hotkey") }}</span>
            <button
              class="hotkey"
              :class="{ recording: recordingHotkey }"
              @click="startHotkeyRecording"
              @keydown="onHotkeyKeydown"
              @blur="stopHotkeyRecording"
            >
              {{ recordingHotkey ? t("settings.hotkeyRecording") : settings.form.quickPasteHotkey }}
            </button>
          </div>
          <label class="row">
            <span>{{ t("settings.copyBufferCount") }}</span>
            <input
              v-model.number="settings.form.copyBufferCount"
              type="number"
              min="1"
              max="9"
              @input="settings.markDirty('copyBufferCount')"
            />
          </label>
          <div class="row">
            <span>{{ t("settings.autoPaste") }}</span>
            <button
              type="button"
              class="switch"
              :class="{ on: settings.form.autoPaste }"
              role="switch"
              :aria-checked="settings.form.autoPaste"
              @click="toggle('autoPaste')"
            >
              <span class="track"><span class="knob" /></span>
              <span class="switch-label">
                {{ settings.form.autoPaste ? t("common.on") : t("common.off") }}
              </span>
            </button>
          </div>
          <p class="muted hint">
            {{ t("settings.hotkeyHint") }}
            {{
              status.isSupported("hotkey")
                ? ""
                : t("settings.hotkeyUnsupported", { note: status.note("hotkey") })
            }}
          </p>
        </section>

        <section v-else-if="activeTab === 'capture'" class="form">
          <label class="row">
            <span>{{ t("settings.ignoredFormats") }}</span>
            <input
              v-model="settings.form.ignoredFormats"
              type="text"
              @input="settings.markDirty('ignoredFormats')"
            />
          </label>
          <label class="row">
            <span>{{ t("settings.ignoredApps") }}</span>
            <input
              v-model="settings.form.ignoredApps"
              type="text"
              @input="settings.markDirty('ignoredApps')"
            />
          </label>
          <label class="row">
            <span>{{ t("settings.maxCaptureMb") }}</span>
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
            <span>{{ t("settings.theme") }}</span>
            <select v-model="settings.form.theme" @change="onThemeChanged">
              <option v-for="item in themes" :key="item.name" :value="item.name">
                {{ t(`settings.theme.${item.name}`, undefined, item.label) }}
              </option>
            </select>
          </label>
          <label class="row">
            <span>{{ t("settings.language") }}</span>
            <select v-model="settings.form.language" @change="onLanguageChanged">
              <option v-for="language in languages" :key="language.name" :value="language.name">
                {{ language.label }}
              </option>
            </select>
          </label>
        </section>

        <section v-else-if="activeTab === 'sync'" class="form">
          <div class="row">
            <span>{{ t("settings.syncEnabled") }}</span>
            <button
              type="button"
              class="switch"
              :class="{ on: settings.form.syncEnabled }"
              role="switch"
              :aria-checked="settings.form.syncEnabled"
              @click="toggle('syncEnabled')"
            >
              <span class="track"><span class="knob" /></span>
              <span class="switch-label">
                {{ settings.form.syncEnabled ? t("common.on") : t("common.off") }}
              </span>
            </button>
          </div>
          <label class="row">
            <span>{{ t("settings.port") }}</span>
            <input
              v-model.number="settings.form.syncPort"
              type="number"
              min="1"
              max="65535"
              @input="settings.markDirty('syncPort')"
            />
          </label>

          <h3>{{ t("settings.syncServer") }}</h3>
          <p class="muted hint">
            {{
              syncStatus?.running
                ? t("settings.syncRunning", { port: syncStatus.port })
                : t("settings.syncStopped")
            }}
          </p>
          <p v-if="syncStatus?.running" class="muted hint">
            {{ t("settings.syncAddressHint", { address: syncStatus.addresses.join(" / ") }) }}
          </p>
          <p v-if="syncStatus?.error" class="hint bad">{{ syncStatus.error }}</p>

          <h3>{{ t("settings.syncClient") }}</h3>
          <div class="row">
            <span>{{ t("settings.syncAuto") }}</span>
            <button
              type="button"
              class="switch"
              :class="{ on: settings.form.autoSync }"
              role="switch"
              :aria-checked="settings.form.autoSync"
              @click="toggle('autoSync')"
            >
              <span class="track"><span class="knob" /></span>
              <span class="switch-label">
                {{ settings.form.autoSync ? t("common.on") : t("common.off") }}
              </span>
            </button>
          </div>
          <label class="row">
            <span>{{ t("settings.syncPeer") }}</span>
            <input
              v-model="settings.form.syncPeer"
              type="text"
              :placeholder="t('settings.syncPeerPlaceholder')"
              @input="settings.markDirty('syncPeer')"
            />
          </label>
          <label class="row">
            <span>{{ t("settings.syncInterval") }}</span>
            <input
              v-model.number="settings.form.syncInterval"
              type="number"
              min="1"
              max="60"
              @input="settings.markDirty('syncInterval')"
            />
          </label>
          <p class="muted hint">{{ t("settings.syncAutoHint") }}</p>
          <p class="muted hint">{{ lastSyncText }}</p>

          <div class="update">
            <button :disabled="syncRunning || !settings.form.syncPeer.trim()" @click="runSync">
              {{ syncRunning ? t("settings.syncing") : t("settings.syncNow") }}
            </button>
            <span v-if="syncResult" class="muted">
              {{
                t("settings.syncResult", {
                  imported: syncResult.imported,
                  skipped: syncResult.skipped,
                })
              }}
            </span>
            <span v-if="syncError" class="bad">{{ syncError }}</span>
          </div>
        </section>

        <section v-else class="diagnostics">
          <h3>{{ t("settings.capabilities") }}</h3>
          <ul>
            <li v-for="capability in status.capabilities" :key="capability.name">
              <strong>{{ capability.name }}</strong>
              <span :class="capability.supported ? 'ok' : 'bad'">
                {{ capability.supported ? t("common.available") : t("common.unavailable") }}
              </span>
              <span class="muted">{{ capability.note }}</span>
            </li>
          </ul>
          <h3>{{ t("settings.stats") }}</h3>
          <ul v-if="status.stats">
            <li>{{ t("settings.stats.clips", { count: status.stats.clipCount }) }}</li>
            <li>{{ t("settings.stats.groups", { count: status.stats.groupCount }) }}</li>
            <li>{{ t("settings.stats.formatBytes", { bytes: status.stats.formatBytes }) }}</li>
            <li>{{ t("settings.stats.copyBuffer", { count: status.stats.copyBufferEntryCount }) }}</li>
          </ul>
          <p v-else class="muted">{{ t("common.notLoaded") }}</p>

          <h3>{{ t("settings.updates") }}</h3>
          <div class="update">
            <button
              :disabled="updateState === 'checking' || updateState === 'installing'"
              @click="checkUpdate"
            >
              {{ updateState === "checking" ? t("settings.checking") : t("settings.checkUpdate") }}
            </button>
            <span v-if="updateState === 'latest'" class="muted">{{ t("settings.upToDate") }}</span>
            <template v-else-if="updateInfo">
              <span>{{ t("settings.newVersion", { version: updateInfo.version }) }}</span>
              <button
                class="primary"
                :disabled="updateState === 'installing'"
                @click="installUpdate"
              >
                {{ updateState === "installing" ? t("settings.installing") : t("settings.install") }}
              </button>
            </template>
            <span v-if="updateError" class="bad">{{ updateError }}</span>
          </div>
        </section>
      </div>

      <footer class="dialog-footer">
        <span class="muted">
          {{ settings.isDirty ? t("settings.dirty") : t("settings.synced") }}
        </span>
        <span class="spacer" />
        <button @click="emit('close')">{{ t("common.close") }}</button>
        <button class="primary" :disabled="settings.saving || !settings.isDirty" @click="save">
          {{ t("common.save") }}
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

.form h3 {
  margin: 8px 0 0;
  font-size: 13px;
}

.path-picker {
  display: flex;
  gap: 6px;
}

.path-picker input {
  flex: 1;
  min-width: 0;
}

.switch {
  display: inline-flex;
  align-items: center;
  gap: 8px;
  justify-self: start;
  padding: 3px 10px 3px 6px;
  border-radius: 999px;
}

.switch .track {
  position: relative;
  width: 32px;
  height: 16px;
  border-radius: 999px;
  background: var(--color-border);
  transition: background 0.15s ease;
}

.switch .knob {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 12px;
  height: 12px;
  border-radius: 50%;
  background: var(--color-surface);
  transition: transform 0.15s ease;
}

.switch.on {
  border-color: var(--color-accent);
}

.switch.on .track {
  background: var(--color-accent);
}

.switch.on .knob {
  transform: translateX(16px);
}

.switch-label {
  font-size: 12px;
  color: var(--color-text-muted);
}

.switch.on .switch-label {
  color: var(--color-accent);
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

.update {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 8px;
}

.hotkey {
  font-family: var(--font-mono, monospace);
}

.hotkey.recording {
  border-color: var(--color-accent);
  color: var(--color-accent);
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
