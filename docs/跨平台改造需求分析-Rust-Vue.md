# RDitto Rust + Vue 重写需求分析文档

> **文档定位**：本文档以现有 C++/Qt 6 跨平台实现（v4.0.2，2026-12-17 基线）为参照，重新定义 RDitto 采用 **Rust 后端 + Vue 3 前端（Tauri 2）** 全量重写所需的产品与技术需求。
> 旧文档 [跨平台改造需求分析.md](./跨平台改造需求分析.md) 及其 ADR-0001（Qt 6 选型）保留为历史基线，UI 技术选型以本文档为准。

| 项目 | 内容 |
| --- | --- |
| 文档名称 | RDitto Rust + Vue 重写需求分析 |
| 文档版本 | v1.0（草案） |
| 编写日期 | 2026-12-17 |
| 参照基线 | `master` @ `fa88803`（v4.0.2，C++17 + Qt 6 Widgets） |
| 适用对象 | 产品负责人、架构师、Rust 开发、前端开发、测试、运维/发布 |
| 关联文档 | `docs/跨平台改造需求分析.md`、`docs/adr/0001-ui-framework-qt6.md`、`docs/adr/0002-cross-platform-architecture.md`、`docs/adr/0003-platform-matrix-versioning-release.md`、`.scratch/cross-platform-transformation/spec.md` |

---

## 1. 背景与目标

### 1.1 项目背景

RDitto 是本地优先的剪贴板管理器，当前版本已完成从 Windows MFC 到跨平台架构的迁移，技术形态为：

- `core/`：平台无关核心（Clip 模型、格式聚合、SQLite 访问、搜索、配置、加密、主题/语言解析、脚本、二维码），C++17。
- `platform/`：平台抽象层（PAL）与 Windows / macOS / Linux X11 / Headless 实现，接口为 `IClipboard`、`IHotkeyManager`、`ITrayIcon`、`IPasteInjector`、`IWindowTracker`、`IPaths`、`IAutoStart`、`INetwork`、`ISecretStore`、`SyncServer`。
- `ui/` + `app/`：Qt 6 Widgets 桌面界面（主窗口、快速粘贴窗、设置窗）与应用入口。
- 构建：CMake 3.24+；测试：CTest（7 个测试可执行文件 + `x11_smoke.sh`）；打包：Inno Setup / WiX（Windows）、`sign-and-package.sh`（macOS）、AppImage / deb / rpm / portable（Linux）。

### 1.2 重写动因

1. **UI 迭代成本**：Qt Widgets 自绘列表与主题能力有限，样式与交互改动需改 C++，深浅色、动效、复杂列表（虚拟滚动、富文本预览）成本高。
2. **语言栈收敛**：期望以 Rust 覆盖系统集成与数据层，以 Vue 3 + TypeScript 承担界面，前后端边界清晰、类型可共享（IPC 契约自动生成）。
3. **安全与稳定性诉求**：依赖内存安全语言降低剪贴板监听、网络同步、并发写入等长期驻留模块的崩溃与越界风险。
4. **依赖体积**：去掉 Qt 运行时（`macdeployqt` 打包体积、LGPL 动态链接合规负担），复用系统 WebView。

### 1.3 重写目标

1. **功能平移**：现有 v4.0.2 全部用户可见能力在 Rust + Vue 版本上可用，Windows 体验不回退。
2. **数据零丢失**：首次启动把旧 `Ditto.db` / `Ditto.ini` 迁移为 `RDitto.db` / `RDitto.ini`（复制，旧文件保留）；schema 与配置语义不变。
3. **架构对等**：保留「核心层 / 平台层 / UI 层」分层，Rust workspace 内以 crate 边界强制隔离，前端不直接触碰系统 API。
4. **三平台交付**：Windows x64、macOS（arm64 / x86_64）、Linux x64（X11 基线）构建、打包、签名流程与现有发布节奏对齐。
5. **本地优先不变**：无登录、无云、无遥测；局域网同步默认关闭。

### 1.4 非目标（本文档不解决）

- 不新增产品功能（不做云同步、账号、移动端、AI 能力）。
- 不改变数据库 schema 语义、加密密文格式、剪贴板格式命名（`CF_UNICODETEXT` 等保持与旧库一致）。

---

## 2. 现状基线与重写范围

### 2.1 现有关键资产盘点

