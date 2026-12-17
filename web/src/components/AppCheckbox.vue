<script setup lang="ts">
import { Check } from "@lucide/vue";
import { CheckboxIndicator, CheckboxRoot } from "reka-ui";

import { useThemeStore } from "../stores/theme";

/**
 * 复选框：
 * - SoftClay → 官方 `sc-check`，smartis → 官方 `s-check`（外观保持不变）；
 * - 其余主题 → Reka UI 的无样式复选框 + Lucide 勾选图标。
 * 复选尺寸由 geometry.css 的 --check-size 统一。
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
  <label
    v-else-if="theme.smartis"
    class="inline-flex cursor-pointer items-center gap-1.5 whitespace-nowrap"
  >
    <input type="checkbox" class="s-check" :checked="props.checked" @change="onChange" />
    <span class="text-meta text-[var(--s-text-secondary)]">{{ props.label }}</span>
  </label>
  <label v-else class="inline-flex cursor-pointer items-center gap-1.5 whitespace-nowrap text-app-muted">
    <CheckboxRoot
      :model-value="props.checked"
      class="grid h-check w-check shrink-0 place-items-center rounded-[3px] border border-app-border bg-app-surface transition-colors data-[state=checked]:border-app-accent data-[state=checked]:bg-app-accent"
      @update:model-value="(value) => emit('change', value === true)"
    >
      <CheckboxIndicator class="text-app-accent-text">
        <Check :size="12" :stroke-width="3" />
      </CheckboxIndicator>
    </CheckboxRoot>
    {{ props.label }}
  </label>
</template>
