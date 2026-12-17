# ADR-0001: 跨平台 UI 框架选用 Qt 6 Widgets

- 状态：已被 [ADR-0004](0004-tauri2-vue3-rewrite.md) 取代（superseded，2026-12-17）
- 日期：2026-12-16
- 关联：`docs/跨平台改造需求分析.md` Q1、7.2 节；`.scratch/cross-platform-transformation/issues/01`

## 背景

RDitto 现有 UI 基于 MFC/Win32，无法跨平台复用。需要在 Qt 6、wxWidgets、保留 MFC 分平台实现、Tauri + C++ 核心服务之间选型。

## 决策

选用 **Qt 6 Widgets（C++17）** 作为跨平台 UI 框架：

- 与现有 C++17 技术栈一致，核心层直接复用，无需进程间桥接。
- 桌面控件成熟：列表、搜索框、对话框、托盘/菜单栏、多语言、HiDPI、深浅色主题均具备。
- LGPL 许可与 GPL 项目兼容；动态链接满足 LGPL 要求。
- 原生系统集成（剪贴板监听、全局热键、粘贴注入、窗口跟踪）继续通过平台抽象层（PAL）实现，不依赖 Qt 的平台能力做核心功能。

## 后果

- UI 视图层需重写（主列表、快速粘贴弹窗、设置、托盘回退）。
- CI 需在三平台安装 Qt 6；Linux 额外需要 X11/Xfixes/Xtst 开发库。
- Linux 上 PAL 托盘不可用时可使用 `QSystemTrayIcon` 作为回退（已在 UI 中实现）。
- 旧的 MFC 资源（语言/主题 XML）格式保留在 `resources/`，由核心层解析并映射到 Qt 样式。
