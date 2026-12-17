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
  small?: boolean;
}>();

const theme = useThemeStore();

const classes = computed(() => {
  if (theme.clay) {
    // SoftClay 的 --sm 是 28px 小尺度，按官方约束只用对称影（不带方向），
    // 抬起感会丢掉；桌面端统一用默认 36px，和官方按钮示例一致。
    return [
      "sc-button",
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
