<script setup lang="ts">
import { computed } from "vue";

import { useThemeStore } from "../stores/theme";

/**
 * 按钮壳：SoftClay 主题下渲染官方 `sc-button`，smartis 主题下渲染 smartisan-ui 的
 * `s-btn`，其余主题保持原来的裸 `<button>`。
 * 三种形态的根元素都是 `<button>`，因此 `class` / `@click` / `disabled` 照常透传。
 */
const props = defineProps<{
  variant?: "primary" | "danger";
  /** smartis 下用小号 `s-btn--sm`。 */
  small?: boolean;
  /** SoftClay 下用小号 `sc-button--sm`（28px），用于放不下一排默认尺寸的窄行。 */
  dense?: boolean;
}>();

const theme = useThemeStore();

const classes = computed(() => {
  if (theme.clay) {
    // 默认 36px：--sm 是 28px 小尺度，按官方约束只用对称影，抬起感会丢。
    // 只有显式 dense 的窄行才切小号。
    return [
      "sc-button",
      props.dense ? "sc-button--sm" : "",
      props.variant === "primary" ? "sc-button--accent" : "",
      props.variant === "danger" ? "sc-button--danger" : "",
    ];
  }
  if (theme.smartis) {
    return [
      "s-btn",
      props.small ? "s-btn--sm" : "",
      props.variant === "primary" ? "" : props.variant === "danger" ? "s-btn--danger" : "s-btn--outline",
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
