# 05 物理删除 C++/Qt 与文档收口

Status: ready-for-human
Type: task
Blocked by: 02, 03, 04

## 内容

- 打标签 `v4.0.2-cpp-legacy` 作为回退锚点。
- 删除 `core/`、`platform/`、`ui/`、`app/`、`tests/`（C++ 部分）、`CMakeLists.txt`、
  `tests/x11_smoke.sh`、`packaging/windows/rditto.iss`。
- CI 删除 Qt 安装、CMake、ctest、x11 smoke 步骤；`.gitignore` 清理 Qt 相关条目。
- 文档收口：`ReadMe.md` 构建说明、`GLOSSARY.md`、`docs/adr/0001`（已 superseded）、
  需求文档标注同步/脚本首期下线。
- 全仓搜索确认无残留 C++ 构建入口（`cmake`、`qt6`、`CTest`、`ChaiScript` 引用）。

## 验收

- 仓库根目录不再存在 CMake 入口；`cargo test --workspace` 与三平台 CI 仍全绿。
- `git tag` 中存在 `v4.0.2-cpp-legacy`。

## Comments

- 2026-12-17：删除与收口已完成。
  - 标签 `v4.0.2-cpp-legacy` 已创建并推送（指向 `fa88803`，最后一个 C++/Qt 提交）。
  - 删除 `core/`、`platform/`、`ui/`、`app/`、`tests/`、`CMakeLists.txt`、`packaging/`（Inno Setup、WiX、
    deb/rpm/AppImage、macOS 签名脚本）。
  - CI：删除 `build.yml`、`pull_request.yml`；`build-and-release.yml` 改写为 Tauri bundler 草稿发布；
    保留 `rust.yml`。
  - 文档：`ReadMe.md` 重写构建/发布章节；`AGENTS.md` 版本流程改为 `Cargo.toml` + `tauri.conf.json` 双处；
    需求文档 FR-12/FR-13 标注首期不实现；旧需求文档标注已被 ADR-0004/0005 取代。
  - 本地验证：`cargo test --workspace` 42 项通过，`cargo build -p rditto` 产出 `RDitto.exe`。
  - 待确认：远程三平台 `rust.yml` 与标签触发的 draft Release 尚未在 GitHub 上跑过。

