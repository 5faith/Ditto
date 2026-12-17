<script setup lang="ts">
import { tv } from "tailwind-variants";
import { computed } from "vue";

import { useThemeStore } from "../stores/theme";

/**
 * 按钮壳：
 * - SoftClay → 官方 `sc-button`，smartis → 官方 `s-btn`（外观保持不变）；
 * - 其余主题 → 本文件里用 tailwind-variants 定义的变体（尺寸来自 geometry.css）。
 */
const props = defineProps<{
  variant?: "primary" | "danger";
  /** 小号按钮：三套外观统一用 --ctl-h-sm 这一档高度。 */
  small?: boolean;
  /** 早期为 SoftClay 追加的参数，等同于 `small`。 */
  dense?: boolean;
}>();

const theme = useThemeStore();

/** 深浅主题的按钮变体：尺寸与皮肤都由 token / 颜色别名给出。 */
const variants = tv({
  base: "inline-flex items-center justify-center gap-1.5 whitespace-nowrap",
  variants: {
    variant: {
      default: "",
      primary: "border-app-accent bg-app-accent text-app-accent-text",
      danger: "text-app-danger",
    },
    size: {
      md: "h-ctl px-ctl-px text-body",
      sm: "h-ctl-sm px-ctl-px-sm text-meta",
    },
  },
  defaultVariants: { variant: "default", size: "md" },
});

const classes = computed(() => {
  const small = props.small || props.dense;
  if (theme.clay) {
    return [
      "sc-button",
      small ? "sc-button--sm" : "",
      props.variant === "primary" ? "sc-button--accent" : "",
      props.variant === "danger" ? "sc-button--danger" : "",
    ];
  }
  if (theme.smartis) {
    return [
      "s-btn",
      small ? "s-btn--sm" : "",
      props.variant === "primary" ? "" : props.variant === "danger" ? "s-btn--danger" : "s-btn--outline",
    ];
  }
  return variants({ variant: props.variant ?? "default", size: small ? "sm" : "md" });
});
</script>

<template>
  <button :class="classes" type="button">
    <slot />
  </button>
</template>
