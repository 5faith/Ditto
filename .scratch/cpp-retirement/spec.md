# Spec: 分阶段下线 C++/Qt 实现

关联：[ADR-0005](../../docs/adr/0005-retire-cpp-qt.md)、[ADR-0004](../../docs/adr/0004-tauri2-vue3-rewrite.md)

## 目标

在保证可用性与数据兼容的前提下，把仓库从「C++17 + Qt 6 与 Rust + Vue 双实现」收敛为
「Tauri 2 + Vue 3 单实现」，并移除 C++ 构建入口与相关 CI。

## 范围

范围内：`core/`、`platform/`、`ui/`、`app/`、`tests/`（C++ 部分）、`CMakeLists.txt`、
Qt 相关 CI 步骤、`packaging/windows/ditto.iss`、AGENTS.md 版本流程、ReadMe 构建说明。

范围外：`resources/Themes`、`resources/Language`（运行时资源，保留并改由 Tauri 打包）；
`docs/跨平台改造需求分析-Rust-Vue.md`（只在其验收标准中补充脚本/同步下线说明）。

## 不做的事

- 首期不实现局域网同步（FR-12）与脚本能力（FR-13）。删除 C++ 后这两项功能下线，
  需在发布说明中明示。
- 不迁移旧版 Windows Addin DLL 插件机制。

## 闸门

1. **G1 功能等价**：旧 `Ditto.db` / `Ditto.ini` 直接可用；加密密文双向可解；导入导出互通；
   采集过滤、去重、分组、置顶、裁剪行为一致。
2. **G2 可运行**：托盘常驻、热键呼出快速粘贴、粘贴注入、登录自启、关闭主窗口仍采集。
3. **G3 发布链路**：Tauri bundler 产出 MSI/NSIS；三平台 CI 绿；版本号单一真源。

三个闸门全部通过前，不得执行删除。

## 命名边界

产品显示名统一为 **RDitto**（窗口标题、托盘、安装包、桌面文件、App 包名）。以下内部标识
**保持不变**以维持数据与升级兼容，不在本次改名范围内：

- 数据目录 `%APPDATA%\Ditto`、数据库 `Ditto.db`、配置 `Ditto.ini`
- Linux 可执行文件名 `ditto`、包名 `ditto`、资源目录 `share/ditto`
- Rust crate 名 `ditto-core` / `ditto-platform`、包名 `ditto`、库名 `ditto_app`
- 注册表值名 `Ditto`（自启与安装标记）、SignPath 的 `project-slug`


## 验收

- `cargo test --workspace`、`cargo clippy --workspace --all-targets -- -D warnings`、`cargo fmt --check` 全绿。
- `web` 的 `npm run build`（含 `vue-tsc`）通过。
- 三平台 `rust.yml` 流水线通过，且仓库中不再存在 CMake/Qt 构建入口。
- `docs/adr/0001-ui-framework-qt6.md`、`GLOSSARY.md`、`ReadMe.md` 与版本流程文档描述与现状一致。
