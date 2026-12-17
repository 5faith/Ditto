Status: resolved
Completed: 2026-12-16 — macOS Cocoa/Carbon/CGEvent 后端、权限引导、LaunchAgents 自启、打包/签名/公证脚本与 arm64+x86_64 CI 矩阵已接入（待 macOS runner 验证）
Type: task
Blocked by: 02, 03, 04, 05, 06, 07, 08

# macOS 平台后端、权限引导与打包公证（M3）

## 背景

macOS 需要 Apple Silicon（arm64）与 Intel（x86_64）两类架构，系统集成机制（NSPasteboard、NSStatusItem、Carbon 热键、CGEventPost）与权限模型（辅助功能授权、公证）均与 Windows 不同。

## 范围

- macOS PAL 实现整合：剪贴板（NSPasteboard）、热键、菜单栏状态项、焦点窗口跟踪、粘贴注入（CGEventPost）、路径/配置、自启动（LaunchAgents）、网络（POSIX socket）。
- 系统权限：首次使用自动粘贴时引导"辅助功能（Accessibility）"授权；检测权限状态并在未授权时降级提示。
- macOS UI 适配：菜单栏习惯、Cmd 快捷键、深浅色、Retina/HiDPI。
- 打包与分发：`.dmg` 或 `.zip`，分别产出 arm64 与 x86_64（是否 Universal 按 issues/01 Q4）；codesign 签名 + Apple notarization（依赖账号与 CI secrets，需提前确认）。
- macOS 路径验证：`~/Library/Application Support/RDitto` 数据目录与旧配置导入。
- 编写 macOS 安装/权限说明文档与已知限制。

## 验收标准

- macOS 12+ arm64 与 x86_64 均可构建、安装并运行。
- 核心 P0 功能（采集、历史、搜索、热键快速粘贴、托盘/菜单栏、自动粘贴含权限引导、自启）验收通过。
- 产出的安装包通过签名与公证校验，可正常分发。
- 权限被拒绝/受限场景有明确提示，不崩溃。
