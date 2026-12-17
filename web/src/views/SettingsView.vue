<script setup lang="ts">
import { computed, onMounted, ref } from "vue";

import { X } from "@lucide/vue";
import { DialogContent, DialogDescription, DialogOverlay, DialogPortal, DialogRoot, DialogTitle } from "reka-ui";

import AppButton from "../components/AppButton.vue";
import AppSelect from "../components/AppSelect.vue";
import AppSwitch from "../components/AppSwitch.vue";
import { applyLanguage, languages, locale, t } from "../i18n";
import { ipc } from "../ipc/commands";
import type { SyncResult, SyncStatus, UpdateInfo } from "../ipc/types";
import { useSettingsStore } from "../stores/settings";
import { useStatusStore } from "../stores/status";
import { useThemeStore } from "../stores/theme";

const emit = defineEmits<{ (event: "close"): void }>();

/** Reka 负责 ESC / 遮罩点击 / 焦点陷阱，关闭时交回父组件。 */
function onOpenChange(open: boolean): void {
  if (!open) {
    emit("close");
  }
}

const settings = useSettingsStore();
const status = useStatusStore();
const theme = useThemeStore();

type TabId = "general" | "quickpaste" | "capture" | "appearance" | "sync" | "diagnostics";

const activeTab = ref<TabId>("general");

/** Tab labels are translated through `settings.tab.<id>`. */
const tabs: TabId[] = ["general", "quickpaste", "capture", "appearance", "sync", "diagnostics"];

const themes = computed(() => theme.available);

/** 外观族只在 SoftClay / smartis 下换成官方组件，其余主题保持原标记。 */
const clay = computed(() => theme.clay);
const smartis = computed(() => theme.smartis);

/** 单行输入框的主题类。 */
const fieldClass = computed(() => ({ "sc-input": clay.value, "s-textfield": smartis.value }));

const themeOptions = computed(() =>
  themes.value.map((item) => ({
    value: item.name,
    label: t(`settings.theme.${item.name}`, undefined, item.label),
  })),
);

const languageOptions = computed(() =>
  languages.value.map((language) => ({ value: language.name, label: language.label })),
);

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

function setToggle(key: ToggleKey, value: boolean): void {
  settings.form[key] = value;
  settings.markDirty(key);
}

/** 「自动记录剪贴板」是运行时开关，立即生效，不写入 RDitto.ini。 */
function setMonitoring(value: boolean): void {
  void status.setMonitoring(value);
}

/** Theme changes apply immediately; persisting still happens on 保存. */
async function onThemeSelected(name: string): Promise<void> {
  settings.form.theme = name;
  settings.markDirty("theme");
  await theme.apply(name);
}

