<script setup lang="ts">
import { ChevronDown, Check } from "@lucide/vue";
import {
  SelectContent,
  SelectIcon,
  SelectItem,
  SelectItemIndicator,
  SelectItemText,
  SelectPortal,
  SelectRoot,
  SelectTrigger,
  SelectViewport,
} from "reka-ui";
import { computed, onUnmounted, ref } from "vue";

import { useThemeStore } from "../stores/theme";

/**
 * 下拉框：
 * - SoftClay → 官方 `sc-select` 标记 + `data-sc-select`（开合由 softclay.js 负责）；
 * - smartis → 官方 `s-btn--outline` 触发 + `s-menu` 面板（本组件自己管开合）；
 * - 其余主题 → Reka UI 的 Select（键盘、焦点、ARIA 由组件库负责）。
 * 三种形态高度与内边距都来自 geometry.css，切换主题时尺寸一致。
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

function onRekaSelect(value: unknown): void {
  if (typeof value === "string") {
    emit("select", value);
  }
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
  <div v-else-if="theme.smartis" ref="root" class="relative min-w-0">
    <button
      class="s-btn s-btn--sm s-btn--outline flex w-full justify-between gap-2"
      type="button"
      aria-haspopup="listbox"
      :aria-expanded="open"
      :aria-label="props.ariaLabel"
      @click="toggle"
    >
      <span class="truncate">{{ selectedLabel }}</span>
      <ChevronDown :size="14" class="shrink-0 text-[var(--s-subtitle-list)]" aria-hidden="true" />
    </button>
    <div
      v-if="open"
      class="s-menu absolute left-0 right-0 top-[calc(100%+4px)] z-30 w-auto shadow-[var(--s-shadow-card)]"
      role="listbox"
    >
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
  <SelectRoot
    v-else
    :model-value="props.modelValue"
    @update:model-value="onRekaSelect"
  >
    <SelectTrigger
      class="flex h-ctl w-full items-center justify-between gap-2 rounded-ctl border border-app-border bg-app-surface px-ctl-px-sm text-body text-app-text transition-colors hover:border-app-accent"
      :aria-label="props.ariaLabel"
    >
      <span class="truncate">{{ selectedLabel }}</span>
      <SelectIcon>
        <ChevronDown :size="14" class="text-app-muted" aria-hidden="true" />
      </SelectIcon>
    </SelectTrigger>
    <SelectPortal>
      <SelectContent
        position="popper"
        :side-offset="4"
        class="z-30 max-h-60 min-w-[var(--reka-select-trigger-width)] overflow-hidden rounded-ctl border border-app-border bg-app-surface p-1 shadow-[var(--shadow-panel)]"
      >
        <SelectViewport>
          <SelectItem
            v-for="option in props.options"
            :key="option.value"
            :value="option.value"
            class="relative flex h-ctl-sm cursor-pointer select-none items-center rounded-[4px] pl-2 pr-6 text-body text-app-text data-[highlighted]:bg-app-surface-alt"
          >
            <SelectItemText>{{ option.label }}</SelectItemText>
            <SelectItemIndicator class="absolute right-1.5 text-app-accent">
              <Check :size="13" :stroke-width="3" />
            </SelectItemIndicator>
          </SelectItem>
        </SelectViewport>
      </SelectContent>
    </SelectPortal>
  </SelectRoot>
</template>
