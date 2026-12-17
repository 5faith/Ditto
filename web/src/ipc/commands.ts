/**
 * Thin typed wrappers around Tauri `invoke`. Every call goes through the Rust
 * command layer: the web view never touches the clipboard, files or registry.
 */
import { invoke } from "@tauri-apps/api/core";
import { listen, type UnlistenFn } from "@tauri-apps/api/event";

import type {
  Capability,
  ClipDetail,
  ClipFilter,
  ClipSummary,
  IpcError,
  LanguageBundle,
  LanguageInfo,
  RepositoryStats,
  SearchMode,
  SettingsSnapshot,
  StartupStatus,
  SyncResult,
  SyncStatus,
  Theme,
  ThemeInfo,
  UpdateInfo,
} from "./types";

function normalizeError(error: unknown): IpcError {
  if (typeof error === "object" && error !== null && "message" in error) {
    const candidate = error as Partial<IpcError>;
    return {
      code: candidate.code ?? "unknown",
      message: candidate.message ?? String(error),
    };
  }
  return { code: "unknown", message: String(error) };
}

async function call<T>(command: string, args?: Record<string, unknown>): Promise<T> {
  try {
    return await invoke<T>(command, args);
  } catch (error) {
    throw normalizeError(error);
  }
}

export const ipc = {
  listClips: (filter: ClipFilter) => call<ClipSummary[]>("list_clips", { filter }),
  searchClips: (
    query: string,
    mode: SearchMode,
    caseSensitive: boolean,
    filter: ClipFilter,
  ) => call<ClipSummary[]>("search_clips", { query, mode, caseSensitive, filter }),
  getClip: (id: number) => call<ClipDetail | null>("get_clip", { id }),
  clipThumbnail: (id: number) => call<string | null>("clip_thumbnail", { id }),
  copyClip: (id: number) => call<void>("copy_clip", { id }),
  pasteClip: (id: number, plainText: boolean) =>
    call<void>("paste_clip", { id, plainText }),
  deleteClip: (id: number) => call<boolean>("delete_clip", { id }),
  deleteAllClips: () => call<number>("delete_all_clips"),
  setPinned: (id: number, pinned: boolean) => call<boolean>("set_pinned", { id, pinned }),
  createGroup: (name: string, parentId: number) =>
    call<number>("create_group", { name, parentId }),
  renameGroup: (id: number, name: string) => call<boolean>("rename_group", { id, name }),
  moveClipToGroup: (clipId: number, groupId: number) =>
    call<boolean>("move_clip_to_group", { clipId, groupId }),
  repositoryStats: () => call<RepositoryStats>("repository_stats"),
  capabilities: () => call<Capability[]>("capabilities"),
  startupStatus: () => call<StartupStatus>("startup_status"),
  settings: () => call<SettingsSnapshot>("settings"),
  setSetting: (section: string, key: string, value: string) =>
    call<void>("set_setting", { section, key, value }),
  captureClipboard: () => call<number>("capture_clipboard"),
  setMonitoring: (enabled: boolean) => call<boolean>("set_monitoring", { enabled }),
  hideQuickPaste: () => call<void>("hide_quick_paste"),
  showMainWindow: () => call<void>("show_main_window"),
  setQuickPasteHotkey: (hotkey: string) => call<boolean>("set_quick_paste_hotkey", { hotkey }),
  suspendHotkeys: () => call<boolean>("suspend_hotkeys"),
  resumeHotkeys: () => call<boolean>("resume_hotkeys"),
  checkForUpdate: () => call<UpdateInfo | null>("check_for_update"),
  installUpdate: () => call<void>("install_update"),
  listThemes: () => call<ThemeInfo[]>("list_themes"),
  loadTheme: (name: string) => call<Theme>("load_theme", { name }),
  listLanguages: () => call<LanguageInfo[]>("list_languages"),
  loadLanguage: (name: string) => call<LanguageBundle>("load_language", { name }),
  syncStatus: () => call<SyncStatus>("sync_status"),
  startSyncServer: () => call<SyncStatus>("start_sync_server"),
  stopSyncServer: () => call<SyncStatus>("stop_sync_server"),
  syncNow: (address: string) => call<SyncResult>("sync_now", { address }),
  pickDataDir: () => call<string | null>("pick_data_dir"),
};

/** Fires whenever a clip was added, changed or removed. */
export function onClipsChanged(handler: () => void): Promise<UnlistenFn> {
  return listen("clips-changed", () => handler());
}
