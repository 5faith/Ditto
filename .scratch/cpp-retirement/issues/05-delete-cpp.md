# 05 物理删除 C++/Qt 与文档收口

Status: ready-for-agent
Type: task
Blocked by: 02, 03, 04

## 内容

- 打标签 `v4.0.2-cpp-legacy` 作为回退锚点。
- 删除 `core/`、`platform/`、`ui/`、`app/`、`tests/`（C++ 部分）、`CMakeLists.txt`、
  `tests/x11_smoke.sh`、`packaging/windows/ditto.iss`。
- CI 删除 Qt 安装、CMake、ctest、x11 smoke 步骤；`.gitignore` 清理 Qt 相关条目。
- 文档收口：`ReadMe.md` 构建说明、`GLOSSARY.md`、`docs/adr/0001`（已 superseded）、
  需求文档标注同步/脚本首期下线。
- 全仓搜索确认无残留 C++ 构建入口（`cmake`、`qt6`、`CTest`、`ChaiScript` 引用）。

## 验收

- 仓库根目录不再存在 CMake 入口；`cargo test --workspace` 与三平台 CI 仍全绿。
- `git tag` 中存在 `v4.0.2-cpp-legacy`。