async function onLanguageSelected(name: string): Promise<void> {
  settings.form.language = name;
  settings.markDirty("language");
  await applyLanguage(name);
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
  <DialogRoot :open="true" @update:open="onOpenChange">
    <DialogPortal>
      <DialogOverlay class="overlay fixed inset-0 z-20 bg-[rgba(12,16,22,0.45)]" />
      <DialogContent
        class="dialog panel fixed left-1/2 top-1/2 z-30 flex h-[min(560px,88vh)] w-[min(760px,92vw)] -translate-x-1/2 -translate-y-1/2 flex-col overflow-hidden"
      >
        <DialogTitle class="sr-only">{{ t("common.settings") }}</DialogTitle>
        <DialogDescription class="sr-only">{{ t("common.settings") }}</DialogDescription>
      <header class="dialog-header flex items-center border-b border-app-border">
        <div v-if="clay" class="sc-segmented sc-segmented--block clay-tabs m-2 min-w-0 flex-1 overflow-x-auto">
          <label v-for="tab in tabs" :key="tab">
            <input
              type="radio"
              name="settings-tab"
              :value="tab"
              :checked="activeTab === tab"
              @change="activeTab = tab"
            />
            <span class="sc-segmented__item">{{ t(`settings.tab.${tab}`) }}</span>
          </label>
        </div>
        <div v-else-if="smartis" class="s-tabs smartis-tabs m-2 min-w-0 flex-1" role="tablist">
          <button
            v-for="tab in tabs"
            :key="tab"
            type="button"
            role="tab"
            :aria-selected="activeTab === tab"
            @click="activeTab = tab"
          >
            {{ t(`settings.tab.${tab}`) }}
          </button>
        </div>
        <nav v-else class="flex min-w-0 flex-1 gap-1 p-2">
          <button
            v-for="tab in tabs"
            :key="tab"
            class="h-ctl flex-1 border-transparent bg-transparent"
            :class="{ active: activeTab === tab }"
            @click="activeTab = tab"
          >
            {{ t(`settings.tab.${tab}`) }}
          </button>
        </nav>
        <AppButton
          v-if="clay || smartis"
          class="dialog-close m-2 ml-0 shrink-0"
          :aria-label="t('common.close')"
          @click="emit('close')"
        >
          <X :size="15" />
        </AppButton>
        <button
          v-else
          class="close m-1.5 grid shrink-0 place-items-center border-transparent bg-transparent"
          :aria-label="t('common.close')"
          @click="emit('close')"
        >
          <X :size="15" />
        </button>
      </header>

      <div class="dialog-body flex-1 overflow-y-auto px-4 py-3.5">
        <div v-if="settings.error" class="error-banner mb-2.5 rounded-sm bg-app-danger/10 px-2 py-1.5 text-app-danger">{{ settings.error }}</div>

        <section v-if="activeTab === 'general'" class="form flex flex-col gap-2.5">
          <div class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.recordClipboard") }}</span>
            <AppSwitch
              :checked="status.monitoring"
              :label="t('settings.recordClipboard')"
              :text="status.monitoring ? t('common.on') : t('common.off')"
              @change="setMonitoring"
            />
          </div>
          <p class="muted hint m-0 text-meta">{{ t("settings.recordClipboardHint") }}</p>
          <div class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.autoStart") }}</span>
            <AppSwitch
              :checked="settings.form.autoStart"
              :label="t('settings.autoStart')"
              :text="settings.form.autoStart ? t('common.on') : t('common.off')"
              @change="(value) => setToggle('autoStart', value)"
            />
          </div>
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.maxClips") }}</span>
            <input
              v-model.number="settings.form.maxClips"
              type="number"
              min="1"
              :class="fieldClass"
              @input="settings.markDirty('maxClips')"
            />
          </label>
          <div class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.dataDir") }}</span>
            <div class="flex gap-1.5">
              <input
                :value="settings.form.dataDir || dataDir"
                type="text"
                readonly
                :title="settings.form.dataDir || dataDir"
                class="min-w-0 flex-1"
                :class="fieldClass"
              />
              <AppButton @click="chooseDataDir">{{ t("settings.browse") }}</AppButton>
            </div>
          </div>
          <p class="muted hint m-0 text-meta">{{ t("settings.dataDirHint") }}</p>
          <p
            v-if="settings.form.dataDir && settings.form.dataDir !== dataDir"
            class="muted hint m-0 text-meta"
          >
            {{ t("settings.dataDirRestart") }}
          </p>
        </section>

        <section v-else-if="activeTab === 'quickpaste'" class="form flex flex-col gap-2.5">
          <div class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.hotkey") }}</span>
            <AppButton
              class="hotkey"
              :class="{ recording: recordingHotkey }"
              @click="startHotkeyRecording"
              @keydown="onHotkeyKeydown"
              @blur="stopHotkeyRecording"
            >
              {{ recordingHotkey ? t("settings.hotkeyRecording") : settings.form.quickPasteHotkey }}
            </AppButton>
          </div>
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.copyBufferCount") }}</span>
            <input
              v-model.number="settings.form.copyBufferCount"
              type="number"
              min="1"
              max="9"
              :class="fieldClass"
              @input="settings.markDirty('copyBufferCount')"
            />
          </label>
          <div class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.autoPaste") }}</span>
            <AppSwitch
              :checked="settings.form.autoPaste"
              :label="t('settings.autoPaste')"
              :text="settings.form.autoPaste ? t('common.on') : t('common.off')"
              @change="(value) => setToggle('autoPaste', value)"
            />
          </div>
          <p class="muted hint m-0 text-meta">
            {{ t("settings.hotkeyHint") }}
            {{
              status.isSupported("hotkey")
                ? ""
                : t("settings.hotkeyUnsupported", { note: status.note("hotkey") })
            }}
          </p>
        </section>

        <section v-else-if="activeTab === 'capture'" class="form flex flex-col gap-2.5">
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.ignoredFormats") }}</span>
            <input
              v-model="settings.form.ignoredFormats"
              type="text"
              :class="fieldClass"
              @input="settings.markDirty('ignoredFormats')"
            />
          </label>
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.ignoredApps") }}</span>
            <input
              v-model="settings.form.ignoredApps"
              type="text"
              :class="fieldClass"
              @input="settings.markDirty('ignoredApps')"
            />
          </label>
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.maxCaptureMb") }}</span>
            <input
              v-model.number="settings.form.maxCaptureMb"
              type="number"
              min="0"
              :class="fieldClass"
              @input="settings.markDirty('maxCaptureMb')"
            />
          </label>
        </section>

        <section v-else-if="activeTab === 'appearance'" class="form flex flex-col gap-2.5">
          <component :is="clay ? 'div' : 'label'" class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.theme") }}</span>
            <AppSelect
              :model-value="settings.form.theme"
              :options="themeOptions"
              :aria-label="t('settings.theme')"
              @select="onThemeSelected"
            />
          </component>
          <component :is="clay ? 'div' : 'label'" class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.language") }}</span>
            <AppSelect
              :model-value="settings.form.language"
              :options="languageOptions"
              :aria-label="t('settings.language')"
              @select="onLanguageSelected"
            />
          </component>
        </section>

        <section v-else-if="activeTab === 'sync'" class="form flex flex-col gap-2.5">
          <div class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.syncEnabled") }}</span>
            <AppSwitch
              :checked="settings.form.syncEnabled"
              :label="t('settings.syncEnabled')"
              :text="settings.form.syncEnabled ? t('common.on') : t('common.off')"
              @change="(value) => setToggle('syncEnabled', value)"
            />
          </div>
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.port") }}</span>
            <input
              v-model.number="settings.form.syncPort"
              type="number"
              min="1"
              max="65535"
              :class="fieldClass"
              @input="settings.markDirty('syncPort')"
            />
          </label>

          <h3>{{ t("settings.syncServer") }}</h3>
          <p class="muted hint m-0 text-meta">
            {{
              syncStatus?.running
                ? t("settings.syncRunning", { port: syncStatus.port })
                : t("settings.syncStopped")
            }}
          </p>
          <p v-if="syncStatus?.running" class="muted hint m-0 text-meta">
            {{ t("settings.syncAddressHint", { address: syncStatus.addresses.join(" / ") }) }}
          </p>
          <p v-if="syncStatus?.error" class="hint bad m-0 text-meta">{{ syncStatus.error }}</p>

          <h3>{{ t("settings.syncClient") }}</h3>
          <div class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.syncAuto") }}</span>
            <AppSwitch
              :checked="settings.form.autoSync"
              :label="t('settings.syncAuto')"
              :text="settings.form.autoSync ? t('common.on') : t('common.off')"
              @change="(value) => setToggle('autoSync', value)"
            />
          </div>
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.syncPeer") }}</span>
            <input
              v-model="settings.form.syncPeer"
              type="text"
              :placeholder="t('settings.syncPeerPlaceholder')"
              :class="fieldClass"
              @input="settings.markDirty('syncPeer')"
            />
          </label>
          <label class="row grid grid-cols-[1fr_220px] items-center gap-2.5">
            <span>{{ t("settings.syncInterval") }}</span>
            <input
              v-model.number="settings.form.syncInterval"
              type="number"
              min="1"
              max="60"
              :class="fieldClass"
              @input="settings.markDirty('syncInterval')"
            />
          </label>
          <p class="muted hint m-0 text-meta">{{ t("settings.syncAutoHint") }}</p>
          <p class="muted hint m-0 text-meta">{{ lastSyncText }}</p>

          <div class="flex flex-wrap items-center gap-2">
            <AppButton
              :disabled="syncRunning || !settings.form.syncPeer.trim()"
              @click="runSync"
            >
              {{ syncRunning ? t("settings.syncing") : t("settings.syncNow") }}
            </AppButton>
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
          <div class="flex flex-wrap items-center gap-2">
            <AppButton
              :disabled="updateState === 'checking' || updateState === 'installing'"
              @click="checkUpdate"
            >
              {{ updateState === "checking" ? t("settings.checking") : t("settings.checkUpdate") }}
            </AppButton>
            <span v-if="updateState === 'latest'" class="muted">{{ t("settings.upToDate") }}</span>
            <template v-else-if="updateInfo">
              <span>{{ t("settings.newVersion", { version: updateInfo.version }) }}</span>
              <AppButton
                variant="primary"
                :disabled="updateState === 'installing'"
                @click="installUpdate"
              >
                {{ updateState === "installing" ? t("settings.installing") : t("settings.install") }}
              </AppButton>
            </template>
            <span v-if="updateError" class="bad">{{ updateError }}</span>
          </div>
        </section>
      </div>

      <footer class="dialog-footer flex items-center gap-2 border-t border-app-border bg-app-surface-alt px-3 py-2">
        <span class="muted">
          {{ settings.isDirty ? t("settings.dirty") : t("settings.synced") }}
        </span>
        <span class="flex-1" />
        <AppButton @click="emit('close')">{{ t("common.close") }}</AppButton>
        <AppButton
          variant="primary"
          :disabled="settings.saving || !settings.isDirty"
          @click="save"
        >
          {{ t("common.save") }}
        </AppButton>
      </footer>
      </DialogContent>
    </DialogPortal>
  </DialogRoot>
</template>

<style scoped>
/* 让 scoped 样式里的 @apply 能读到 main.css 里的 @theme token */
@reference "../styles/main.css";

/* 状态类与结构选择器用 @apply，数值同样来自 geometry.css */
.tab-item.active {
  @apply border-app-accent bg-app-surface-alt;
}

/* s-tabs 的段宽固定 60px，长标签（英文）按内容放宽，避免文字溢出 */
.smartis-tabs :deep(button) {
  width: auto;
  min-width: 60px;
  padding: 0 6px;
}

.hotkey {
  @apply font-mono;
}

.hotkey.recording {
  @apply border-app-accent text-app-accent;
}

.form h3 {
  @apply mt-2 text-body;
}

.diagnostics h3 {
  @apply mb-1.5 mt-2.5 text-body;
}

.diagnostics ul {
  @apply m-0 flex list-disc flex-col gap-1 pl-[18px];
}

.ok {
  @apply mx-1.5 text-app-accent;
}

.bad {
  @apply mx-1.5 text-app-danger;
}
</style>
