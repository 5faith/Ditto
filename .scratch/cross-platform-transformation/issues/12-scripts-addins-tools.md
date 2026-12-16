Status: resolved
Completed: 2026-12-16 — ChaiScript 复制后脚本、统计/二维码查看/邮件发送/导入导出 UI 工具与测试已实现（跨平台插件 ABI 未纳入本实现）
Type: task
Blocked by: 02

# 脚本扩展、插件机制与辅助工具（FR-13、FR-14）

## 背景

现有扩展能力包括 ChaiScript 复制后脚本、XML 配置、Windows Addin DLL 插件（导出 C++ ABI），以及统计、二维码、邮件发送、剪贴板导入导出等辅助工具。插件 ABI 不跨平台，首期策略由 issues/01（Q2/Q7）确认。

## 范围

- ChaiScript 复制后脚本与脚本编辑器（参考 `ChaiScriptOnCopy`、`ChaiScriptXml`、`ScriptEditor`）：接入跨平台 UI 与核心层，保持脚本语义可移植。
- 插件机制：Windows 保留现有 Addin DLL 机制或明确迁移方案；macOS/Linux 提供跨平台插件方案（如 C ABI 或独立进程/IPC）或明确标记暂不支持并文档化（以 issues/01 结论为准）。
- 辅助工具（P2，按平台可用性实现）：
  - 统计窗口（`OptionsStats`）
  - 二维码生成/查看（`CreateQRCodeImage`、`QRCodeViewer`）
  - 邮件发送（`SendMail`，改用系统默认 `mailto:` 等跨平台方式）
  - 剪贴板导入导出（`Clip_ImportExport`，与 issues/04 协同）
- 平台不支持项在 UI 中禁用/隐藏并给出说明。

## 验收标准

- ChaiScript 脚本在三平台可加载并触发复制后处理，行为一致。
- 插件机制按 issues/01 决议落地并有文档说明（Windows 旧插件兼容性明确）。
- 统计/二维码/导入导出在支持平台可用；邮件发送通过平台默认客户端打开。
- 无平台专属崩溃或阻塞。
