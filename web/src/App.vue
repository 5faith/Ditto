<script setup lang="ts">
import { computed } from "vue";

import MainView from "./views/MainView.vue";
import QuickPasteView from "./views/QuickPasteView.vue";

// Every Tauri window loads the same bundle; the window label decides the view.
const params = new URLSearchParams(window.location.search);
const view = computed(() => (params.get("window") === "quickpaste" ? "quickpaste" : "main"));
</script>

<template>
  <QuickPasteView v-if="view === 'quickpaste'" />
  <MainView v-else />
</template>
