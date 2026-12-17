# 04 G3 发布链路：Tauri 打包与版本单一真源

Status: ready-for-agent
Type: task
Blocked by: 03

## 内容

- 用 Tauri bundler 产出 MSI/NSIS，替代 `packaging/windows/rditto.iss`；保留便携 ZIP（若继续承诺）。
- 版本号单一真源：`Cargo.toml` workspace `version` + `src-tauri/tauri.conf.json`；
  前端「关于」经 IPC 读取，不再多处手改。
- 改写 `AGENTS.md` 版本升级流程（移除 `CMakeLists.txt`、`ui/src/settings_dialog.cpp`、`rditto.iss` 三处）。
- 三平台 `rust.yml` 全绿；标签 `vX.Y.Z` 触发的 draft Release 产出三平台安装包。

## 验收

- 本地可产出可安装包并完成一次安装/运行/卸载。
- `AGENTS.md` 中的版本流程与实际文件一致。
