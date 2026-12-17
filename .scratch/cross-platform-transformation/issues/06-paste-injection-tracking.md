Status: resolved
Completed: 2026-12-16 — 三端粘贴注入/焦点跟踪/权限状态接口与降级路径已实现（headless 测试通过）；支持纯文本粘贴
Type: task
Blocked by: 02, 05

# 粘贴执行、自动粘贴与焦点窗口跟踪（FR-04）

## 背景

RDitto 支持将选中记录写回系统剪贴板并粘贴到前一个应用（含自动粘贴与特殊粘贴）。现有实现依赖 Win32 `SendInput`/`keybd_event`、前台窗口与 `oleacc` 焦点跟踪，需通过 PAL 跨平台化并处理系统权限差异。

## 范围

- 定义 `IPasteInjector` 与 `IWindowTracker` 接口并实现三端后端：
  - Windows：SendInput/keybd_event + 前台窗口获取（沿用/重构现有 `SendKeys`、`ProcessPaste`、`ExternalWindowTracker` 逻辑）。
  - macOS：CGEventPost 注入 + 焦点应用信息；检测并引导授予"辅助功能（Accessibility）"权限。
  - Linux：X11 XTest 注入 + 焦点窗口查询；Wayland 受限时提示并降级为仅写入剪贴板。
- 实现普通粘贴、自动粘贴到前一个应用、特殊粘贴（纯文本/指定格式）与粘贴格式选择（参考 `SpecialPasteOptions`、`Addins/RDittoUtil` 行为中的通用部分）。
- 无权限/无能力时提供明确 UI 提示与降级路径，不阻塞主流程。

## 验收标准

- 三平台选中记录后能正确写回系统剪贴板；普通粘贴可用。
- 开启自动粘贴时能粘贴到正确的前一个应用（macOS 完成权限授权后）。
- macOS 首次使用有权限引导；Wayland 下提示限制并降级不崩溃。
- 特殊粘贴（纯文本等）在三端行为一致。
