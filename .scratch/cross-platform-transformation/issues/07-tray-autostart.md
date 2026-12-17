Status: resolved
Completed: 2026-12-16 — `ITrayIcon`/`IAutoStart` 三端实现 + Qt 托盘回退；Linux 无托盘支持时降级
Type: task
Blocked by: 02

# 托盘/菜单栏常驻与开机自启（FR-05、FR-10）

## 背景

RDitto 需要后台常驻并提供托盘入口与开机自启。三平台托盘机制与自启方式不同，需要通过 PAL 封装并在 Linux 缺少托盘支持时优雅降级。

## 范围

- `ITrayIcon` 三端实现：
  - Windows：Shell_NotifyIcon（沿用 `SystemTray`/`NTray`/`TrayWnd` 行为）
  - macOS：NSStatusItem 菜单栏图标
  - Linux：StatusNotifierItem/AppIndicator，缺失时降级提示
- 托盘/菜单栏交互：右键菜单（打开、选项、组、退出等）、单击/双击行为、图标状态。
- 后台常驻生命周期：单实例运行、退出确认/行为、与 UI 窗口显示/隐藏联动。
- `IAutoStart` 三端实现：Windows 注册表 Run、macOS LaunchAgents、Linux XDG autostart `.desktop`；选项中开关并即时生效。
- 实现 `FR-10` 自启动与 `FR-05` 常驻。

## 验收标准

- 三平台启动后常驻托盘/菜单栏，菜单可打开主窗口、选项与退出。
- 重复启动不会产生多实例冲突（按现有单实例语义）。
- 开启/关闭开机自启后，平台自启配置正确增删，重启/重新登录后行为符合设置。
- Linux 无托盘支持环境下核心功能仍可用并有提示。
