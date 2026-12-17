# 01 冻结 C++/Qt 并标注 legacy

Status: ready-for-agent
Type: task
Blocked by: —

## 内容

- ADR-0005 合入，C++/Qt 进入冻结期：只接受严重缺陷与安全修复。
- 在 `CMakeLists.txt` 顶部与 `core/`、`ui/` 的 README/注释中标注 legacy 与下线计划。
- 确认 `.github/workflows/rust.yml` 与 Qt 流水线并行运行，互不阻塞。

## 验收

- ADR-0005 存在且被 `docs/adr` 索引到。
- C++ 目录可定位到 legacy 标注。
- 两条流水线在同一 commit 上均可触发。
