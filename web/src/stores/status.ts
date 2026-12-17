import { defineStore } from "pinia";
import { computed, ref } from "vue";

import { ipc } from "../ipc/commands";
import type { Capability, RepositoryStats } from "../ipc/types";

export const useStatusStore = defineStore("status", () => {
  const capabilities = ref<Capability[]>([]);
  const stats = ref<RepositoryStats | null>(null);
  const monitoring = ref(true);
  const error = ref<string | null>(null);

  const capabilityMap = computed(() => {
    const map = new Map<string, Capability>();
    for (const capability of capabilities.value) {
      map.set(capability.name, capability);
    }
    return map;
  });

  function isSupported(name: string): boolean {
    return capabilityMap.value.get(name)?.supported ?? false;
  }

  function note(name: string): string {
    return capabilityMap.value.get(name)?.note ?? "";
  }

  async function refresh(): Promise<void> {
    try {
      const [caps, repositoryStats] = await Promise.all([
        ipc.capabilities(),
        ipc.repositoryStats(),
      ]);
      capabilities.value = caps;
      stats.value = repositoryStats;
      error.value = null;
    } catch (cause) {
      error.value = String((cause as { message?: string })?.message ?? cause);
    }
  }

  async function setMonitoring(enabled: boolean): Promise<void> {
    monitoring.value = enabled;
    try {
      monitoring.value = await ipc.setMonitoring(enabled);
    } catch (cause) {
      error.value = String((cause as { message?: string })?.message ?? cause);
    }
  }

  return {
    capabilities,
    stats,
    monitoring,
    error,
    capabilityMap,
    isSupported,
    note,
    refresh,
    setMonitoring,
  };
});
