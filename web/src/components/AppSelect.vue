<script setup lang="ts">
import { computed, onUnmounted, ref } from "vue";

import { useThemeStore } from "../stores/theme";

/**
 * 下拉框：
 * - SoftClay → 官方 `sc-select` 标记 + `data-sc-select`（开合由 softclay.js 负责）；
 * - smartis → 官方 `s-btn--outline` 触发 + `s-menu` 面板（本组件自己管开合）；
 * - 其余主题 → 原生 `<select>`。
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

/** smartis 的下拉面板开合。 */
const root = ref<HTMLElement | null>(null);
const open = ref(false);

function toggle(): void {
  open.value = !open.value;
}

function choose(value: string): void {
  open.value = false;
  emit("select", value);
}

function onDocumentPointerDown(event: PointerEvent): void {
  if (!open.value) {
    return;
  }
  const target = event.target;
  if (root.value && target instanceof Node && root.value.contains(target)) {
    return;
  }
  open.value = false;
}

document.addEventListener("pointerdown", onDocumentPointerDown, true);
onUnmounted(() => {
  document.removeEventListener("pointerdown", onDocumentPointerDown, true);
});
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
  <div v-else-if="theme.smartis" ref="root" class="smartis-select">
    <button
      class="s-btn s-btn--sm s-btn--outline smartis-select__trigger"
      type="button"
      aria-haspopup="listbox"
      :aria-expanded="open"
      :aria-label="props.ariaLabel"
      @click="toggle"
    >
      <span class="smartis-select__value">{{ selectedLabel }}</span>
      <span class="smartis-select__caret" aria-hidden="true">▾</span>
    </button>
    <div v-if="open" class="s-menu smartis-select__menu" role="listbox">
      <button
        v-for="option in props.options"
        :key="option.value"
        type="button"
        role="option"
        :aria-selected="option.value === props.modelValue"
        @click="choose(option.value)"
      >
        {{ option.label }}
      </button>
    </div>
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

<style scoped>
/* smartis：官方 s-menu 是浮层菜单，这里补齐锚定与宽度，不改它的材质 */
.smartis-select {
  position: relative;
  min-width: 0;
}

.smartis-select__trigger {
  display: flex;
  width: 100%;
  justify-content: space-between;
  gap: 8px;
}

.smartis-select__value {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.smartis-select__caret {
  font-size: 12px;
  line-height: 1;
  color: var(--s-subtitle-list);
}

.smartis-select__menu {
  position: absolute;
  z-index: 30;
  top: calc(100% + 4px);
  left: 0;
  right: 0;
  width: auto;
  box-shadow: var(--s-shadow-card);
}
</style>
