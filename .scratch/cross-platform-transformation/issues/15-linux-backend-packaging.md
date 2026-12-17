Status: resolved
Completed: 2026-12-16 — Linux X11 后端（Xfixes/XGrabKey/XTest/XDG）、Wayland 检测降级提示、tar.gz + AppImage 打包脚本与 CI 已接入；新增 `tests/x11_smoke.sh` 覆盖 Xvfb 下多格式捕获、热键呼出、写回与自动粘贴，并接入三套 workflow
Type: task
Blocked by: 02, 03, 04, 05, 06, 07, 08

# Linux 平台后端、Wayland 限制提示与打包（M4）

## 背景

Linux 以 Ubuntu 22.04+ x64、X11 会话为首期基线。剪贴板监听、热键、托盘、输入注入在 X11 与 Wayland 下的可用性差异显著，需要实现 X11 后端并处理 Wayland/无托盘环境的检测与降级。

## 范围

- Linux PAL 实现整合：
  - 剪贴板：X11 XFixes 监听与 MIME/targets 读写；Wayland 检测（`XDG_SESSION_TYPE`/`WAYLAND_DISPLAY`）并提示受限能力，不崩溃
  - 全局热键：XGrabKey（Wayland 下提示受限）
  - 托盘：StatusNotifierItem/AppIndicator，缺失时优雅降级
  - 粘贴注入：XTest + 焦点窗口查询（Wayland 下降级为仅写剪贴板）
  - 路径/配置：`~/.config/RDitto`、`~/.local/share/RDitto`；自启动 XDG autostart
  - 网络：POSIX socket
- Linux UI 适配：HiDPI、深浅色、桌面环境（GNOME/KDE 为基础验证）。
- 打包分发：至少产出一种首选形态（如 AppImage，备选 `.deb`/`.tar.gz`）并附 SHA256 校验和；明确运行时依赖。
- 编写 Linux 安装说明、Wayland 已知限制与降级行为文档。

## 验收标准

- Ubuntu 22.04+ x64 X11 会话下可安装/运行，核心 P0 功能验收通过（采集、历史、搜索、热键快速粘贴、托盘/菜单栏、粘贴与自动粘贴、自启）。
- Wayland 或无托盘环境下运行不崩溃，并对受限能力给出明确提示/降级。
- 打包产物可在干净环境运行，校验和与发布说明齐备。
- Linux 路径与 XDG 规范一致。
