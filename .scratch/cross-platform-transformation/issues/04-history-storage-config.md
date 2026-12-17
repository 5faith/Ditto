Status: resolved
Completed: 2026-12-16 — SQLite schema/触发器兼容、旧数据读取、搜索/分组/去重/导入导出及 INI 配置测试通过；支持按条数/总大小自动裁剪（保留置顶）
Type: task
Blocked by: 02

# 历史数据管理、存储兼容与配置路径（FR-02、FR-06）

## 背景

历史记录与配置是 RDitto 的核心价值。改造需保持 `RDitto.db` schema 兼容与旧数据可升级，同时符合三平台数据目录规范。

## 范围

- 基于 SQLite3MC/CppSQLite3 实现核心层历史数据访问：列表、搜索（普通/通配符/正则）、分组、置顶、删除、去重、条数/大小限制、排序。
- 保持现有数据库 schema 与 `RDitto.db` 兼容；实现旧版数据库打开/升级校验；跨平台读取不破坏结构。
- 配置存储统一：保留 INI 配置项语义；`IPaths`/`IConfigStore` 按平台解析路径：
  - Windows：`%APPDATA%` / `%LOCALAPPDATA%`（兼容现有路径与部分注册表读取逻辑）
  - macOS：`~/Library/Application Support/RDitto`
  - Linux：`~/.config/RDitto`、`~/.local/share/RDitto`
- 支持自定义数据库路径、导入/导出记录（FR-02）。
- 异常恢复与可靠性：数据库 busy timeout、损坏检测/备份策略、WAL 等（结合现有实现评估）。

## 验收标准

- 旧版 Windows `RDitto.db` 可被打开并完成升级，数据不丢失、结构不被破坏。
- 三平台历史记录重启后持久保留；导入/导出往返结果一致。
- 搜索/过滤/分组/去重行为与现版本语义一致。
- 核心层单元测试覆盖数据库迁移、搜索、导入导出。
