Status: resolved
Completed: 2026-12-16 — 热键抽象 + 三端后端、Qt 快速粘贴窗口与快捷键配置已实现
Type: task
Blocked by: 02

# 快速粘贴窗口、全局热键与键盘交互（FR-03）

## 背景

RDitto 的核心交互是通过全局热键呼出快速粘贴窗口并用键盘完成搜索与粘贴。三端热键注册与窗口行为机制不同，需要通过 PAL 封装。

## 范围

- `IHotkeyManager` 三平台实现与冲突检测/提示：
  - Windows：RegisterHotKey（兼容现有 `HotKeys` 行为）
  - macOS：Carbon 热键或等效全局热键实现
  - Linux：X11 XGrabKey；Wayland 会话下检测限制并提示
- 快速粘贴窗口 UI（基于选定的跨平台 UI 框架）：呼出/隐藏、焦点、键盘导航、回车粘贴、Esc 关闭、快捷按键（参考 `Accels`/`QuickPasteKeyboard` 行为）。
- 支持在选项里配置/录制热键，保存并生效。
- 窗口在 x11/macOS/Windows 下的置顶与位置记忆行为。

## 验收标准

- 三平台均可通过全局热键呼出/隐藏快速粘贴窗口，冲突时给出明确提示。
- 键盘可完成搜索、选择、粘贴与关闭；快捷键行为与现有 Windows 版本等价（Cmd/Ctrl 按平台约定）。
- 热键配置持久化，重启后生效。
