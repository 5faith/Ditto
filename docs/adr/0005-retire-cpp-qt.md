# ADR-0005: 分阶段下线 C++/Qt 实现

- 状态：已接受
- 日期：2026-12-17
- 关联：[ADR-0004](0004-tauri2-vue3-rewrite.md)；`docs/跨平台改造需求分析-Rust-Vue.md`

## 背景

ADR-0004 决定以 Tauri 2 + Vue 3 全量重写。Rust 侧的 `crates/rditto-core`、`crates/rditto-platform`
已完成移植并通过单测，`src-tauri/` 与 `web/` 骨架已就绪，但桌面端尚未完成首次链接运行与打包验证。
C++17 + Qt 6 实现（`core/`、`platform/`、`ui/`、`app/`、`tests/`、`CMakeLists.txt`）仍是当前可发布版本，
不能与重写进度脱钩直接删除。

## 决策

采用**分阶段下线**，以三道验收闸门为删除前置条件：

1. **G1 功能等价**：旧 `Ditto.db` / `Ditto.ini` 的数据迁移后可用；加密密文双向可解；导入导出互通；
   采集过滤、去重、分组、置顶、裁剪行为一致。
2. **G2 可运行**：`rditto.exe` 常驻托盘，全局热键呼出快速粘贴窗，回车写回剪贴板并注入粘贴，
   登录自启可用，关闭主窗口后继续采集。
3. **G3 发布链路**：由 Tauri bundler 产出 MSI/NSIS 安装包，三平台 CI 全绿，版本号单一真源。

阶段划分：

| 阶段 | 内容 | 退出条件 |
| --- | --- | --- |
| P1 冻结 | C++/Qt 只接受严重缺陷与安全问题修复；新增 ADR-0005 标注 legacy；`rust.yml` 与 Qt 流水线并行 | 本 ADR 合入 |
| P2 对拍 | 补齐 G1 等价性测试（含与 C++ 版对拍的素材与脚本） | G1 通过 |
| P3 切换 | 发布 Rust 版；打 `v4.0.2-cpp-legacy` 标签作为回退锚点；G2/G3 达成 | G2、G3 通过 |
| P4 删除 | 物理删除 C++/Qt 源码与 CMake、Qt CI、Inno Setup 打包；文档与版本流程收口 | 仓库不再含 C++ 构建入口 |

同步（FR-12）与脚本（FR-13）**首期不在 Rust 侧实现**：删除 C++ 即代表这两项能力下线，
必须在发布说明与需求文档中显式标注；后续如恢复，另立 ADR 与 `crates/rditto-sync`。

## 后果

- 删除后无法在仓库内直接回退到 Qt 版，回退依赖 `v4.0.2-cpp-legacy` 标签或 git 历史。
- 版本号单一真源迁移为 `Cargo.toml` workspace `version` 与 `src-tauri/tauri.conf.json`；
  `AGENTS.md` 的版本升级流程、`packaging/windows/rditto.iss`、`ui/src/settings_dialog.cpp`
  中的版本位置相应失效，需要同步改写。
- `resources/Themes`、`resources/Language` 继续作为运行时资源保留，改由 Tauri 打包而非 CMake 安装。
- Windows 便携模式与旧版注册表读取：首期仅保留只读导入，不承诺写回注册表。
- CI 在 P3 前保持双轨；P4 时删除 Qt 安装、CMake、ctest 与 `tests/x11_smoke.sh` 相关步骤。
