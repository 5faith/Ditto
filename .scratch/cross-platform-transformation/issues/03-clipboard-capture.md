Status: resolved
Completed: 2026-12-16 — `IClipboard` + 格式模型/聚合（headless 测试通过；Win32/X11/macOS 实现已接入，待平台 CI 验证）；支持忽略格式/来源应用与采集大小限制
Type: task
Blocked by: 02

# 剪贴板监听与格式采集跨平台化（FR-01）

## 背景

现有剪贴板监听依赖 Win32 剪贴板链/监听器与 CF_* 格式。三端需要统一的监听与格式模型，且 Wayland 等受限环境需可检测、可降级。

## 范围

- 基于 `IClipboard` 实现三平台监听后端：
  - Windows：沿用/封装现有剪贴板监听与读写逻辑。
  - macOS：NSPasteboard `changeCount` 轮询或通知机制。
  - Linux：X11 XFixes 事件；运行时检测 Wayland 并提示能力限制（不得崩溃）。
- 统一格式模型与三端映射：文本、Unicode 文本、HTML、RTF、图片、文件列表、自定义格式；在核心层完成聚合与转换（参考现有 `*Aggregator` 与 `DIBAPI`/OLE 逻辑）。
- 支持忽略/限制格式与来源应用等现有配置行为。
- 大文本/大图片采集不阻塞 UI。

## 验收标准

- 在目标平台桌面会话中复制文本、图片、HTML、文件列表，均能被监听并生成统一样式的 Clip 记录。
- 三端创建/修改同一格式记录后，核心层数据可被相同逻辑解析（含图片格式转换）。
- Wayland 会话下行为有明确提示或降级，不崩溃。
- 剪贴板变更采集延迟与 Windows 现版本体验相当；PAL 契约测试通过。
