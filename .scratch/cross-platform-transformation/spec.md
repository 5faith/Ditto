# RDitto 跨平台整体改造 Spec

> 来源需求文档：`docs/跨平台改造需求分析.md`
> 平台矩阵参考：`https://github.com/5faith/MarkdownView/blob/main/.github/workflows/build-and-release.yml`
> 工单索引：`issues/01` – `issues/16`（详见文末映射）

## Problem Statement

RDitto 目前只能在 Windows 上使用，且核心能力与 MFC/Win32 深度绑定，构建依赖 Visual Studio 解决方案与 MSBuild，发布依赖 Windows 专属工具链。使用 macOS 与 Linux 的用户无法使用 RDitto 的剪贴板历史、快速粘贴与自动粘贴等能力；团队也无法在统一架构下对三端进行持续构建、测试与发布。同时，现有 Windows 用户的历史数据（`RDitto.db`）、配置与核心工作流不能因跨平台改造而回退。

## Solution

将 RDitto 整体改造为同时支持 **Windows、macOS（Apple Silicon / Intel）与 Linux（x64）** 的跨平台桌面剪贴板管理器：

- 将平台无关的核心能力（数据模型、剪贴板格式聚合、SQLite 存储、搜索、加密、导入导出、脚本、主题/语言解析）抽离为独立核心层。
- 定义平台抽象层（PAL），为剪贴板监听、全局热键、托盘/菜单栏、粘贴注入、焦点窗口跟踪、路径/配置、开机自启、网络与事件循环提供跨平台接口及三端实现。
- 基于跨平台 UI 框架重写视图层（优先评估 Qt 6，最终选型由架构决策工单确认），保持 Windows 功能不回退。
- 迁移到 CMake 构建与跨平台依赖管理。
- 建立以版本标签（`vX.Y.Z`）触发的三平台构建、打包与 draft GitHub Release 发布流水线，兼容现有 Windows 安装包/便携 ZIP 与签名流程。

继续保持"本地优先：无登录、无云、无遥测"的产品原则。

## User Stories

