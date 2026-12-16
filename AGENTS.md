# AGENTS.md

## 基本要求

- 保持改动最小化，只修改与任务直接相关的文件。
- 遵循现有代码风格与项目结构，不要引入无关的重构或依赖。

## Git 操作

- 除非用户明确要求，否则不要自动执行 `git commit`、`git push` 或创建 PR。

## 版本升级

版本号采用语义化版本 `vMAJOR.MINOR.PATCH`，升级时按顺序执行：

1. 同步修改以下版本号位置：
   - `CMakeLists.txt`：`project(Ditto VERSION X.Y.Z ...)`
   - `ui/src/settings_dialog.cpp`：关于页显示的 `Version X.Y.Z`
   - `packaging/windows/ditto.iss`：`#define MyAppVersion "X.Y.Z"`
   - `docs/adr/0003-platform-matrix-versioning-release.md` 中的当前版本说明（如有）
2. 本地验证构建与测试通过后，提交并推送 `master`。
3. 创建并推送新标签 `vX.Y.Z`（需匹配 `v[0-9]+.[0-9]+.[0-9]+`），触发 `Build and Release` 工作流：
   ```bash
   git tag -a vX.Y.Z -m "Ditto vX.Y.Z"
   git push origin vX.Y.Z
   ```
4. 不要强制移动已发布的旧标签；版本升级一律使用新标签。
5. 工作流会在三平台构建并创建 **draft** GitHub Release，需人工检查后发布。

## Tool
### CodeGraph

In repositories indexed by CodeGraph (a `.codegraph/` directory exists at the repo root), reach for it BEFORE grep/find or reading files when you need to understand or locate code:

* **MCP tool** (when available): `codegraph_explore` answers most code questions in one call — the relevant symbols' verbatim source plus the call paths between them, including dynamic-dispatch hops grep can't follow. Name a file or symbol in the query to read its current line-numbered source. If it's listed but deferred, load it by name via tool search.
* **Shell** (always works): `codegraph explore "<symbol names or question>"` prints the same output.

If there is no `.codegraph/` directory, skip CodeGraph entirely — indexing is the user's decision.

## Agent skills

### Issue tracker

Issues and specs are tracked as local Markdown files under `.scratch/`. See `docs/agents/issue-tracker.md`.

### Triage labels

Default canonical triage labels (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context layout: root `GLOSSARY.md` and `docs/adr/`. See `docs/agents/domain.md`.