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
  /** Non-null when the database fell back to a temporary in-memory store. */
  warning: string | null;
}

export function defaultFilter(): ClipFilter {
  return { parentId: -1, includeGroups: false, limit: 200 };
}