| 资产 | 位置 | 重写处置 |
| --- | --- | --- |
| Clip 数据模型 | `core/include/rditto/core/clip.h` | 1:1 映射为 Rust `struct Clip`，字段名与类型保持（`i64`、`f64`、`u32`） |
| 剪贴板格式模型 | `core/.../clip_format.h`（`FormatMap = map<string, vector<uint8_t>>`） | 映射为 `BTreeMap<String, Vec<u8>>`，格式常量字符串不改 |
| SQLite 数据访问 | `core/.../clip_repository.h`、`database.*`、`core/third_party/sqlite3mc` | 复用 sqlite3mc 源码（`cc` crate 编译）或 rusqlite + SQLCipher feature；schema 与触发器不变 |
| 搜索 | `core/.../search.h`（plain / wildcard / regex） | 正则用 `regex` crate，通配符编译为正则，语义与现实现对齐 |
| 配置 | `core/.../config.h`（INI，键名沿用） | 保留 INI 文件与节/键名，Rust 侧实现同语义读写 |
| 加密 | `core/.../crypto.h`（AES-256-CBC + SHA-256 头/内容校验） | 用 `aes`+`cbc`+`sha2` 复现密文格式，必须与 C++ 版互通 |
| 主题 / 语言 | `core/.../theme.h`、`language.h`、`resources/Themes`、`resources/Language` | XML 解析迁 Rust（`quick-xml`），前端消费主题变量与语言字典 |
| 脚本 | `core/.../script.h`（ChaiScript，`text` 变量 + `rdittoTrim/rdittoToUpper/rdittoToLower/rdittoReplaceAll`） | **无直接对应**，需选型替代（见 Q2），首期可降级为禁用 + 明确提示 |
| 二维码 | `core/.../qr.h` | 用 `qrcode` crate 生成，前端渲染 |
| PAL 接口 | `platform/include/rditto/platform/*.h`（9 个接口 + `SyncServer`） | 收敛为 `rditto-platform` crate 的 trait 集合 |
| Qt UI | `ui/src/*.cpp`（主窗口 / 快速粘贴 / 设置 / `AppService`） | 拆为 Vue 页面 + Rust 命令层，`AppService` 职责下沉到 Rust `AppState` |
| 打包脚本 | `packaging/windows/rditto.iss`、`rditto.wxs`、`packaging/macos/sign-and-package.sh`、`packaging/linux/*` | 由 Tauri bundler + 保留的签名脚本替代（见第 8 节） |
| CI | `.github/workflows/build.yml`、`pull_request.yml`、`build-and-release.yml` | 新增 Rust/Node 工具链步骤，原 C++ 流水线保留至切换完成 |

### 2.2 范围之内

1. Rust workspace 全量实现：核心数据层、平台集成层、同步层、Tauri 命令层。
2. Vue 3 + TypeScript 前端全量实现：主窗口、快速粘贴窗、设置页、托盘菜单交互、状态管理、主题与多语言。
3. 数据与配置双向兼容：`RDitto.db`、`RDitto.ini`、语言包 / 主题 XML、导入导出 XML。
4. 三平台构建、打包、签名、draft Release 流水线迁移。
5. 测试体系：Rust 单元/契约测试、前端组件测试、三平台手工验收清单。
6. 上线策略：与 C++ 版并行期、数据回滚预案、文档与 AGENTS.md 更新。

### 2.3 范围之外（首期）

1. 云同步、账号体系、遥测、崩溃上报（如需崩溃收集，须单独立项并默认关闭）。
2. 移动端与 Web 端。
3. 旧 Windows Addin DLL（C++ 导出 ABI）二进制兼容。
4. Wayland 原生会话下全局剪贴板监听与输入注入的完整能力保证。
5. Homebrew / Flathub / winget / Chocolatey 等对等分发渠道。
6. Qt/C++ 版的功能新增（进入维护冻结，仅修严重缺陷）。

---

## 3. 目标技术架构（需求约束）

### 3.1 总体形态

采用 **Tauri 2**：Rust 进程承载全部系统集成与数据能力，Vue 3 前端运行在系统 WebView 中，二者通过 Tauri IPC（命令 + 事件）通信。

```
┌──────────────────────────────┐        ┌─────────────────────────────┐
│ WebView（Vue 3 + TS + Vite） │  IPC   │ Rust（Tauri 2 应用进程）     │
│ 主窗口 / 快速粘贴窗 / 设置    │◄──────►│ commands + events + AppState │
└──────────────────────────────┘        └───────────┬─────────────────┘
                                                    │ crate 依赖
                                    ┌───────────────┴───────────────┐
                                    │ rditto-core（平台无关）          │
                                    │ rditto-platform（trait + 三平台）│
                                    │ rditto-sync（局域网同步）        │
                                    └───────────────────────────────┘
```

**硬约束**：

1. `rditto-core` 不得依赖操作系统 API、Tauri 或前端。
2. 前端不得直接读写文件、注册表、剪贴板；一切经命令层，命令参数与返回值必须有明确 Schema。
3. 常驻采集、热键回调、同步服务运行在 Rust 侧，不依赖 WebView 存活（窗口关闭后仍工作，与现版本一致）。
4. 数据库写入串行化：单连接 + 写事务，避免 WebView 侧并发命令造成 `database is locked`。

### 3.2 Rust 侧 crate 划分

