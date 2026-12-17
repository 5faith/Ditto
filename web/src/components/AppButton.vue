<script setup lang="ts">
import { computed } from "vue";

import { useThemeStore } from "../stores/theme";

/**
 * 按钮壳：SoftClay 主题下渲染官方 `sc-button`，其余主题保持原来的裸 `<button>`。
 * 两种形态的根元素都是 `<button>`，因此 `class` / `@click` / `disabled` 照常透传。
 */
const props = defineProps<{
  variant?: "primary" | "danger";
  small?: boolean;
}>();

const theme = useThemeStore();

const classes = computed(() => {
  if (theme.clay) {
    return [
      "sc-button",
      props.small ? "sc-button--sm" : "",
      props.variant === "primary" ? "sc-button--accent" : "",
      props.variant === "danger" ? "sc-button--danger" : "",
    ];
  }
  return props.variant ? [props.variant] : [];
});
</script>

<template>
  <button :class="classes" type="button">
    <slot />
  </button>
</template>
