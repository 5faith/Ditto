Status: resolved
Completed: 2026-12-16 — `core/`、`platform/`、CMake 构建、PAL 接口与 19 项单元测试通过（Linux 本地验证）
Type: task
Blocked by: 01

# 核心层抽离、平台抽象层（PAL）与 CMake 构建迁移（M1）

## 背景

现有代码约 244/280 个源文件直接或间接依赖 MFC/Win32，构建绑定 Visual Studio 解决方案 `CP_Main_10.sln` 与 MSBuild。跨平台改造前需建立可复用的核心层、统一平台抽象接口和跨平台构建入口。

## 范围

- 定义 CMake 工程结构：core / platform / ui / tests / packaging（以 issues/01 的 UI 选型为准）。
- 抽离平台无关核心：Clip 数据模型、剪贴板格式聚合与转换、SQLite 存储访问、搜索与过滤、加密、导入导出、配置模型、脚本引擎、语言/主题 XML 解析。
- 定义 PAL 接口（不要求立即完成全部平台实现）：
  - `IClipboard`、`IHotkeyManager`、`ITrayIcon`、`IPasteInjector`、`IWindowTracker`
  - `IPaths`、`IConfigStore`、`IAutoStart`
  - `ISocket`/`INetwork`
  - `IEventLoop` / 进程间事件总线
- 依赖跨平台化：sqlite3mc、ChaiScript、TinyXml、zlib、libpng、QRCode 通过 CMake + 包管理/源码内置统一：移除仅 Windows 的 NuGet 依赖；ICU 加载策略按平台区分。
- 建立核心层自动化测试脚手架（当前仓库无自动化测试基础设施）。
- 保持 Windows 现有 MSBuild 构建与 `.github/workflows/build.yml` 可继续工作。

## 验收标准

- 三平台（Windows/macOS/Linux）均可用 CMake 配置并编译核心库与测试目标（在 CI 或本地验证）。
- 核心层无平台专属头文件/API 引用。
- PAL 接口有清晰文档与最小骨架实现（至少一个可测试的 mock/Windows 实现）。
- 核心层单元测试可在 CI 中运行。
- Windows 现有构建流水线不回归。
