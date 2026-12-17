# 03 G2 运行验证：Tauri 壳功能

Status: ready-for-human
Type: task
Blocked by: 01

## 内容

前置：可用的链接工具链。**本机已验证无需 MSVC**：`stable-x86_64-pc-windows-gnu` + LLVM-MinGW
即可链接并启动 `RDitto.exe`（前提是 `src-tauri` 的 `crate-type` 只保留 `lib`）。

- `cargo build -p rditto` 链接成功，产出 `rditto.exe`。
- 托盘菜单可用（打开主窗口 / 快速粘贴 / 立即采集 / 退出）。
- 全局热键（`QuickPaste/Hotkey`，默认 `Ctrl+``）呼出快速粘贴窗，Esc/失焦隐藏。
- 选择记录后写回剪贴板并注入 Ctrl+V 到前一个应用；`QuickPaste/AutoPaste=0` 时只写剪贴板。
- 关闭主窗口后进程驻留托盘并继续采集；再次启动聚焦既有实例。
- 采集过滤（`Capture/IgnoredFormats`、`IgnoredApps`、`MaxBytes`）与上限裁剪（`General/MaxClips`、`MaxTotalBytes`）生效。

## 验收

- 上述场景逐条实测通过，结果记录在 Comments。
- 已知限制（如首次启动 WebView2 依赖）写入发布说明草稿。

## Comments

- 2026-12-17：GNU 工具链构建成功。
  - 工具链：`stable-x86_64-pc-windows-gnu` + `MartinStorsjo.LLVM-MinGW.MSVCRT`（winget 安装，`path` 指向其 `bin`）。
  - 关键改动：`src-tauri/Cargo.toml` 的 `crate-type` 由 `["lib","cdylib","staticlib"]` 改为 `["lib"]`，
    否则 windows-gnu 的 cdylib 会导出全部符号并触发 COFF 导出上限（`too many exported symbols`）。
  - 结果：`cargo build -p rditto` 产出 `target/debug/RDitto.exe`（约 8s 增量），
    启动后进程存活 8s 未崩溃（`timeout` 退出码 124），`cargo test --workspace` 42 项全绿。
  - 待人工确认：托盘菜单、全局热键呼出、粘贴注入、关闭主窗口后继续采集（需在桌面会话中手动点击）。