1. As a Windows 用户, I want 在 Windows 10/11 x64 上继续使用现有全部核心功能, so that 跨平台改造不会导致我现有工作流回退。
2. As a macOS Apple Silicon 用户, I want 安装并运行 RDitto 的原生 arm64 版本, so that 我可以在 Mac 上管理剪贴板历史。
3. As a macOS Intel 用户, I want 安装并运行 RDitto 的 x86_64 版本, so that 旧款 Mac 也能使用 RDitto。
4. As a Linux（Ubuntu 22.04+ x64，X11 会话）用户, I want 安装并运行 RDitto, so that 我可以在 Linux 桌面上获得与 Windows 接近的剪贴板管理体验。
5. As a 任意平台用户, I want 复制文本、Unicode 文本、图片、HTML、RTF、文件列表后自动保存到历史, so that 我可以随时找回并再次使用。
6. As a 任意平台用户, I want 搜索历史记录（含普通搜索、通配符、正则过滤）, so that 我能快速定位很久之前复制的内容。
7. As a 任意平台用户, I want 对记录进行分组、置顶、删除、去重与数量/大小上限管理, so that 我的历史列表保持整洁可控。
8. As a 任意平台用户, I want 通过全局热键呼出/隐藏快速粘贴窗口并用键盘导航、回车粘贴、Esc 关闭, so that 我不需要离开键盘。
9. As a 任意平台用户, I want 选中记录后写回系统剪贴板并粘贴到前一个应用, so that 粘贴动作一步完成。
10. As a 任意平台用户, I want 在开启"自动粘贴"时正确识别前一个焦点窗口, so that 粘贴内容进入正确的应用。
11. As a macOS 用户, I want 在首次使用自动粘贴时被引导授予"辅助功能（Accessibility）"权限，并在无权限时得到降级提示, so that 我理解并完成系统授权。
12. As a 任意平台用户, I want 对记录执行特殊粘贴（如仅文本、指定格式等）, so that 我可以控制粘贴格式。
13. As a 任意平台用户, I want RDitto 常驻系统托盘/菜单栏并提供右键菜单（打开、选项、退出等）, so that 它能后台持续工作且易于控制。
14. As a 任意平台用户, I want 在选项里配置开机/登录自启动, so that 每次进入桌面即可自动记录剪贴板。
15. As a 任意平台用户, I want 设置窗口包含常规、复制缓冲区、快捷键、快速粘贴、类型/格式、好友、统计、工具等选项, so that 我可以按需配置全部行为。
16. As a 任意平台用户, I want 我的历史记录与配置持久化保存，并在重启后保留, so that 数据不会丢失。
17. As a 任意平台用户, I want 数据目录符合平台规范（Windows AppData、macOS Application Support、Linux XDG）, so that 备份与迁移符合系统习惯。
18. As a Windows 升级用户, I want 新版本可以直接打开并升级现有 `RDitto.db` 与 INI 配置, so that 我的历史数据完整迁移。
19. As a 任意平台用户, I want 导入/导出剪贴板记录与自定义数据库路径, so that 我可以在设备间或目录间迁移数据。
20. As a 任意平台用户, I want 使用多个复制缓冲区（多剪贴板）快速切换粘贴, so that 我可以并行保存多组常用内容。
21. As a 任意平台用户, I want 对敏感记录启用加密，且加密行为在跨平台间保持一致, so that 我的隐私数据受到保护。
22. As a 任意平台用户, I want 切换 XML 主题与跟随系统深浅色，并正确适配 HiDPI 屏幕, so that 外观与缩放符合我的环境。
23. As a 任意平台用户, I want 使用现有 XML 语言包切换界面语言, so that 我可以用熟悉的语言使用 RDitto。
24. As a 任意平台用户, I want 使用 ChaiScript 脚本对复制内容做自动处理, so that 我可以定制复制后的业务流程。
25. As a Windows 插件开发者, I want 现有插件机制在 Windows 上保持可用或获得明确迁移说明, so that 我的扩展不会无故失效。
26. As a 局域网用户, I want 按需开启 GlobalClips 与好友同步剪贴板记录、收发文件, so that 我可以在可信设备间共享内容；且该功能默认关闭。
27. As a 任意平台用户, I want 使用统计、二维码生成/查看、邮件发送等辅助工具, so that 我可以完成额外任务（按平台可用性）。
28. As a Wayland 会话用户, I want RDitto 检测到系统限制时给出明确提示与降级行为而不是崩溃, so that 我理解哪些能力暂时不可用（如全局剪贴板监听、输入注入）。
29. As a Linux 用户, I want RDitto 在缺少托盘支持插件时优雅降级, so that 核心功能仍然可用。
30. As a 发布维护者, I want 推送 `vX.Y.Z` 标签后自动构建 Windows/macOS(arm64、x86_64)/Linux(x64) 产物并创建 draft GitHub Release, so that 发布流程一致且可追溯。
31. As a Windows 用户, I want 继续获得签名安装包与便携 ZIP（`*-windows-x64-portable.zip`）, so that 安装与免安装体验不变。
32. As a macOS 用户, I want 获得经过签名与公证的安装包, so that 系统安全策略不会阻止我运行。
33. As a Linux 用户, I want 获得可直接运行的打包产物（如 AppImage/deb）及校验和, so that 安装简单且可验证完整性。
34. As a 任意平台用户, I want RDitto 保持无登录、无云、无遥测, so that 我的数据只留在本机。

## Implementation Decisions

