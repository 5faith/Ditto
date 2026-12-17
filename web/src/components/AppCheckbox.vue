<script setup lang="ts">
import { useThemeStore } from "../stores/theme";

/**
 * 复选框：SoftClay 主题下用官方 `sc-check`，其余主题保持原来的裸 checkbox。
 */
const props = defineProps<{
  checked: boolean;
  label: string;
}>();

const emit = defineEmits<{ (event: "change", value: boolean): void }>();

const theme = useThemeStore();

function onChange(event: Event): void {
  emit("change", (event.target as HTMLInputElement).checked);
}
</script>

<template>
  <label v-if="theme.clay" class="sc-check">
    <input type="checkbox" :checked="props.checked" @change="onChange" />
    <span class="sc-check__box" />
    <span class="sc-check__text">{{ props.label }}</span>
  </label>
  <label v-else-if="theme.smartis" class="smartis-check">
    <input type="checkbox" class="s-check" :checked="props.checked" @change="onChange" />
    <span class="smartis-check__text">{{ props.label }}</span>
  </label>
  <label v-else class="checkbox">
    <input type="checkbox" :checked="props.checked" @change="onChange" />
    {{ props.label }}
  </label>
</template>

<style scoped>
.checkbox {
  display: flex;
  align-items: center;
  gap: 4px;
  color: var(--color-text-muted);
  white-space: nowrap;
}

.smartis-check {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  cursor: pointer;
  white-space: nowrap;
}

.smartis-check__text {
  font-size: 12px;
  color: var(--s-text-secondary);
}
</style>
