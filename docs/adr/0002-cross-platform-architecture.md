# ADR-0002: 核心层 / 平台抽象层 / UI 分层重构

- 状态：已接受
- 日期：2026-12-16
- 关联：issues/02、03、04、10

## 决策

1. **目录与模块**
   - `core/`：平台无关核心（Clip 模型、格式聚合、SQLite 数据访问、搜索、配置、加密、主题/语言解析、ChaiScript 脚本）。
   - `platform/`：平台抽象接口（`IClipboard`、`IHotkeyManager`、`ITrayIcon`、`IPasteInjector`、`IWindowTracker`、`IPaths`、`IAutoStart`、`INetwork`）与 Windows / macOS / Linux X11 / Headless 实现。
   - `ui/` + `app/`：Qt 6 Widgets 界面与应用入口。
2. **数据兼容**
   - 继续使用 SQLite（内置 sqlite3mc），schema 与旧版 `Main / Data / Types / CopyBuffers / MainDeletes` 及触发器一致；可打开并升级 `RDitto.db`。
   - `CF_UNICODETEXT` 沿用 UTF-16LE 字节存储，`CF_HDROP` 沿用 Windows `DROPFILES` 布局，保证跨平台与旧数据互读。
   - 配置沿用 INI 语义（`RDitto.ini`）。
3. **加密与密钥存储**
   - 移植原 `EncryptDecrypt` 的 AES-256-CBC + SHA-256 头/内容校验格式（`core/src/crypto.cpp`），去掉 Windows 专属随机源，跨平台密文格式一致。
   - 新增 PAL `ISecretStore`：Windows 使用 DPAPI 加密的密钥文件，macOS/Linux（含 headless）使用权限受限的 0600 文件作为回退，并通过 `capabilityNote()` 说明当前后端。
4. **局域网同步**
   - PAL 提供 `ISocket`/`INetwork` 与 `SyncServer`、`syncSendClip`、`syncSendFile`；默认关闭，配置项 `Sync/Enabled=false`，开启后监听 `Sync/Port`（默认 8848）接收剪贴板文本与文件。
4. **脚本**
   - 保留 ChaiScript 头文件，提供 `text` 变量与 `rdittoTrim/rdittoToUpper/rdittoToLower/rdittoReplaceAll` 辅助函数。
5. **构建**
   - 使用 CMake（C++17）统一构建；Windows 旧 MSBuild 方案已移除。
6. **平台限制**
   - Linux 以 X11 会话为基线；Wayland 下剪贴板监听/热键/输入注入受系统限制，运行时检测并提示/降级，不崩溃。
   - macOS 自动粘贴需要辅助功能授权，提供检测与引导。
7. **旧代码处置**
   - 原 Windows MFC/Visual Studio 代码（`src/`、`Shared/`、`Addins/`、`RDittoSetup/`、`CP_Main.*`、`Debug/`、`res/`、`EncryptDecrypt/`、`focusdll/`、`FocusHighlight/`、`ICU_Loader/`、`U3Stop/` 等）已于 2026-12-16 清理移除，历史版本仅保留在 Git 历史中。
   - 旧 MSBuild workflow 已替换为跨平台 CMake workflow：`.github/workflows/build.yml`（push 主分支构建测试）、`.github/workflows/pull_request.yml`（PR 构建测试）、`.github/workflows/build-and-release.yml`（标签触发三平台发布）。
   - 可复用的语言包、主题文件与图标已迁移到 `resources/`；ChaiScript、sqlite3mc 与加密算法源码已迁入 `core/third_party/`。