| crate / 模块 | 职责 | 对应现状 |
| --- | --- | --- |
| `crates/rditto-core` | `Clip`/`ClipFormat` 模型、格式聚合与转换（UTF-16LE、DROPFILES、PNG/DIB）、CRC32、去重、搜索（plain/wildcard/regex）、SQLite 仓储、配置模型、加密、语言/主题解析、二维码 | `core/` |
| `crates/rditto-platform` | `ClipboardBackend`、`HotkeyManager`、`TrayIcon`、`PasteInjector`、`WindowTracker`、`Paths`、`AutoStart`、`SecretStore`、`Network` trait；`win32` / `macos` / `x11` / `headless` 实现 | `platform/` |
| `crates/rditto-sync` | 局域网发现、文本/文件收发、端口与开关配置 | `platform` 内 `sync_service.*`、`network.*` |
| `src-tauri/` | 应用入口、窗口管理、托盘、全局热键注册、IPC 命令、事件广播、错误映射、单实例 | `app/main.cpp`、`ui/src/app_service.cpp`、`application.cpp` |

**平台集成候选实现（需 PoC 验证，非强制锁定）**：

| 能力 | 候选方案 | 需自研的部分 |
| --- | --- | --- |
| 剪贴板读写 | `arboard`（文本/HTML/图片/文件列表） | 自定义格式、Windows 剪贴板监听（`AddClipboardFormatListener`）、macOS `changeCount` 轮询、X11 XFixes 事件 |
| 全局热键 | `global-hotkey` crate（Windows `RegisterHotKey` / macOS Carbon / X11 `XGrabKey`） | 冲突检测、热键字符串格式与现有配置兼容 |
| 托盘 / 菜单栏 | Tauri 2 `tray-icon`（Linux 需 `libayatana-appindicator`） | Linux 无托盘宿主时的降级提示 |
| 自动粘贴 / 输入注入 | `enigo`（Win `SendInput` / macOS `CGEventPost` / X11 XTest） | macOS 辅助功能权限检测与引导、Wayland 能力检测 |
| 前台窗口跟踪 | `windows` crate、`objc2`/`NSWorkspace`、`x11rb`（`_NET_ACTIVE_WINDOW`） | Windows 前台锁问题的 `AttachThreadInput` 绕过、焦点记录时序 |
| 路径 | `directories` crate | 与现有 `%APPDATA%` / `Application Support` / XDG 路径完全一致 |
| 开机自启 | Tauri `autostart` 插件或 `auto-launch` | 与现有注册表 Run / LaunchAgents / XDG `.desktop` 行为一致 |
| 密钥存储 | `keyring` crate（DPAPI / Keychain / Secret Service） | 现有「受限权限文件」回退路径的兼容读取 |
| SQLite | `rusqlite`（bundled）或 `cc` 编译 `sqlite3mc` | 加密库兼容、`RDitto.db` 升级逻辑 |
| 主题/语言 XML | `quick-xml` | 映射为前端 CSS 变量与 `vue-i18n` 消息表 |

> 说明：以上 crate 与插件名称仅供评估，版本与维护状态需在 M0 阶段锁定并写入 ADR。

### 3.3 前端结构（Vue 3 + TypeScript）

| 模块 | 内容 | 对应现状 |
| --- | --- | --- |
| `web/src/views/MainView` | 历史列表（虚拟滚动）、搜索框、分组树、预览面板、工具栏、状态栏 | `ui/src/main_window.cpp` |
| `web/src/views/QuickPasteView` | 独立无边框、置顶、键盘驱动的快速粘贴列表 | `ui/src/quick_paste_dialog.cpp` |
| `web/src/views/SettingsView` | 常规 / 复制缓冲区 / 快捷键 / 快速粘贴 / 类型与格式 / 好友 / 统计 / 工具 / 关于 | `ui/src/settings_dialog.cpp` |
| `web/src/stores/*` | Pinia：`clips`、`filters`、`settings`、`status`、`capabilities` | `AppService` 信号槽 |
| `web/src/composables` | IPC 封装、键盘快捷键、主题注入、i18n 切换、虚拟滚动 | Qt 事件处理 |
| `web/src/ipc` | 由 Rust 侧类型生成的命令契约（`specta`/`tauri-specta` 或手写 `.d.ts` + 校验） | 无对应 |

**前端硬约束**：

1. 快速粘贴窗首帧显示目标 ≤ 150 ms（窗口预热 + 数据预取，见 NFR-01）。
2. 列表按需分页（建议每页 100 条）拉取，禁止一次性加载全库。
3. 富文本与图片预览：HTML 在 `sandbox` iframe 内渲染并禁止脚本；图片经自定义协议/`asset` 读取，禁止 base64 走命令通道传输大图。
4. 所有用户可见字符串走 i18n，不硬编码中文或英文。

### 3.4 前端与后端的职责边界

| 关注点 | Rust 侧 | Vue 侧 |
| --- | --- | --- |
| 剪贴板采集与格式判定 | 全部 | 仅接收「历史已变更」事件 |
| 搜索与过滤 | 全部（含正则/通配符） | 仅传查询串与模式枚举、渲染结果 |
| 排序、去重、上限裁剪 | 全部 | 不参与 |
| 主题解析 | XML → 主题 token | token → CSS 变量 |
| 语言包 | XML → `{key: text}` 字典 | 字典注入 `vue-i18n` |
| 平台能力与限制说明 | `capabilities()` 命令返回 `{supported, note}` | 禁用/隐藏控件 + 提示文案 |
| 自动粘贴 | 全部（含权限检测） | 触发命令 + 权限引导弹层 |

