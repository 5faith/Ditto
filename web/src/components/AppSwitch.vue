<script setup lang="ts">
import { useThemeStore } from "../stores/theme";

/**
 * 开关：SoftClay 主题下用官方 `sc-switch`（原生 checkbox + role="switch"），
 * 其余主题保持原来的按钮式开关。两种形态的 DOM 不同，所以根元素由 `v-if` 决定。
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
  <label v-if="theme.clay" class="sc-switch">
    <input
      type="checkbox"
      role="switch"
      :checked="props.checked"
      :aria-label="props.label"
      @change="onCheckboxChange"
    />
    <span class="sc-switch__track"><span class="sc-switch__thumb" /></span>
    <span class="clay-switch-text">{{ props.text }}</span>
  </label>
  <label v-else-if="theme.smartis" class="smartis-switch">
    <input
      type="checkbox"
      class="s-switch"
      :checked="props.checked"
      :aria-label="props.label"
      @change="onCheckboxChange"
    />
    <span class="smartis-switch__text">{{ props.text }}</span>
  </label>
  <button
    v-else
    type="button"
    class="switch"
    :class="{ on: props.checked }"
    role="switch"
    :aria-checked="props.checked"
    @click="emit('change', !props.checked)"
  >
    <span class="track"><span class="knob" /></span>
    <span class="switch-label">{{ props.text }}</span>
  </button>
</template>

<style scoped>
.clay-switch-text {
  margin-left: 8px;
  font-size: 12px;
  font-weight: 500;
  color: var(--sc-ink-2);
}

.sc-switch {
  justify-self: start;
}

/* smartis：官方 s-switch 是裸 input，文字用行内 span 承载 */
.smartis-switch {
  display: inline-flex;
  align-items: center;
  gap: 8px;
  justify-self: start;
  cursor: pointer;
}

.smartis-switch__text {
  font-size: 12px;
  font-weight: 600;
  color: var(--s-text-secondary);
}

.switch {
  display: inline-flex;
  align-items: center;
  gap: 8px;
  justify-self: start;
  padding: 3px 10px 3px 6px;
  border-radius: 999px;
}

.switch .track {
  position: relative;
  width: 32px;
  height: 16px;
  border-radius: 999px;
  background: var(--color-border);
  transition: background 0.15s ease;
}

.switch .knob {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 12px;
  height: 12px;
  border-radius: 50%;
  background: var(--color-surface);
  transition: transform 0.15s ease;
}

.switch.on {
  border-color: var(--color-accent);
}

.switch.on .track {
  background: var(--color-accent);
}

.switch.on .knob {
  transform: translateX(16px);
}

.switch-label {
  font-size: 12px;
  color: var(--color-text-muted);
}

.switch.on .switch-label {
  color: var(--color-accent);
}
</style>
