import { defineStore } from "pinia";
import { computed, ref } from "vue";

import { ipc } from "../ipc/commands";
import {
  defaultFilter,
  type ClipDetail,
  type ClipFilter,
  type ClipSummary,
  type IpcError,
  type SearchMode,
} from "../ipc/types";

export const useClipsStore = defineStore("clips", () => {
  const items = ref<ClipSummary[]>([]);
  const groups = ref<ClipSummary[]>([]);
  const detail = ref<ClipDetail | null>(null);
  const selectedId = ref<number | null>(null);
  const query = ref("");
  const mode = ref<SearchMode>("plain");
  const caseSensitive = ref(false);
  const parentId = ref(-1);
  const loading = ref(false);
  const error = ref<string | null>(null);

  const filter = computed<ClipFilter>(() => ({
    ...defaultFilter(),
    parentId: parentId.value,
  }));

  function toMessage(cause: unknown): string {
    const ipcError = cause as IpcError;
    return ipcError?.message ?? String(cause);
  }

  async function refresh(): Promise<void> {
    loading.value = true;
    error.value = null;
    try {
      const hasQuery = query.value.trim().length > 0;
      items.value = hasQuery
        ? await ipc.searchClips(query.value, mode.value, caseSensitive.value, filter.value)
        : await ipc.listClips(filter.value);

      if (items.value.length === 0) {
        selectedId.value = null;
        detail.value = null;
      } else if (!items.value.some((clip) => clip.id === selectedId.value)) {
        await select(items.value[0].id);
      }
    } catch (cause) {
      error.value = toMessage(cause);
    } finally {
      loading.value = false;
    }
  }

  async function refreshGroups(): Promise<void> {
    try {
      groups.value = await ipc.listClips({
        parentId: -1,
        includeGroups: true,
        limit: 0,
      });
    } catch (cause) {
      error.value = toMessage(cause);
    }
  }

  async function select(id: number): Promise<void> {
    selectedId.value = id;
    try {
      detail.value = await ipc.getClip(id);
    } catch (cause) {
      detail.value = null;
      error.value = toMessage(cause);
    }
  }

  async function paste(id: number, plainText: boolean): Promise<void> {
    try {
      await ipc.pasteClip(id, plainText);
    } catch (cause) {
      error.value = toMessage(cause);
    }
  }

  async function copy(id: number): Promise<void> {
    try {
      await ipc.copyClip(id);
    } catch (cause) {
      error.value = toMessage(cause);
    }
  }

  async function remove(id: number): Promise<void> {
    try {
      await ipc.deleteClip(id);
      await refresh();
    } catch (cause) {
      error.value = toMessage(cause);
    }
  }

  async function togglePinned(clip: ClipSummary): Promise<void> {
    try {
      await ipc.setPinned(clip.id, !clip.pinned);
      await refresh();
    } catch (cause) {
      error.value = toMessage(cause);
    }
  }

  async function enterGroup(groupId: number): Promise<void> {
    parentId.value = groupId;
    await refresh();
  }

  return {
    items,
    groups,
    detail,
    selectedId,
    query,
    mode,
    caseSensitive,
    parentId,
    loading,
    error,
    filter,
    refresh,
    refreshGroups,
    select,
    paste,
    copy,
    remove,
    togglePinned,
    enterGroup,
  };
});