---

## 4. 功能需求

优先级：**P0** 首期必须；**P1** 重要、可迭代；**P2** 可选。

| 编号 | 需求 | 说明 | 平台差异/约束 | 优先级 |
| --- | --- | --- | --- | --- |
| FR-01 | 剪贴板监听与采集 | 采集文本、Unicode、HTML、RTF、图片、文件列表、自定义格式；忽略规则与来源过滤 | Win32 监听器 / macOS `changeCount` / X11 XFixes；Wayland 受限并提示 | P0 |
| FR-02 | 历史记录管理 | 列表、搜索（plain/wildcard/regex）、分组、置顶、删除、去重、数量与体积上限、导入导出 | 与现版本行为一致；Schema 不变 | P0 |
| FR-03 | 快速粘贴窗 | 全局热键呼出/隐藏，键盘导航、回车粘贴、Esc 关闭，失焦自动隐藏 | 置顶无边框窗；macOS 需 panel 语义避免抢焦点；Wayland 热键受限 | P0 |
| FR-04 | 粘贴执行 | 写回剪贴板 + 可选自动粘贴到前一个应用；纯文本粘贴；格式选择 | macOS 辅助功能授权；Linux X11 XTest；Wayland 降级为仅写剪贴板 | P0 |
| FR-05 | 托盘 / 菜单栏常驻 | 托盘图标与菜单（打开、设置、快速粘贴、暂停采集、退出），点击行为可配置 | Linux 需 AppIndicator 支持，缺失时降级并提示 | P0 |
| FR-06 | 存储与路径 | `RDitto.db` 兼容读写、可自定义路径、WAL、损坏检测与备份 | 三平台路径规范一致 | P0 |
| FR-07 | 设置 | 9 个设置分页语义与键名保持；保存即时生效（热键、同步、自动粘贴） | 前端表单 + 命令校验 | P0 |
| FR-08 | 主题与多语言 | 复用现有主题/语言 XML；跟随系统深浅色；HiDPI 与缩放 | 主题 token → CSS 变量；WebView 缩放策略需验收 | P1 |
| FR-09 | 多剪贴板（复制缓冲区） | 多组并行剪贴板，快捷键切换与粘贴 | 与平台无关 | P1 |
| FR-10 | 登录自启 | 选项开关，三平台实现 | 注册表 Run / LaunchAgents / XDG autostart | P1 |
| FR-11 | 加密与密钥 | 沿用 AES-256-CBC + SHA-256 格式；密钥经平台安全存储 | 必须与 C++ 版密文互通（对拍测试） | P0 |
| FR-12 | 局域网同步 | 默认关闭；开启后收发文本与文件 | 端口/防火墙提示；实现于 `rditto-sync`。**首期不实现**（ADR-0005） | P3 |
| FR-13 | 脚本能力 | ChaiScript 的替代方案（选型见 Q2），或首期禁用并提示 | 旧脚本不保证兼容。**首期不实现**（ADR-0005） | P3 |
| FR-14 | 辅助工具 | 统计、二维码、`mailto:` 发送、导入导出 | 依赖系统默认程序 | P2 |
| FR-15 | 前端交互规范 | 一致的快捷键映射（Ctrl/Cmd）、焦点可视化、键盘可达、空态/错误态、加载骨架 | `Cmd`/`Ctrl` 平台替换 | P0 |
| FR-16 | 能力与限制提示 | 三平台能力矩阵由 Rust 上报，UI 据此禁用功能并给出可操作说明 | 覆盖 Wayland、无托盘、无辅助功能权限 | P0 |
| FR-17 | 单实例与窗口恢复 | 二次启动聚焦既有实例；主窗口关闭后驻留托盘 | 现有行为保持一致 | P0 |

### 4.1 降级与错误处理要求

1. 平台能力缺失（Wayland 采集/注入、Linux 托盘、macOS 未授权）时：功能不可用但应用可用，UI 明确说明原因与替代路径。
2. 数据库打开失败或损坏：给出可恢复路径（备份副本、只读模式、重建空库），不得静默清空。
3. IPC 命令失败统一返回结构化错误（`code` + `message` + 可操作建议），前端展示为可读提示，不暴露原始异常。
4. WebView 崩溃或白屏需有兜底：记录日志并提供「重启界面」入口；Rust 侧采集不受影响。

---

## 5. 非功能需求

