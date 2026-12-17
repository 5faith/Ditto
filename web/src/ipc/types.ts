/**
 * IPC contract shared with the Rust command layer (`src-tauri/src/commands.rs`).
 * Keep both sides in sync: the Rust DTOs use `#[serde(rename_all = "camelCase")]`.
 */

export type SearchMode = "plain" | "wildcard" | "regex";

export interface ClipFilter {
  /** -1: all clips, 0: top level only, >0: children of that group. */
  parentId: number;
  includeGroups: boolean;
  limit: number;
}

export interface ClipSummary {
  id: number;
  date: number;
  text: string;
  quickPasteText: string;
  isGroup: boolean;
  parentId: number;
  pinned: boolean;
  dontAutoDelete: boolean;
  crc: number;
  /** True when the clip carries an image payload with a renderable preview. */
  hasImage: boolean;
}

export interface ClipFormatDto {
  name: string;
  /** Raw payload; large formats are fetched through `get_clip`. */
  data: number[];
}

export interface ClipDetail extends ClipSummary {
  formats: ClipFormatDto[];
}

export interface Capability {
  name: string;
  supported: boolean;
  note: string;
}

export interface RepositoryStats {
  clipCount: number;
  groupCount: number;
  copyBufferEntryCount: number;
  formatBytes: number;
  oldestDate: number;
  newestDate: number;
}

export interface IpcError {
  code: string;
  message: string;
}

export interface SettingsSnapshot {
  /** `section/key` to value, mirroring the `RDitto.ini` layout. */
  values: Record<string, string>;
}

export interface StartupStatus {
  dbPath: string;
  /** Data directory: database, config and web view data live here (portable). */
  dataDir: string;
  /** Non-null when the database fell back to a temporary in-memory store. */
  warning: string | null;
}

export interface UpdateInfo {
  version: string;
  currentVersion: string;
  /** Release notes from the updater manifest, if any. */
  notes: string | null;
}

export interface ThemeInfo {
  name: string;
  /** Human readable label shown in the settings dialog. */
  label: string;
}

export interface Theme {
  name: string;
  /** Raw legacy theme keys, e.g. `ListBoxSelectedBG` -> `RGB(30, 116, 211)`. */
  entries: Record<string, string>;
}

export interface LanguageInfo {
  /** Locale id taken from the file name, e.g. `zh-CN`. */
  name: string;
  label: string;
  /** `builtin` for embedded packs, `user` for files under `<data>/Languages`. */
  origin: "builtin" | "user";
}

export interface LanguageBundle {
  name: string;
  label: string;
  /** Flat `key -> text` map; missing keys fall back to the key itself. */
  strings: Record<string, string>;
}

export interface SyncStatus {
  running: boolean;
  port: number;
  /** `host:port` values another machine can paste into its sync settings. */
  addresses: string[];
  /** Last server failure, e.g. the port is already taken. */
  error: string | null;
  /** True when the heartbeat pull loop is running. */
  autoEnabled: boolean;
  peer: string;
  intervalSecs: number;
  /** Time of the last successful pull in epoch milliseconds (0 = never). */
  lastSync: number;
}

export interface SyncResult {
  imported: number;
  skipped: number;
  total: number;
}

export function defaultFilter(): ClipFilter {
  return { parentId: -1, includeGroups: false, limit: 200 };
}
