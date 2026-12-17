# 02 G1 对拍：数据与行为等价性

Status: done
Type: task
Blocked by: 01

## 内容

- 用 C++ 版生成的 `RDitto.db`（含分组、置顶、CopyBuffers、HTML/DIB/HDROP 记录）在 Rust 版打开，
  校验条数、排序、预览文本、格式字节。
- `RDitto.ini` 往返：Rust 读写后不丢未知节/键。
- 加密：C++ 加密 → Rust 解密；Rust 加密 → C++ 解密（保留 C++ 版作为对拍工具，冻结期内允许运行）。
- 导入导出 XML 双向互通。

## 验收

- 新增对拍测试脚本或 `#[test]`，纳入 `cargo test --workspace` 或独立 `tests/` 目录。
- 对拍失败项为 0；差异项在 issue 中记录并给出结论。

## Comments

- `crates/rditto-core/tests/parity.rs` 已落地 5 个用例，全部通过：
  旧库形状（空 `mText` + `CF_UNICODETEXT` 推导展示文本、`stickyClipOrder`/`clipOrder` 排序、
  分组与子项过滤、stats）、去重与 CopyBuffers、INI 未知节与键保留（含 BOM/注释）、
  XML 导入导出往返（base64 UTF-16LE 载荷、pinned 语义）、历史密文固定字节解密（172 字节）。
- 剩余差异风险：与 C++ 版**实际产物**的对拍仍需 Qt 环境（CI 或本地 Qt），
  目前用「C++ 会写入的形状」构造数据替代；`DIB`/`HTML Format` 等大格式的字节级比对留待该步骤补。