| 编号 | 类别 | 需求 |
| --- | --- | --- |
| NFR-01 | 性能 | 冷启动到托盘可用；快速粘贴窗首帧 ≤ 150 ms；万级记录搜索键入响应 ≤ 100 ms（首屏分页）；大图/大文本不阻塞 UI；空闲 CPU 占用与现版本同量级。 |
| NFR-02 | 内存 | 常驻内存不得显著劣于 Qt 版（建议基线：主窗口隐藏时整机增量 ≤ +80 MB，作为切换门槛，具体值由 Q6 确认）。 |
| NFR-03 | 稳定性 | 连续运行 72 小时无内存增长与句柄泄漏；监听/热键/托盘 IPC 断连可自愈；窗口重建后状态一致。 |
| NFR-04 | 安全 | 禁止前端加载远程内容；CSP 严格；命令白名单 + 参数校验；剪贴板数据仅本地流转；同步默认关闭且需显式配置；日志脱敏（不落剪贴板明文）。 |
| NFR-05 | 数据兼容 | 旧 `RDitto.db` 与 `RDitto.ini` 可直接使用；C++ 版与 Rust 版交替打开不破坏结构；加密密文双向可解。 |
| NFR-06 | 可维护性 | crate 边界清晰、无循环依赖；核心逻辑有单元测试；IPC 契约单一来源（类型生成而非手抄）；平台差异集中在 `rditto-platform`。 |
| NFR-07 | 国际化 / 无障碍 | 保留 XML 语言包；键盘操作全覆盖；WebView 内提供 aria 语义与焦点管理（相对 Qt 版为改进项）。 |
| NFR-08 | 外观适配 | 系统深浅色跟随、HiDPI 缩放、各平台窗口行为（菜单栏、快捷键、红绿灯按钮）符合平台习惯。 |
| NFR-09 | 分发 | 三平台可安装包 + Windows 便携 ZIP；体积预算见 Q6；签名与公证流程不回退。 |
| NFR-10 | 可观测性 | 结构化日志（分级、滚动、可导出），便于用户反馈问题；不含剪贴板内容。 |
| NFR-11 | 工程规范 | `cargo fmt` / `clippy -D warnings` / `prettier` / `eslint` 纳入 CI；保留 GPL-3.0 与版权声明。 |

---

## 6. 数据与配置兼容要求

1. **数据库**：schema、表名（`Main` / `Data` / `Types` / `CopyBuffers` / `MainDeletes`）、触发器、`CRC` 去重语义不变；Rust 侧打开旧库时执行与现版本一致的升级检查。
2. **格式存储**：`CF_UNICODETEXT` 继续以 UTF-16LE 字节存储；`CF_HDROP` 继续使用 Windows `DROPFILES` 布局；图片同时支持 `CF_DIB` 与 `PNG`，跨平台转换规则保持。
3. **配置**：`RDitto.ini` 的节名/键名与语义完全保留，读写不得丢未知键（前端未知字段应原样回写）。Windows 旧版注册表读取逻辑可在首期保留只读导入。
4. **加密**：算法、IV/头格式、校验方式与现版本一致；密钥经 `SecretStore` 管理，回退路径（0600 文件）需能读取 C++ 版写入的密钥文件。
5. **主题 / 语言**：现有 XML 结构不改；主题解析产物改为前端可消费的 token 字典，缺省 token 有回退值。
6. **导入导出**：XML 导入导出格式与现版本互通，可用于 C++↔Rust 数据迁移验证。

---

## 7. 构建、CI 与发布需求

### 7.1 工具链

| 环节 | 现状 | 目标 |
| --- | --- | --- |
| 编译 | CMake + C++17 + Qt 6.7.2 | Rust stable（锁定 `rust-toolchain.toml`）+ Node 20 + pnpm（锁定 `packageManager`） |
| UI 构建 | Qt 资源 | Vite 构建产物嵌入 Tauri |
| 测试 | CTest 7 个目标 | `cargo test`（core/platform 契约/frontend smoke）、`vitest`；保留现有验收清单迁移 |
| 打包 | Inno Setup / WiX / AppImage / deb / rpm / dmg | Tauri bundler：`nsis` + `msi`、`dmg`（arm64/x86_64）、`appimage` + `deb`（rpm 视 Q10） |

### 7.2 工作流改造

1. **并行期**：`build.yml` / `pull_request.yml` / `build-and-release.yml` 中的 C++ 任务保留；新增 Rust + Vue 任务（可先为独立 workflow，再合并）。
2. **矩阵**：`windows-latest`（x64）、`macos-latest`（`aarch64-apple-darwin`、`x86_64-apple-darwin`）、`ubuntu-22.04`（x64）。
3. **Linux 依赖**：`libwebkit2gtk-4.1-dev`、`libayatana-appindicator3-dev`、`librsvg2-dev`、`libxdo-dev`（XTest 注入）、`libssl-dev`、`patchelf`。
4. **Windows**：WebView2 采用系统运行时（不内嵌 fixed version），安装包含 WebView2 bootstrapper 兜底；签名继续走 SignPath（对 exe / msi 再签名）。
5. **macOS**：`codesign` + `notarytool` 公证，沿用现有 secrets（`MACOS_NOTARY_*`）；双架构分别产出或产出 universal（见 Q4）。
6. **发布**：标签 `vX.Y.Z` 触发，创建 draft Release，产物命名沿用 `RDitto-<version>-<platform>-<arch>.<ext>`，附 SHA256。
7. **PR 校验**：三平台 `cargo check`/`clippy` + `vitest` + Tauri 构建（Debug 可接受）。

