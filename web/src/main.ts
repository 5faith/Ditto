import { createApp } from "vue";
import { createPinia } from "pinia";

import App from "./App.vue";
import { initI18n } from "./i18n";
import { useThemeStore } from "./stores/theme";
import "./styles/main.css";

const pinia = createPinia();
createApp(App).use(pinia).mount("#app");

// Both windows load this bundle, so the persisted theme and language apply
// everywhere without an extra round trip per view.
void useThemeStore(pinia).init();
void initI18n();
