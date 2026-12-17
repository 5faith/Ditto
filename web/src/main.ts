import { createApp } from "vue";
import { createPinia } from "pinia";

import App from "./App.vue";
import { initI18n } from "./i18n";
import { ipc } from "./ipc/commands";
import { useThemeStore } from "./stores/theme";
import "./styles/main.css";
import "./styles/theme-smartis.css";
import "./styles/smartisan/smartisan.css";
import "./styles/softclay/softclay.css";
import "./styles/theme-softclay.css";

const pinia = createPinia();
createApp(App).use(pinia).mount("#app");

// 主窗口和快速粘贴窗口共用同一份 bundle，只有主窗口需要自己负责显示。
const isQuickPaste = new URLSearchParams(window.location.search).get("window") === "quickpaste";

async function boot(): Promise<void> {
  // Both windows load this bundle, so the persisted theme and language apply
  // everywhere without an extra round trip per view.
  await Promise.all([useThemeStore(pinia).init(), initI18n()]);
  // 窗口在 tauri.conf.json 里是隐藏的：等主题画好再显示，避免闪一下白色标题栏。
  if (!isQuickPaste) {
    try {
      await ipc.showMainWindow();
    } catch {
      // 显示失败时 Rust 侧的兜底计时器仍会打开窗口。
    }
  }
}

void boot();
