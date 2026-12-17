<script setup lang="ts">
import { computed } from "vue";

import { useThemeStore } from "../stores/theme";

/**
 * 下拉框：SoftClay 主题下用官方 `sc-select` 标记 + `data-sc-select`（开合由
 * softclay.js 的事件委托负责，选值回写到 Vue），其余主题保持原生 `<select>`。
 */
const props = defineProps<{
  modelValue: string;
  options: Array<{ value: string; label: string }>;
  ariaLabel?: string;
}>();

const emit = defineEmits<{ (event: "select", value: string): void }>();

const theme = useThemeStore();

const selectedLabel = computed(
  () => props.options.find((option) => option.value === props.modelValue)?.label ?? "",
);
</script>

<template>
  <div v-if="theme.clay" class="sc-select" data-sc-select>
    <button
      class="sc-select__trigger"
      type="button"
      aria-haspopup="listbox"
      aria-expanded="false"
      :aria-label="props.ariaLabel"
    >
      <span class="sc-select__value">{{ selectedLabel }}</span>
      <svg class="sc-icon sc-select__caret" viewBox="0 0 24 24" aria-hidden="true">
        <path d="M6 9l6 6 6-6" />
      </svg>
    </button>
    <ul class="sc-select__panel" role="listbox" hidden>
      <li
        v-for="option in props.options"
        :key="option.value"
        class="sc-select__option"
        role="option"
        :aria-selected="option.value === props.modelValue"
        tabindex="-1"
        @click="emit('select', option.value)"
      >
        {{ option.label }}
      </li>
    </ul>
  </div>
  <select
    v-else
    :value="props.modelValue"
    @change="emit('select', ($event.target as HTMLSelectElement).value)"
  >
    <option v-for="option in props.options" :key="option.value" :value="option.value">
      {{ option.label }}
    </option>
  </select>
</template>
