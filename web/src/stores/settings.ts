import { defineStore } from "pinia";
import { computed, ref } from "vue";

import { normalizeLocale, t } from "../i18n";
import { ipc } from "../ipc/commands";

/** Editable settings mirroring the `RDitto.ini` sections and keys. */
export interface SettingsForm {
  autoStart: boolean;
  maxClips: number;
  copyBufferCount: number;
  autoPaste: boolean;
  quickPasteHotkey: string;
  ignoredFormats: string;
  ignoredApps: string;
  maxCaptureMb: number;
  language: string;
  theme: string;
  /** 数据目录；空字符串表示默认（exe 同目录）。 */
  dataDir: string;
  syncEnabled: boolean;
  syncPort: number;
  /** 自动（心跳）拉取：勾选后按间隔从对端增量拉取。 */
  autoSync: boolean;
  syncPeer: string;
  syncInterval: number;
}

const DEFAULTS: SettingsForm = {
  autoStart: false,
  maxClips: 500,
  copyBufferCount: 1,
  autoPaste: true,
  quickPasteHotkey: "Ctrl+`",
  ignoredFormats: "",
  ignoredApps: "",
  maxCaptureMb: 0,
  language: "zh-CN",
  theme: "Light",
  dataDir: "",
  syncEnabled: false,
  syncPort: 8848,
  autoSync: false,
  syncPeer: "",
  syncInterval: 3,
};

function toInt(value: string | undefined, fallback: number): number {
  const parsed = Number.parseInt(value ?? "", 10);
  return Number.isFinite(parsed) ? parsed : fallback;
}

function toBool(value: string | undefined, fallback: boolean): boolean {
  if (value === undefined) {
    return fallback;
  }
  return value === "1" || value.toLowerCase() === "true";
}

export const useSettingsStore = defineStore("settings", () => {
  const form = ref<SettingsForm>({ ...DEFAULTS });
  const loaded = ref(false);
  const saving = ref(false);
  const error = ref<string | null>(null);

  const dirtyKeys = ref<Set<string>>(new Set());

  const isDirty = computed(() => dirtyKeys.value.size > 0);

  async function load(): Promise<void> {
    try {
      const snapshot = await ipc.settings();
      const values = snapshot.values;
      // 0 或缺失都按默认 500 处理：界面上不再用 0 表示"不限制"。
      const maxClips = toInt(values["General/MaxClips"], DEFAULTS.maxClips);
      // 主题名以主题清单为准，未知值（如已移除的 Classic/System）回落到默认主题。
      const themeNames = new Set(
        await ipc
          .listThemes()
          .then((themes) => themes.map((item) => item.name))
          .catch(() => [] as string[]),
      );
      const storedTheme = values["Appearance/Theme"] ?? "";
      form.value = {
        autoStart: toBool(values["General/AutoStart"], DEFAULTS.autoStart),
        maxClips: maxClips > 0 ? maxClips : DEFAULTS.maxClips,
        copyBufferCount: toInt(
          values["General/CopyBufferCount"],
          DEFAULTS.copyBufferCount,
        ),
        autoPaste: toBool(values["QuickPaste/AutoPaste"], DEFAULTS.autoPaste),
        quickPasteHotkey: values["QuickPaste/Hotkey"] ?? DEFAULTS.quickPasteHotkey,
        ignoredFormats: values["Capture/IgnoredFormats"] ?? "",
        ignoredApps: values["Capture/IgnoredApps"] ?? "",
        maxCaptureMb: Math.round(toInt(values["Capture/MaxBytes"], 0) / (1024 * 1024)),
        language: normalizeLocale(values["Appearance/Language"]),
        theme: themeNames.has(storedTheme) ? storedTheme : DEFAULTS.theme,
        dataDir: values["General/DataDir"] ?? DEFAULTS.dataDir,
        syncEnabled: toBool(values["Sync/Enabled"], DEFAULTS.syncEnabled),
        syncPort: toInt(values["Sync/Port"], DEFAULTS.syncPort),
        autoSync: toBool(values["Sync/AutoEnabled"], DEFAULTS.autoSync),
        syncPeer: values["Sync/Peer"] ?? DEFAULTS.syncPeer,
        syncInterval: Math.min(
          Math.max(toInt(values["Sync/Interval"], DEFAULTS.syncInterval), 1),
          60,
        ),
      };
      dirtyKeys.value = new Set();
      loaded.value = true;
      error.value = null;
    } catch (cause) {
      error.value = String((cause as { message?: string })?.message ?? cause);
    }
  }

  async function save(): Promise<void> {
    saving.value = true;
    error.value = null;
    try {
      const current = form.value;
      const writes: Array<[string, string, string]> = [
        ["General", "AutoStart", current.autoStart ? "1" : "0"],
        ["General", "MaxClips", String(current.maxClips)],
        ["General", "DataDir", current.dataDir.trim()],
        ["General", "CopyBufferCount", String(current.copyBufferCount)],
        ["QuickPaste", "AutoPaste", current.autoPaste ? "1" : "0"],
        ["Capture", "IgnoredFormats", current.ignoredFormats],
        ["Capture", "IgnoredApps", current.ignoredApps],
        ["Capture", "MaxBytes", String(current.maxCaptureMb * 1024 * 1024)],
        ["Appearance", "Language", current.language],
        ["Appearance", "Theme", current.theme],
        ["Sync", "Enabled", current.syncEnabled ? "1" : "0"],
        ["Sync", "Port", String(current.syncPort)],
        ["Sync", "AutoEnabled", current.autoSync ? "1" : "0"],
        ["Sync", "Peer", current.syncPeer.trim()],
        ["Sync", "Interval", String(current.syncInterval)],
      ];
      for (const [section, key, value] of writes) {
        await ipc.setSetting(section, key, value);
      }
      // 热键要单独写入并确认注册结果，失败时保留"未保存"状态让用户看到。
      const registered = await ipc.setQuickPasteHotkey(current.quickPasteHotkey);
      if (!registered) {
        error.value = t("settings.hotkeyFailed", { hotkey: current.quickPasteHotkey });
        return;
      }
      dirtyKeys.value = new Set();
    } catch (cause) {
      error.value = String((cause as { message?: string })?.message ?? cause);
    } finally {
      saving.value = false;
    }
  }

  function markDirty(key: string): void {
    const next = new Set(dirtyKeys.value);
    next.add(key);
    dirtyKeys.value = next;
  }

  return { form, loaded, saving, error, isDirty, load, save, markDirty };
});
