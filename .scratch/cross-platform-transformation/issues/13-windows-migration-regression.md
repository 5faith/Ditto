Status: resolved
Completed: 2026-12-16 — Win32 平台后端、Qt UI、旧数据库兼容测试与 Windows 打包/CI 配置已落地；旧 MFC 代码已清理，旧 MSBuild workflow 已替换为跨平台 `build.yml` / `pull_request.yml`
Type: task
Blocked by: 03, 04, 05, 06, 07, 08

# Windows 迁移回归、功能对齐与打包签名保留（M2）

## 背景

改造的硬性约束是 Windows 现有能力不回退。新版架构/UI 在 Windows 上落地后，需逐项对齐现有功能、数据与性能，并保留安装包、便携 ZIP 与 SignPath 签名流程。

## 范围

- 基于新架构与新 UI 的 Windows 版本实现（整合 issues/03–08 的实现），对齐现有核心功能与交互行为。
- 数据兼容验收：旧版 `RDitto.db` 与 INI 配置可直接打开/升级；自定义路径可用。
- 现有发布能力保留与衔接：
  - Inno Setup 安装包、`RDittoPortable`（统一为 `*-windows-x64-portable.zip` 命名规范）
  - SignPath 代码签名与现有 `.github/workflows/build.yml` 流程
  - 按 issues/01（Q5）决定是否保留 x86 构建
- 性能与稳定性回归对比（空闲 CPU、采集延迟、搜索响应、长期运行）。
- 更新 Windows 用户文档/发布说明（数据迁移注意事项、已知限制）。

## 验收标准

- Windows 10/11 x64 上 FR-01–FR-10 核心功能逐项通过验收，与现版本对比无明显退化。
- 旧版数据库与配置升级验证通过，数据无丢失。
- 安装包与便携 ZIP 可生产且签名流程正常；PR/push 构建不回归。
- 无明显内存/资源泄漏与崩溃回归。
