/**
 * Key-based i18n.
 *
 * Locale packs are discovered by the Rust side (`list_languages`) from
 * `resources/i18n` and `<data>/Languages`; the UI only ever asks for keys, so
 * adding a language is a new JSON file, never a code change.
 */
import { ref } from "vue";

import { ipc } from "./ipc/commands";
import type { LanguageInfo } from "./ipc/types";

export const DEFAULT_LOCALE = "zh-CN";

/** Legacy values used before the ids were introduced. */
const LEGACY_IDS: Record<string, string> = {
  English: "en-US",
  简体中文: "zh-CN",
};

export const locale = ref(DEFAULT_LOCALE);
export const languages = ref<LanguageInfo[]>([
  { name: "zh-CN", label: "简体中文", origin: "builtin" },
  { name: "en-US", label: "English", origin: "builtin" },
]);
export const languageError = ref<string | null>(null);

const messages = ref<Record<string, string>>({});

function messageOf(error: unknown): string {
  return String((error as { message?: string })?.message ?? error);
}

/** Translates `key`; `{name}` placeholders are replaced by `params`. */
export function t(
  key: string,
  params?: Record<string, string | number>,
  fallback?: string,
): string {
  let text = messages.value[key] ?? fallback ?? key;
  if (params) {
    for (const [name, value] of Object.entries(params)) {
      text = text.split(`{${name}}`).join(String(value));
    }
  }
  return text;
}

export function normalizeLocale(value: string | undefined): string {
  if (!value) {
    return DEFAULT_LOCALE;
  }
  return LEGACY_IDS[value] ?? value;
}

export async function refreshLanguages(): Promise<void> {
  try {
    const available = await ipc.listLanguages();
    if (available.length > 0) {
      languages.value = available;
    }
  } catch {
    // Keep the built-in list so the dialog still renders.
  }
}

export async function applyLanguage(name: string): Promise<void> {
  try {
    const bundle = await ipc.loadLanguage(normalizeLocale(name));
    messages.value = bundle.strings;
    locale.value = bundle.name;
    document.documentElement.lang = bundle.name;
    languageError.value = null;
  } catch (cause) {
    languageError.value = messageOf(cause);
    if (locale.value !== DEFAULT_LOCALE) {
      await applyLanguage(DEFAULT_LOCALE);
    }
  }
}

/** Applies whatever `Appearance/Language` currently holds in `RDitto.ini`. */
export async function syncLanguageFromSettings(): Promise<void> {
  try {
    const snapshot = await ipc.settings();
    await applyLanguage(snapshot.values["Appearance/Language"] ?? DEFAULT_LOCALE);
  } catch (cause) {
    languageError.value = messageOf(cause);
  }
}

export async function initI18n(): Promise<void> {
  await refreshLanguages();
  await syncLanguageFromSettings();
}