### 7.3 版本号单一来源

现状需手工同步 `CMakeLists.txt`、`ui/src/settings_dialog.cpp`、`packaging/windows/rditto.iss`、`docs/adr/0003-*.md`。重写后要求：

- 唯一真源：`Cargo.toml`（workspace `version`）或 `tauri.conf.json` 的 `version`，其余位置引用生成；
- 前端「关于」页通过命令读取版本，不再硬编码；
- `AGENTS.md` 的版本升级流程同步改写。

### 7.4 目标仓库结构

```
crates/rditto-core/          # 平台无关核心
crates/rditto-platform/      # PAL trait + win32/macos/x11/headless
crates/rditto-sync/          # 局域网同步
src-tauri/                  # Tauri 应用：命令、窗口、托盘、热键
web/                        # Vue 3 + TS + Vite
resources/                  # Language / Themes（保留）
tests/                      # 跨 crate 集成与契约测试
packaging/                  # 保留签名脚本；安装包改由 Tauri bundler 生成
docs/                       # 需求、ADR、平台差异矩阵
```

---

## 8. 三平台能力与限制矩阵

| 能力 | Windows | macOS | Linux（X11） | Linux（Wayland） |
| --- | --- | --- | --- | --- |
| 剪贴板监听 | `AddClipboardFormatListener` | `NSPasteboard changeCount` 轮询 | XFixes | 受限，需 compositor 扩展/Portal |
| 剪贴板格式 | `CF_*` / 自定义 | NSPasteboard / UTType | MIME / targets | 同上，受协议限制 |
| 全局热键 | `RegisterHotKey` | Carbon `RegisterEventHotKey` | `XGrabKey` | 受限 |
| 托盘 | `Shell_NotifyIcon`（Tauri `tray-icon`） | `NSStatusItem` | StatusNotifierItem / AppIndicator | 同左，取决于桌面环境 |
| 自动粘贴 | `SendInput` + 前台窗口技巧 | `CGEventPost` + 辅助功能权限 | XTest | 通常不可用，降级为仅写剪贴板 |
| 自启动 | 注册表 Run | LaunchAgents | XDG autostart | 同左 |
| 前端渲染 | WebView2（Chromium） | WKWebView | WebKitGTK 4.1 | 同左 |
| 打包 | NSIS / MSI + Portable ZIP | DMG / ZIP（签名 + 公证） | AppImage / deb（+rpm） | 同左 |

**约束**：Linux 首期以 X11 会话为基线（含 XWayland）；WebKitGTK 版本差异导致的渲染与输入法问题必须在验收清单中覆盖（见第 10 节风险）。

---

## 9. 里程碑

> 仅为阶段划分，不含时间估算；每个里程碑需有可验证交付物。

| 里程碑 | 目标 | 主要交付物 |
| --- | --- | --- |
| M0 选型与 ADR | 确认 Tauri 2 + Vue 3 方案、依赖 crate、脚本替代、数据兼容边界 | ADR-0004（Tauri 2 + Vue 3）、ADR-0005（脚本/插件策略）；平台矩阵与体积/内存预算确认 |
| M1 Rust 核心层 | 移植 Clip 模型、格式转换、SQLite 仓储、搜索、配置、加密、主题/语言解析 | `rditto-core` 单测通过；与 C++ 版对拍：同一 `RDitto.db` 读写一致、密文互解 |
| M2 平台层与 Tauri 壳 | PAL trait + 三平台实现 + headless；Tauri 窗口、托盘、热键、单实例 | 采集→入库→托盘→热键呼出 MVP；三平台可运行 |
| M3 前端功能全量 | 主窗口、快速粘贴窗、设置 9 页、主题/语言、多缓冲、富文本与图片预览 | 功能清单逐项可用；键盘可达与空态/错误态完成 |
| M4 打包与流水线 | 三平台安装包、签名/公证、标签触发 draft Release | 新流水线跑通；产物命名与校验和验收 |
| M5 回归与切换 | 与 C++ 版并行切换、数据回滚演练、文档与 AGENTS 更新 | 切换判定通过；旧 C++ 代码与 Qt 依赖下线计划确认 |

---

## 10. 风险与应对

