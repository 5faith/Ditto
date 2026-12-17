Status: resolved
Completed: 2026-12-16 — 旧 `build.yml`/`pull_request.yml` 已更新为三平台 CMake 构建测试，新增 ASan/UBSan job 与 Linux X11 smoke 步骤，标签触发 `build-and-release.yml`（Windows/macOS arm64+x86_64/Linux 矩阵、macdeployqt、draft Release、SHA256、Windows portable ZIP/Inno、条件式 SignPath 签名、macOS 签名脚本）
Type: task
Blocked by: 01

# 跨平台 CI/CD 与标签触发 Draft Release（M5、NFR-08）

## 背景

现有 `.github/workflows/build.yml` 与 `pull_request.yml` 仅面向 Windows。参考 workflow（MarkdownView）展示了目标平台矩阵与标签触发 draft Release 的发布模式，需要为 RDitto 建立等价的跨平台流水线，同时保留 Windows 原有签名与打包流程。

## 范围

- 新增跨平台发布 workflow：
  - 触发：推送标签 `v[0-9]+.[0-9]+.[0-9]+`
  - 矩阵：`windows-latest`（x64）、`macos-latest`（`aarch64-apple-darwin` 与 `x86_64-apple-darwin`）、`ubuntu-22.04`（x64）
  - 依赖安装：Linux 预装所需 GUI/系统库；macOS/Windows 按构建系统（CMake）与打包工具准备
  - 发布：创建 draft GitHub Release（`contents: write`），上传各平台产物并生成 SHA256 校验和；Release Notes 按版本生成
- 产物命名统一：`RDitto-<version>-<platform>-<arch>.<ext>`：
  - Windows：安装包 + `RDitto-<version>-windows-x64-portable.zip`（兼容现有 SignPath 签名流程）
  - macOS：arm64 与 x86_64 安装包（签名+公证，secrets 由 issues/14 提供）
  - Linux：首选打包产物（如 AppImage）
- PR 校验 workflow：PR 触发三平台 Release 构建（或至少编译校验），可并行保留现有 Windows PR 检查。
- 保持现有 `build.yml`/`pull_request.yml` 不回归；按 issues/01（Q10）落地版本号策略。
- 在仓库文档中补充 CI 说明与所需 secrets 清单。

## 验收标准

- 推送一个版本标签后可自动完成三平台构建并生成 draft Release，产物齐全、命名规范、校验和可验证。
- 三平台 PR 构建校验可用；Windows 原有签名/安装包/Portable 流程不回退。
- CI 文档列出所需 secrets、依赖与故障排查方式。
- 发布流程需人工确认 draft 后才正式发布。
