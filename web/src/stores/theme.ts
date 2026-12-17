import { defineStore } from "pinia";
import { computed, ref } from "vue";
import { getCurrentWindow } from "@tauri-apps/api/window";

import { ipc } from "../ipc/commands";
import type { ThemeInfo } from "../ipc/types";

/** Fallback palette so the UI stays usable before the first IPC round trip. */
const FALLBACK_THEMES: ThemeInfo[] = [
  { name: "Light", label: "浅色" },
  { name: "Dark", label: "深色" },
];

const DEFAULT_THEME = "Light";

type Rgb = [number, number, number];

function parseRgb(value: string | undefined): Rgb | null {
  if (!value) {
    return null;
  }
  const match = /RGB\s*\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)/i.exec(value);
  if (!match) {
    return null;
  }
  return [Number(match[1]), Number(match[2]), Number(match[3])];
}

function css(rgb: Rgb): string {
  return `rgb(${rgb[0]}, ${rgb[1]}, ${rgb[2]})`;
}

/** Rough luminance, only used to decide `color-scheme`. */
function luminance([r, g, b]: Rgb): number {
  return (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255;
}

/**
 * Translates the legacy theme XML keys into the CSS custom properties used by
 * the UI. Missing or blank keys fall back to the light design tokens instead of
 * producing broken styles.
 *
 * `WindowTheme` (Light/Dark) is declared by the theme file itself and decides
 * the native title bar; older theme files without it fall back to the
 * background luminance.
 */
function palette(entries: Record<string, string>): {
  vars: Record<string, string>;
  dark: boolean;
} {
  const color = (key: string): Rgb | null => parseRgb(entries[key]);

  const oddRows = color("ListBoxOddRowsBG") ?? [255, 255, 255];
  const evenRows = color("ListBoxEvenRowsBG") ?? [240, 240, 240];
  const text = color("ListBoxOddRowsText") ?? [27, 31, 39];
  const windowBg = color("MainWindowBG") ?? oddRows;
  const accent = color("ListBoxSelectedBG") ?? [47, 111, 237];
  const accentText = color("ListBoxSelectedText") ?? [255, 255, 255];
  // 带 `ThemeStyle` 的主题（如 smartis）用 `Border` 精确指定描边色；旧主题
  // 没有这个键，继续按文字色推导，观感保持不变。
  const explicitBorder = (entries.ThemeStyle ?? "").trim() ? color("Border") : null;

  const vars: Record<string, string> = {
    "--color-bg": css(windowBg),
    "--color-surface": css(oddRows),
    "--color-surface-alt": css(evenRows),
    "--color-border": explicitBorder
      ? css(explicitBorder)
      : `color-mix(in srgb, ${css(text)} 18%, ${css(oddRows)})`,
    "--color-text": css(text),
    "--color-text-muted": `color-mix(in srgb, ${css(text)} 60%, ${css(oddRows)})`,
    "--color-accent": css(accent),
    "--color-accent-contrast": css(accentText),
  };

  const windowTheme = (entries.WindowTheme ?? "").trim().toLowerCase();
  const dark =
    windowTheme === "dark" || windowTheme === "light"
      ? windowTheme === "dark"
      : luminance(windowBg) < 0.5 || luminance(oddRows) < 0.5;

  return { vars, dark };
}

export const useThemeStore = defineStore("theme", () => {
  const available = ref<ThemeInfo[]>([...FALLBACK_THEMES]);
  const current = ref(DEFAULT_THEME);
  /** 主题文件声明的外观族（`ThemeStyle`），空串表示沿用通用外观。 */
  const style = ref("");
  /** 只有 SoftClay 需要渲染官方 `sc-*` 组件，其余主题保持原有 DOM。 */
  const clay = computed(() => style.value === "softclay");
  /** smartis 用 smartisan-ui skill 的官方 `s-*` 组件。 */
  const smartis = computed(() => style.value === "smartis");
  const error = ref<string | null>(null);

  async function refreshAvailable(): Promise<void> {
    try {
      const themes = await ipc.listThemes();
      if (themes.length > 0) {
        available.value = themes;
      }
    } catch {
      // Keep the built-in list; the dialog still works.
    }
  }

  async function paint(name: string): Promise<void> {
    const theme = await ipc.loadTheme(name);
    const { vars, dark } = palette(theme.entries);
    const root = document.documentElement;
    for (const [property, value] of Object.entries(vars)) {
      root.style.setProperty(property, value);
    }
    // 主题可以用 `ThemeStyle` 声明外观族（smartis / softclay），前端据此挂上
    // `data-theme-style`，由对应的样式文件接管组件级外观。
    const themeStyle = (theme.entries.ThemeStyle ?? "").trim().toLowerCase();
    if (themeStyle) {
      root.dataset.themeStyle = themeStyle;
    } else {
      delete root.dataset.themeStyle;
    }
    style.value = themeStyle;
    root.style.colorScheme = dark ? "dark" : "light";
    // 原生标题栏默认跟随系统深色模式；主题里的 WindowTheme 决定这里用浅色还是深色。
    try {
      await getCurrentWindow().setTheme(dark ? "dark" : "light");
    } catch {
      // 非 Tauri 环境（纯浏览器预览）忽略。
    }
    current.value = theme.name;
    error.value = null;
  }

  async function apply(name: string): Promise<void> {
    try {
      await paint(name);
    } catch (cause) {
      error.value = String((cause as { message?: string })?.message ?? cause);
      if (name !== DEFAULT_THEME) {
        await paint(DEFAULT_THEME).catch(() => undefined);
      }
    }
  }

  /** Applies whatever `Appearance/Theme` currently holds in `RDitto.ini`. */
  async function syncFromSettings(): Promise<void> {
    try {
      const snapshot = await ipc.settings();
      await apply(snapshot.values["Appearance/Theme"] ?? DEFAULT_THEME);
    } catch (cause) {
      error.value = String((cause as { message?: string })?.message ?? cause);
    }
  }

  async function init(): Promise<void> {
    await refreshAvailable();
    await syncFromSettings();
  }

  return {
    available,
    current,
    style,
    clay,
    smartis,
    error,
    init,
    apply,
    syncFromSettings,
    refreshAvailable,
  };
});
