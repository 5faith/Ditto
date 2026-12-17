<script setup lang="ts">
import { onMounted, ref, watch } from "vue";

import { ipc } from "../ipc/commands";

const props = defineProps<{ id: number }>();

const source = ref<string | null>(null);

async function load(): Promise<void> {
  source.value = null;
  try {
    source.value = await ipc.clipThumbnail(props.id);
  } catch {
    source.value = null;
  }
}

onMounted(load);
watch(() => props.id, load);
</script>

<template>
  <img v-if="source" :src="source" alt="" />
</template>

<style scoped>
img {
  display: block;
  max-width: 100%;
  object-fit: contain;
  border: 1px solid var(--color-border);
  border-radius: var(--radius-sm);
  background: var(--color-surface-alt);
}
</style>
