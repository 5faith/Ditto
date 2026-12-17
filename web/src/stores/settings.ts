import { defineStore } from "pinia";
import { computed, ref } from "vue";

import { ipc } from "../ipc/commands";

/** Editable settings mirroring the `RDitto.ini` sections and keys. */
export interface SettingsForm {
  autoStart: boolean;
  maxClips: number;
  maxTotalMb: number;
  copyBufferCount: number;
  autoPaste: boolean;
  quickPasteHotkey: string;
  ignoredFormats: string;
  ignoredApps: string;
  maxCaptureMb: number;
  language: string;
  theme: string;
  syncEnabled: boolean;
  syncPort: number;
}

const DEFAULTS: SettingsForm = {
  autoStart: false,
  maxClips: 0,
  maxTotalMb: 0,
  copyBufferCount: 1,
  autoPaste: true,
  quickPasteHotkey: "Ctrl+`",
  ignoredFormats: "",
  ignoredApps: "",
  maxCaptureMb: 0,
  language: "English",
  theme: "Classic",
  syncEnabled: false,
  syncPort: 8848,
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
      form.value = {
        autoStart: toBool(values["General/AutoStart"], DEFAULTS.autoStart),
        maxClips: toInt(values["General/MaxClips"], DEFAULTS.maxClips),
        maxTotalMb: Math.round(toInt(values["General/MaxTotalBytes"], 0) / (1024 * 1024)),
        copyBufferCount: toInt(
          values["General/CopyBufferCount"],
          DEFAULTS.copyBufferCount,
        ),
        autoPaste: toBool(values["QuickPaste/AutoPaste"], DEFAULTS.autoPaste),
        quickPasteHotkey: values["QuickPaste/Hotkey"] ?? DEFAULTS.quickPasteHotkey,
        ignoredFormats: values["Capture/IgnoredFormats"] ?? "",
        ignoredApps: values["Capture/IgnoredApps"] ?? "",
        maxCaptureMb: Math.round(toInt(values["Capture/MaxBytes"], 0) / (1024 * 1024)),
        language: values["Appearance/Language"] ?? DEFAULTS.language,
        theme: values["Appearance/Theme"] ?? DEFAULTS.theme,
        syncEnabled: toBool(values["Sync/Enabled"], DEFAULTS.syncEnabled),
        syncPort: toInt(values["Sync/Port"], DEFAULTS.syncPort),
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
        ["General", "MaxTotalBytes", String(current.maxTotalMb * 1024 * 1024)],
        ["General", "CopyBufferCount", String(current.copyBufferCount)],
        ["QuickPaste", "AutoPaste", current.autoPaste ? "1" : "0"],
        ["QuickPaste", "Hotkey", current.quickPasteHotkey],
        ["Capture", "IgnoredFormats", current.ignoredFormats],
        ["Capture", "IgnoredApps", current.ignoredApps],
        ["Capture", "MaxBytes", String(current.maxCaptureMb * 1024 * 1024)],
        ["Appearance", "Language", current.language],
        ["Appearance", "Theme", current.theme],
        ["Sync", "Enabled", current.syncEnabled ? "1" : "0"],
        ["Sync", "Port", String(current.syncPort)],
      ];
      for (const [section, key, value] of writes) {
        await ipc.setSetting(section, key, value);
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