| 风险 | 影响 | 应对措施 |
| --- | --- | --- |
| 常驻内存高于 Qt 版（WebView 进程） | 高 | 主窗口隐藏时销毁或挂起视图；限制同时存在窗口数；以 NFR-02 作为切换门槛并实测 |
| 快速粘贴窗显示延迟（窗口创建 + WebView 首帧） | 高 | 预热隐藏窗口、预取首页数据、Rust 侧先行写剪贴板；延迟超阈值即视为不达标 |
| Linux WebKitGTK 渲染/输入法/字体差异 | 中 | 固定依赖最小版本；CI 与手工验收覆盖中文输入法、HiDPI、深浅色 |
| 大图片/大文本经 IPC 传输开销 | 中 | 禁止 base64 走命令通道；用自定义协议/临时文件 + 引用标识 |
| SQLite 加密（sqlite3mc）与 Rust 生态集成 | 中 | M1 阶段 PoC：`cc` 编译 amalgamation 与 rusqlite+SQLCipher 二选一，先保证旧库可读 |
| macOS 辅助功能权限与窗口焦点语义 | 中 | 权限检测 + 引导；快速粘贴窗使用 panel 语义避免抢焦点；无权限时降级提示 |
| Windows 前台窗口限制导致自动粘贴失效 | 中 | 沿用现有 `AttachThreadInput` 与焦点记录时序；写入剪贴板与注入分步验证 |
| ChaiScript 无 Rust 等价 | 中 | M0 定选型（Rhai / JS / 禁用）；旧脚本迁移说明；首期允许功能降级但必须提示 |
| Tauri 插件成熟度与维护状态 | 中 | 关键路径（热键、托盘、注入、自启）做最小 PoC 后再定依赖；必要时自研平台层 |
| 数据双写期损坏 `RDitto.db` | 高 | 唯一写入者原则（同一时刻只运行一个版本）、写入前备份、schema 版本校验 |
| 体积/启动时间回退 | 中 | 体积预算入 NFR-09；Vite 代码分割；避免引入重型 UI 组件库 |
| 前端与后端契约漂移 | 低 | IPC 类型自动生成 + CI 校验；禁止手抄结构体 |
| 三平台 CI 时长与成本 | 低 | Rust 缓存（`Swatinem/rust-cache`）、pnpm store 缓存、并行矩阵 |

---

## 11. 验收标准

### 11.1 功能验收（P0）

1. 三平台启动即常驻托盘/菜单栏，可打开主窗口、呼出快速粘贴窗、退出；二次启动聚焦既有实例。
2. 复制文本、HTML、RTF、图片、文件列表后进入历史；重启后数据保留。
3. 搜索（普通/通配符/正则）、分组、置顶、删除、去重、上限裁剪与现版本行为一致。
4. 全局热键可呼出/隐藏快速粘贴窗，纯键盘完成搜索与粘贴。
5. 自动粘贴在前一个应用生效；macOS 首次使用给出权限引导，无权限时降级为仅写剪贴板并提示。
6. 设置 9 个分页可用，修改热键/同步/自动粘贴后即时生效且持久化。
7. Windows 版可打开并升级旧 `RDitto.db`；同一库在 C++ 版与 Rust 版之间交替打开不损坏。
8. 加密记录可被两版互相解密；密钥回退路径可读。
9. 主题与语言切换生效；系统深浅色跟随；HiDPI 下无错位。
10. 能力受限场景（Wayland、无托盘、无权限）有明确提示且不崩溃。

### 11.2 质量与发布验收

1. `cargo clippy -D warnings`、`cargo test`、`vitest`、三平台 Tauri 构建在 PR 与主分支通过。
2. `vX.Y.Z` 标签触发三平台构建，产出 NSIS/MSI、DMG（双架构）、AppImage/deb 与 Windows 便携 ZIP，draft Release 附 SHA256。
3. Windows 签名、macOS 签名与公证流程不回退。
4. 性能与内存满足 NFR-01 / NFR-02 基线，与 Qt 版对比数据留档。
5. 平台差异与已知限制在发布说明与文档中列出。

---

## 12. 待确认问题

| 编号 | 问题 | 需确认方 |
| --- | --- | --- |
| Q1 | 是否引入自动更新（`tauri-plugin-updater`）？若引入需确定更新源、签名与回滚策略。 | 产品 / 发布 |
| Q2 | ChaiScript 的替代方案：Rhai、JavaScript（`rquickjs`/`boa`）、还是首期禁用脚本并提示？旧脚本是否提供迁移工具？ | 产品 / 架构 |
| Q3 | 旧 Windows Addin DLL 插件是否确认放弃？是否有新插件机制需求（如 WASM / 子进程）。 | 产品 |
| Q4 | macOS 是否要求 Universal Binary？最低系统版本是否仍为 12+？ | 发布 |
| Q5 | C++/Qt 版与 Rust 版的并行期长度与切换判定标准（以哪些指标/回归项为准）。 | 产品 / 负责人 |
| Q6 | 体积与内存预算的具体阈值（安装包 + 常驻内存），是否作为硬性验收门槛。 | 产品 |
| Q7 | UI 视觉策略：沿用现有 Qt 外观，还是借 Vue 重做设计系统（含主题 XML → CSS token 映射规则）。 | 产品 / 前端 |
| Q8 | 数据兼容是否要求双向（Qt 版写 → Rust 版读写 → Qt 版再读），还是单向迁移（Rust 版接管后 Qt 版不再写入）。 | 架构 |
| Q9 | 全局热键、注入、托盘走 Tauri 官方插件还是自研平台层，能力与维护成本如何取舍。 | 架构 |
| Q10 | Linux 是否保留 rpm？AppImage 与 deb 是否都必须产出？ | 发布 |
| Q11 | 是否要求 WebView2 固定版本内嵌（体积换一致性），还是依赖系统运行时。 | 发布 |
| Q12 | 现有 `docs/adr/0001-ui-framework-qt6.md` 是否标记为 superseded，需新增 ADR 编号约定。 | 架构 |