- **分层架构**：拆分为核心层（平台无关）、平台抽象层（PAL）、跨平台 UI 层三部分；核心层不得引用任何平台专属 API。
- **PAL 接口**：至少定义 `IClipboard`、`IHotkeyManager`、`ITrayIcon`、`IPasteInjector`、`IWindowTracker`、`IPaths`/`IConfigStore`/`IAutoStart`、`ISocket`/`INetwork`、`IEventLoop`/进程间事件总线，并为 Windows、macOS、Linux 各提供实现。
- **可复用现有代码**：SQLite3MC + `CppSQLite3`、ChaiScript、TinyXml、zlib、libpng、QRCode、加密算法（AES/Rijndael + SHA2）保持可移植复用；网络层由 Winsock2 封装为跨平台 Socket 抽象；ICU 加载按平台调整。
- **UI 技术栈**：优先评估 Qt 6（C++17 同栈、LGPL），备选 wxWidgets；保留 Windows MFC + 分平台实现、或 Tauri + C++ 核心服务列为备选，由架构决策工单（issues/01）定稿。无论选型如何，UI 只通过 PAL/核心层接口与系统交互。
- **数据兼容**：继续使用 SQLite 数据库文件 `RDitto.db`，schema 保持兼容并支持旧版数据库打开/升级；跨平台读取不破坏原有结构。
- **配置与路径**：保留 INI 配置项语义；Windows 沿用 `%APPDATA%`/`%LOCALAPPDATA%` 兼容现有路径；macOS 使用 `~/Library/Application Support/RDitto`；Linux 使用 `~/.config/RDitto` 与 `~/.local/share/RDitto`；提供旧配置导入能力。
- **加密与密钥**：沿用现有可移植加密实现，不依赖 Windows DPAPI；密钥保护按平台适配（Windows DPAPI / macOS Keychain / Linux Secret Service 或受限权限文件）。
- **自动粘贴与输入注入**：Windows 用 SendInput/keybd_event；macOS 用 CGEventPost 并检测辅助功能权限；Linux X11 用 XTest；Wayland 明确限制并降级。
- **剪贴板与格式映射**：Windows CF_* 格式、macOS NSPasteboard UTType、Linux MIME/targets 之间建立统一格式模型（文本、Unicode、HTML、RTF、图片、文件列表、自定义格式）。
- **平台基线**：Windows 10/11 x64（x86 由 issues/01 确认）；macOS 12+ arm64 与 x86_64 分别构建；Linux 以 Ubuntu 22.04+ x64、X11 会话为基线，Wayland 为受限项并需运行时检测提示。
- **构建系统**：迁移至 CMake 作为跨平台构建入口；依赖优先用 vcpkg/Conan 或源码内置统一管理，去除仅 Windows 的 NuGet 依赖；Windows 现有 MSBuild CI 不回归。
- **插件机制**：现有 C++ DLL 导出 ABI 不跨平台；Windows 保留旧机制，其他平台提供新的跨平台插件方案作为后续能力，首期明确范围。
- **CI/CD**：新增标签触发（`v[0-9]+.[0-9]+.[0-9]+`）的跨平台 workflow，矩阵为 `windows-latest`、`macos-latest`（`aarch64-apple-darwin`、`x86_64-apple-darwin`）、`ubuntu-22.04`；创建 draft release；保留 SignPath 等 Windows 签名流程；新增 macOS codesign+notarization 与 Linux 打包；产物命名统一为 `RDitto-<version>-<platform>-<arch>.<ext>`；PR 跑三平台编译校验。
- **版本与发布**：版本标签策略与现有 Windows 版本号体系衔接方式在 issues/01 确认；Release 采用 draft 模式人工确认发布，并附 SHA256 校验和。
- **原则保持**：不引入账号、云同步、遥测；局域网共享（GlobalClips）默认关闭并需显式配置。

## Testing Decisions

- **测试外部行为**：只测试可观察行为（输入/输出、数据库结果、跨平台接口契约、CLI/构建产物、端到端交互），不绑定实现细节与内部私有函数。
- **核心层单元测试**：覆盖剪贴板格式聚合与转换、记录模型与去重、搜索/通配符/正则过滤、数据库打开/升级/迁移、导入导出、加密往返一致性、语言/主题 XML 解析、脚本执行。当前仓库缺少自动化测试基础设施，需要在迁移 CMake 时新建测试脚手架。
- **PAL 契约测试**：每个平台后端实现都需通过统一的接口契约测试套件（剪贴板读写与监听、配置读写、路径解析、自启动开关、网络收发等），确保三端行为一致。
- **平台集成/端到端验证**：在真实桌面会话（Windows、macOS、Linux X11）执行剪贴板采集→搜索→热键呼出→粘贴、托盘/菜单栏、自启、权限引导、Wayland 限制提示等场景；必要时以手工验收清单补充（测试清单需随工单提供）。
- **CI 校验**：三平台编译通过；核心单元测试在 CI 运行；PR 阶段至少执行 Linux/macOS/Windows Release 构建；发布 workflow 通过校验产物完整性与命名。
- **回归基线**：Windows 版本需对照现版本逐项验收 FR 需求，确认功能与性能无明显退化。

