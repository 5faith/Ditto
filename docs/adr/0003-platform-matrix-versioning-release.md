# ADR-0003: 平台矩阵、版本号与发布形态

- 状态：已接受
- 日期：2026-12-16
- 关联：issues/01、13、14、15、16

## 决策

- **支持矩阵**
  - Windows 10/11 x64
  - macOS 12+：`arm64`、`x86_64` 分别构建
  - Linux x64（Ubuntu 22.04+，X11 基线；Wayland 受限）
- **版本号**
  - 新项目版本采用语义化版本 `vMAJOR.MINOR.PATCH`（当前 `4.0.2`），与参考 workflow 的标签触发规则 `v[0-9]+.[0-9]+.[0-9]+` 对齐。
  - 旧的 `3.25.x.0` 版本号仅用于旧 Windows 代码；数据迁移不依赖版本号字段。
- **发布触发与产物**
  - 推送 `vX.Y.Z` 标签 → 三平台矩阵构建 → 创建 **draft** GitHub Release 并上传产物。
  - 产物命名：`RDitto-<version>-<platform>-<arch>.<ext>`
    - Windows：`RDitto-<version>-windows-x64-portable.zip` + Inno Setup 安装包
    - macOS：`RDitto-<version>-macos-arm64.zip`、`RDitto-<version>-macos-x86_64.zip`
    - Linux：`RDitto-<version>-linux-x64.tar.gz` + AppImage（若 linuxdeploy 可用）
  - 所有产物附 SHA256 校验和；Release 由人工确认 draft 后发布。
- **签名**
  - Windows 沿用 SignPath 凭证（`SIGNPATH_API_TOKEN`）流程约束；新打包流程在 secrets 提供时签名。
  - macOS 使用 `MACOS_CERTIFICATE` / `MACOS_CERTIFICATE_PASSWORD` 等 secrets 做 codesign + notarization（可选，未配置时产出未签名 zip）。
- **依赖与数据路径**
  - Windows：`%APPDATA%\RDitto`（数据/配置）、`%LOCALAPPDATA%\RDitto`（缓存）
  - macOS：`~/Library/Application Support/RDitto`
  - Linux：`~/.local/share/RDitto`、`~/.config/RDitto`、`~/.cache/RDitto`（遵循 XDG）
