<script setup lang="ts">
import { SwitchRoot, SwitchThumb } from "reka-ui";

import { useThemeStore } from "../stores/theme";

/**
 * 开关：
 * - SoftClay → 官方 `sc-switch`；smartis → 官方 `s-switch`（两者外观保持不变）；
 * - 其余主题 → Reka UI 的无样式开关，皮肤由 Tailwind 工具类给出。
 * 三种形态的长宽都来自 geometry.css 的 --switch-*，切换主题时尺寸不跳动。
 */
const props = defineProps<{
  checked: boolean;
  /** 无可见文字时的无障碍名称。 */
  label: string;
  /** 开关右侧的「开 / 关」文案。 */
  text: string;
}>();

const emit = defineEmits<{ (event: "change", value: boolean): void }>();

const theme = useThemeStore();

function onCheckboxChange(event: Event): void {
  emit("change", (event.target as HTMLInputElement).checked);
}
</script>

<template>
  <label v-if="theme.clay" class="sc-switch justify-self-start">
    <input
      type="checkbox"
      role="switch"
      :checked="props.checked"
      :aria-label="props.label"
      @change="onCheckboxChange"
    />
    <span class="sc-switch__track"><span class="sc-switch__thumb" /></span>
    <span class="ml-2 text-meta font-medium text-[var(--sc-ink-2)]">{{ props.text }}</span>
  </label>
  <label
    v-else-if="theme.smartis"
    class="inline-flex cursor-pointer items-center gap-2 justify-self-start"
  >
    <input
      type="checkbox"
      class="s-switch"
      :checked="props.checked"
      :aria-label="props.label"
      @change="onCheckboxChange"
    />
    <span class="text-meta font-semibold text-[var(--s-text-secondary)]">{{ props.text }}</span>
  </label>
  <label v-else class="inline-flex cursor-pointer items-center gap-2 justify-self-start">
    <SwitchRoot
      :model-value="props.checked"
      :aria-label="props.label"
      class="relative h-switch-h w-switch-w shrink-0 rounded-full bg-app-border transition-colors data-[state=checked]:bg-app-accent"
      @update:model-value="(value) => emit('change', Boolean(value))"
    >
      <SwitchThumb
        class="block h-switch-knob w-switch-knob translate-x-[var(--switch-pad)] rounded-full bg-app-surface shadow-sm transition-transform data-[state=checked]:translate-x-[var(--switch-travel)]"
      />
    </SwitchRoot>
    <span class="text-meta text-app-muted">{{ props.text }}</span>
  </label>
</template>