## Out of Scope

- 云同步、账号体系、遥测与任何用户行为上报。
- 移动端（iOS/Android）与 Web 端。
- 旧 Windows Addin DLL 在 macOS/Linux 上的二进制兼容（首期不要求；跨平台插件新 ABI 另行规划）。
- Wayland 原生会话下的完整全局剪贴板监听与输入注入保证。
- 目标 Linux 发行版之外的桌面环境保证（仅 X11 基线与环境检测降级）。
- 首期接入 Homebrew、Flathub、winget/Chocolatey 的 macOS/Linux 对等渠道（可作为后续迭代）。
- 与本次跨平台改造无关的重构、依赖升级或产品功能新增。

## Further Notes

- 待确认问题（需在 issues/01 架构决策中闭合）：Q1 UI 框架最终选型；Q2 Windows 新旧版本并行/替换策略与旧插件兼容要求；Q3 Linux Wayland 支持范围与目标桌面环境；Q4 macOS 最低版本、Universal Binary 要求与签名/公证账号；Q5 Windows x86 是否保留；Q6 GlobalClips/文件收发是否纳入首期；Q7 ChaiScript/插件在 macOS/Linux 策略；Q8 各平台分发渠道；Q9 数据/配置路径兼容要求；Q10 版本号策略。
- 参考 workflow 属于 Tauri 技术栈（Node+Rust），本 spec 只采纳其平台矩阵、标签触发、draft Release 与 Windows Portable ZIP 形态，不直接采用其工具链。
- 需求优先级与详细平台差异矩阵见 `docs/跨平台改造需求分析.md` 第 5、7 节。

## 工单映射

| 工单 | 标题 | 覆盖需求 | 依赖 |
| --- | --- | --- | --- |
| `issues/01` | 架构决策与范围确认 | M0 / Q1–Q10 | 无 |
| `issues/02` | 核心层抽离、PAL 与 CMake 构建迁移 | M1 / NFR-05 | 01 |
| `issues/03` | 剪贴板监听与格式采集跨平台化 | FR-01 | 02 |
| `issues/04` | 历史数据管理、存储兼容与配置路径 | FR-02、FR-06 | 02 |
| `issues/05` | 快速粘贴窗口、全局热键与键盘交互 | FR-03 | 02 |
| `issues/06` | 粘贴执行、自动粘贴与焦点窗口跟踪 | FR-04 | 02、05 |
| `issues/07` | 托盘/菜单栏常驻与开机自启 | FR-05、FR-10 | 02 |
| `issues/08` | 设置、主题、多语言与 HiDPI | FR-07、FR-08、NFR-06、NFR-07 | 02、04 |
| `issues/09` | 多剪贴板复制缓冲区 | FR-09 | 03、04 |
| `issues/10` | 加密与跨平台密钥存储 | FR-11、NFR-03 | 02 |
| `issues/11` | 局域网共享（GlobalClips）与文件收发 | FR-12 | 02、04 |
| `issues/12` | 脚本扩展、插件机制与辅助工具 | FR-13、FR-14 | 02 |
| `issues/13` | Windows 迁移回归与打包签名保留 | M2 / NFR-04 | 03–08 |
| `issues/14` | macOS 平台后端、权限引导与打包公证 | M3 | 02–08 |
| `issues/15` | Linux 平台后端、Wayland 限制提示与打包 | M4 | 02–08 |
| `issues/16` | 跨平台 CI/CD 与标签触发 Draft Release | M5 / NFR-08 | 01 |
