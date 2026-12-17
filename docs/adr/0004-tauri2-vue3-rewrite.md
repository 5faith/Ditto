# ADR-0004: 采用 Tauri 2 + Vue 3 全量重写（Rust 后端）

- 状态：已接受
- 日期：2026-12-17
- 关联：`docs/跨平台改造需求分析-Rust-Vue.md`；取代 [ADR-0001](0001-ui-framework-qt6.md)

## 背景

RDitto 已从 Windows MFC 迁移到 C++17 + Qt 6 Widgets 跨平台实现（v4.0.2，`core/` / `platform/` / `ui/` / `app/`）。继续演进面临两个问题：

- Qt Widgets 的样式与交互迭代成本高，复杂列表、主题、动效实现受限。
- 系统集成、网络、并发等长期驻留模块缺少内存安全保证，且 Qt 运行时带来打包体积与 LGPL 合规负担。

需求分析 [跨平台改造需求分析-Rust-Vue.md](../跨平台改造需求分析-Rust-Vue.md) 据此重新定义了目标形态。

## 决策

1. **应用框架**：Tauri 2。Rust 进程承载全部系统集成与数据能力，Vue 3 + TypeScript 前端运行在系统 WebView 中，二者通过 Tauri IPC（命令 + 事件）通信。
2. **Rust 分层**（crate 边界强制隔离，对应现有分层）：
   - `crates/rditto-core`：平台无关（Clip 模型、格式聚合、SQLite 仓储、搜索、配置、加密、主题/语言、二维码）。
   - `crates/rditto-platform`：`ClipboardBackend` / `HotkeyManager` / `TrayIcon` / `PasteInjector` / `WindowTracker` / `Paths` / `AutoStart` / `SecretStore` / `Network` 的 win32 / macos / x11 / headless 实现。
   - `crates/rditto-sync`：局域网同步。
   - `src-tauri/`：应用入口、窗口、托盘、热键注册、IPC 命令与状态。
3. **前端**：Vue 3 + TypeScript + Vite + Pinia；主窗口、快速粘贴窗（独立置顶窗）、设置页均为前端视图；主题 XML 解析结果转为 CSS 变量，语言 XML 转为 `vue-i18n` 消息表。
4. **数据兼容**：继续使用同一份 `RDitto.db`（schema、索引、触发器不变）与 `RDitto.ini`（节/键名不变）；加密密文格式（AES-256-CBC + SHA-256 校验 + 100000 轮 ECB 密钥变换）保持字节兼容。
5. **构建与发布**：Cargo workspace + pnpm + Tauri bundler；三平台矩阵与标签触发的 draft Release 沿用 ADR-0003；C++/Qt 流水线在切换完成前并行保留。
6. **版本号**：改为单一真源（`Cargo.toml` workspace `version` / `tauri.conf.json`），前端「关于」通过命令读取，不再多处手改。

## 后果

- 视图层需完全重写（Vue 组件替代 Qt 窗口与对话框），旧 Qt UI 代码在切换完成后下线。
- 新增 WebView 运行时依赖与相应风险：常驻内存、快速粘贴窗首帧延迟、Linux WebKitGTK 渲染与输入法差异、大对象 IPC 传输开销（见需求文档第 10 节）。
- 前端不得直接触碰系统 API；所有能力经 IPC 命令，且命令返回结构化错误。
- ChaiScript 无 Rust 等价实现，脚本能力需另行选型或降级（待确认问题 Q2）。
- Windows 构建必须依赖 MSVC 工具链与 WebView2 运行时；Linux 需 `webkit2gtk-4.1`、`libayatana-appindicator3`、`libxdo`；macOS 使用 WKWebView。
- 旧 Windows Addin DLL 插件不兼容 Rust 版本，需重新设计插件机制或明确放弃（待确认问题 Q3）。
- CI 需同时准备 Rust、Node/pnpm 与三平台原生依赖；在 C++ 流水线关停前并行运行两套构建。