---

## 附录 A：现状 → 重写映射速查

| 现状 | 目标 |
| --- | --- |
| `core/src/clip_format.cpp` | `crates/rditto-core/src/clip_format.rs` |
| `core/src/clip_repository.cpp` | `crates/rditto-core/src/repository.rs` |
| `core/src/database.cpp` | `crates/rditto-core/src/db.rs` |
| `core/src/search.cpp` | `crates/rditto-core/src/search.rs` |
| `core/src/config.cpp` | `crates/rditto-core/src/config.rs` |
| `core/src/crypto.cpp` | `crates/rditto-core/src/crypto.rs` |
| `core/src/theme.cpp`、`language.cpp` | `crates/rditto-core/src/theme.rs`、`language.rs` |
| `core/src/script.cpp` | 待定（见 Q2） |
| `core/src/qr.cpp` | `crates/rditto-core/src/qr.rs` |
| `core/src/capture_filter.cpp` | `crates/rditto-core/src/capture_filter.rs` |
| `platform/src/platform.cpp` + `headless_backend.h` | `crates/rditto-platform/src/{lib,backend,headless}.rs` |
| `platform/src/network.cpp`、`sync_service.cpp` | `crates/rditto-sync/src/*.rs` |
| `platform/src/secret_store.cpp` | `crates/rditto-platform/src/secret_store.rs` |
| `ui/src/app_service.cpp` | `src-tauri/src/state.rs` + `src-tauri/src/commands/*.rs` |
| `ui/src/main_window.cpp` | `web/src/views/MainView.vue` |
| `ui/src/quick_paste_dialog.cpp` | `web/src/views/QuickPasteView.vue` |
| `ui/src/settings_dialog.cpp` | `web/src/views/SettingsView.vue` |
| `tests/test_*.cpp` | `crates/*/tests/*.rs` + `web/src/**/*.spec.ts` |
| `app/main.cpp` | `src-tauri/src/main.rs` + `src-tauri/tauri.conf.json` |

## 附录 B：候选依赖清单（需 PoC 锁定版本）

| 用途 | 候选 |
| --- | --- |
| 应用框架 | `tauri` 2、`tauri-plugin-single-instance`、`tauri-plugin-autostart`、`tauri-plugin-dialog`、`tauri-plugin-fs`（最小集合） |
| 剪贴板 | `arboard`、`windows`（监听与自定义格式）、`objc2-app-kit`、`x11rb`/`x11-clipboard` |
| 热键 | `global-hotkey` 或自研（`windows` / `carbon` / `x11rb`） |
| 注入 | `enigo` |
| 托盘 | `tauri::tray`（底层 `tray-icon`） |
| 数据库 | `rusqlite`（bundled 或 sqlcipher feature）或 `cc` 编译 `sqlite3mc` |
| 加密 | `aes`、`cbc`、`sha2`、`hmac`、`rand` |
| 序列化 | `serde`、`serde_json` |
| 配置 / XML | `quick-xml`、INI 解析（`configparser` 或自实现保序） |
| 文件系统 / 路径 | `directories`、`tempfile` |
| 网络 | `socket2` 或 `std::net` + `mio` |
| 日志 | `tracing` + `tracing-appender` |
| 密钥 | `keyring` |
| 前端 | `vue` 3、`typescript`、`vite`、`pinia`、`vue-i18n`、`@vueuse/core`；虚拟列表可自研或 `@tanstack/vue-virtual` |
| 测试 | `cargo test`、`rstest`、`vitest`、`@testing-library/vue` |

## 附录 C：与旧文档的差异摘要

| 项 | 旧文档（Qt 方案） | 本文档（Rust + Vue） |
| --- | --- | --- |
| UI 框架 | Qt 6 Widgets（C++） | Vue 3 + TypeScript（Tauri 2 WebView） |
| 核心语言 | C++17 | Rust |
| 构建 | CMake | Cargo workspace + pnpm + Tauri bundler |
| UI 测试 | Qt 测试目标 | Vitest 组件测试 + 少量 Tauri E2E/手工清单 |
| 主题渲染 | Qt 样式映射 | XML → CSS 变量 token |
| 脚本 | ChaiScript 可复用 | 需替代方案或降级（Q2） |
| 版本号 | 三处手工同步 | 单一真源 + 生成 |
| 新增关注点 | — | WebView 内存/启动/渲染一致性、IPC 大对象传输、WebView 运行时依赖 |
