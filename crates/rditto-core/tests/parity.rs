//! G1 对拍测试：验证 Rust 实现与 C++/Qt 版的数据与行为等价性。
//!
//! 这些测试不依赖 C++ 构建：它们用「C++ 版会写入的形状」构造数据库、INI 与 XML
//! （同样的表结构、`CF_UNICODETEXT` 以 UTF-16LE 存储、`clipOrder` 浮点排序、
//! `MainDeletes` 触发器语义），再用 Rust 仓储读取，断言结果一致。
//!
//! 加密用例使用固定的历史密文字节（`v4.0.2` 线格式），用于锁定报文格式，
//! 与 C++ 版对拍的补充样例在 CI 有 Qt 环境后追加。

use std::path::PathBuf;

use rditto_core::clip_format::{utf8_to_utf16le, FORMAT_UNICODE_TEXT};
use rditto_core::{ClipFilter, ClipRepository, ConfigStore, Crypto, FormatMap};

const LEGACY_CIPHERTEXT_HEX: &str = concat!(
    "bf68fc1829786dadfc3c137aecf8266b9f5c7d2b4f75a64db94a6a20caf731f6",
    "fe5a9c13da6235bffaa29ee23032e92467a961554c28fcb85edcd5b23bcac6c2",
    "b038c47ce4fd68d8a508305ef0f32819cabf288d5123af1f178285bfe77a2c3c",
    "42b814993757fe9e00471715a9aa8d843979369857182392f08daf674d2e0fde",
    "b9f581a92c0cc9bba0860100de74ed7d94c663bf113143589e55dbae83f16557",
    "01d9271404a58465bcc92392",
);

fn temp_dir(name: &str) -> PathBuf {
    let nanos = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|duration| duration.as_nanos())
        .unwrap_or(0);
    let dir = std::env::temp_dir().join(format!(
        "rditto-parity-{name}-{}-{nanos}",
        std::process::id()
    ));
    std::fs::create_dir_all(&dir).expect("create temp dir");
    dir
}

fn utf16_text_payload(text: &str) -> Vec<u8> {
    let mut payload = utf8_to_utf16le(text);
    // Win32 剪贴板文本以两个 NUL 字节结尾，C++ 版会原样写入 Data 表。
    payload.extend_from_slice(&[0, 0]);
    payload
}

/// 按 C++ 版 `ClipRepository` 的写入方式插入一行 `Main`。
fn insert_legacy_clip(
    conn: &rusqlite::Connection,
    date: i64,
    text: &str,
    clip_order: f64,
    sticky_order: f64,
    parent_id: i64,
    is_group: i64,
) -> i64 {
    conn.execute(
        "INSERT INTO Main(lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, lParentID, \
         QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, \
         stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, GlobalMoveToGroupShortCut) \
         VALUES(?, ?, 0, 0, 0, ?, ?, ?, ?, ?, 0, 0, ?, 0, 0, 0)",
        rusqlite::params![
            date,
            text,
            is_group,
            parent_id,
            text,
            clip_order,
            clip_order,
            sticky_order
        ],
    )
    .expect("insert Main row");
    conn.last_insert_rowid()
}

fn insert_legacy_format(conn: &rusqlite::Connection, clip_id: i64, name: &str, data: &[u8]) {
    conn.execute(
        "INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)",
        rusqlite::params![clip_id, name, data],
    )
    .expect("insert Data row");
}

#[test]
fn legacy_rows_are_read_like_cpp() {
    let dir = temp_dir("legacy-read");
    let repo = ClipRepository::open(dir.join("RDitto.db")).expect("open repository");
    let conn = repo.connection();

    // 空 mText + CF_UNICODETEXT：C++ 版展示文本由格式内容推导。
    let alpha_id = insert_legacy_clip(conn, 1_000, "", 1_000.0, 0.0, 0, 0);
    let alpha = utf16_text_payload("alpha");
    insert_legacy_format(conn, alpha_id, FORMAT_UNICODE_TEXT, &alpha);

    let beta_id = insert_legacy_clip(conn, 2_000, "beta", 2_000.0, 0.0, 0, 0);
    insert_legacy_format(
        conn,
        beta_id,
        FORMAT_UNICODE_TEXT,
        &utf16_text_payload("beta"),
    );

    // 置顶记录：stickyClipOrder 非 0，排序优先于 clipOrder。
    let pinned_id = insert_legacy_clip(conn, 500, "pinned", 500.0, 1.0, 0, 0);
    insert_legacy_format(
        conn,
        pinned_id,
        FORMAT_UNICODE_TEXT,
        &utf16_text_payload("pinned"),
    );

    // 分组行只在 include_groups 时出现。
    let group_id = insert_legacy_clip(conn, 300, "分组", 300.0, 0.0, 0, 1);
    let in_group_id = insert_legacy_clip(conn, 400, "in group", 400.0, 0.0, group_id, 0);
    insert_legacy_format(
        conn,
        in_group_id,
        FORMAT_UNICODE_TEXT,
        &utf16_text_payload("in group"),
    );

    let clips = repo.clips(&ClipFilter::default()).expect("list clips");
    assert_eq!(
        clips
            .iter()
            .map(|clip| clip.text.as_str())
            .collect::<Vec<_>>(),
        vec!["pinned", "beta", "alpha", "in group"]
    );
    assert!(clips[0].pinned());
    assert_eq!(clips[2].quick_paste_text, "alpha");

    let with_groups = repo
        .clips(&ClipFilter {
            parent_id: -1,
            include_groups: true,
            limit: 0,
        })
        .expect("list clips with groups");
    assert_eq!(with_groups.len(), 5);
    assert!(with_groups.iter().any(|clip| clip.is_group));

    let children = repo
        .clips(&ClipFilter {
            parent_id: group_id,
            include_groups: false,
            limit: 0,
        })
        .expect("list group children");
    assert_eq!(children.len(), 1);
    assert_eq!(children[0].text, "in group");

    let stats = repo.stats().expect("stats");
    assert_eq!(stats.clip_count, 4);
    assert_eq!(stats.group_count, 1);
    assert_eq!(stats.oldest_date, 400);
    assert_eq!(stats.newest_date, 2_000);
    assert_eq!(
        stats.format_bytes,
        (alpha.len() + "beta".len() * 2 + 2 + "pinned".len() * 2 + 2 + "in group".len() * 2 + 2)
            as i64
    );

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn dedupe_and_copy_buffers_match_cpp_semantics() {
    let dir = temp_dir("dedupe");
    let repo = ClipRepository::open(dir.join("RDitto.db")).expect("open repository");

    let mut formats = FormatMap::new();
    formats.insert(FORMAT_UNICODE_TEXT.to_string(), utf16_text_payload("dup"));

    let first = repo.add_content(&formats, 0, true).expect("first add");
    let second = repo.add_content(&formats, 0, true).expect("second add");
    assert_eq!(first, second, "相同内容应复用同一条记录");
    assert_eq!(repo.count_clips(false).expect("count"), 1);

    assert!(repo.assign_copy_buffer(1, first).expect("assign buffer"));
    assert!(repo
        .assign_copy_buffer(1, first)
        .expect("assign is idempotent"));
    let buffered = repo.clips_in_copy_buffer(1).expect("buffer clips");
    assert_eq!(buffered.len(), 1);
    assert_eq!(buffered[0].id, first);

    assert!(repo.remove_from_copy_buffer(1, first).expect("remove"));
    assert!(repo
        .clips_in_copy_buffer(1)
        .expect("buffer clips")
        .is_empty());

    // 删除时依赖触发器清理 Data 行，Rust 版同时做显式兜底删除。
    assert!(repo.delete_clip(first).expect("delete"));
    assert_eq!(repo.total_data_bytes().expect("data bytes"), 0);

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn ini_roundtrip_preserves_unknown_keys() {
    let dir = temp_dir("ini");
    let path = dir.join("RDitto.ini");

    let mut original = String::from("\u{feff}");
    original.push_str("; 旧版注释\n[General]\nAutoStart=1\nMaxClips=100\n");
    original.push_str("\n[Plugin.Unknown]\nFoo=Bar\nNumber=42\n");
    std::fs::write(&path, original).expect("write ini");

    let mut config = ConfigStore::new(&path);
    assert!(config.get_bool("General", "AutoStart", false));
    assert_eq!(config.get_int("General", "MaxClips", 0), 100);
    assert_eq!(config.get_string("Plugin.Unknown", "Foo", ""), "Bar");

    config.set_string("General", "MaxClips", "50");
    config.set_string("QuickPaste", "Hotkey", "Ctrl+`");
    config.save().expect("save ini");

    let reloaded = ConfigStore::new(&path);
    assert_eq!(reloaded.get_int("General", "MaxClips", 0), 50);
    assert_eq!(reloaded.get_string("QuickPaste", "Hotkey", ""), "Ctrl+`");
    assert_eq!(reloaded.get_string("Plugin.Unknown", "Foo", ""), "Bar");
    assert_eq!(reloaded.get_string("Plugin.Unknown", "Number", ""), "42");

    let _ = std::fs::remove_dir_all(&dir);
}

const BASE64_ALPHABET: &[u8; 64] =
    b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

fn base64_encode(data: &[u8]) -> String {
    let mut out = String::new();
    for chunk in data.chunks(3) {
        let first = chunk[0] as u32;
        let second = *chunk.get(1).unwrap_or(&0) as u32;
        let third = *chunk.get(2).unwrap_or(&0) as u32;
        let bits = (first << 16) | (second << 8) | third;
        out.push(BASE64_ALPHABET[((bits >> 18) & 0x3f) as usize] as char);
        out.push(BASE64_ALPHABET[((bits >> 12) & 0x3f) as usize] as char);
        out.push(if chunk.len() > 1 {
            BASE64_ALPHABET[((bits >> 6) & 0x3f) as usize] as char
        } else {
            '='
        });
        out.push(if chunk.len() > 2 {
            BASE64_ALPHABET[(bits & 0x3f) as usize] as char
        } else {
            '='
        });
    }
    out
}

#[test]
fn xml_import_export_matches_legacy_shape() {
    let dir = temp_dir("xml");
    let payload = utf16_text_payload("legacy & text");
    let xml = format!(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<RDittoExport version=\"1\">\n  \
         <Clip id=\"1\" date=\"1700000000000\" parentId=\"0\" isGroup=\"0\" pinned=\"1\" \
         dontAutoDelete=\"0\" shortcut=\"0\" globalShortcut=\"0\" crc=\"0\" \
         text=\"legacy &amp; text\" quickPasteText=\"legacy &amp; text\">\n    \
         <Format name=\"CF_UNICODETEXT\">{}</Format>\n  </Clip>\n</RDittoExport>\n",
        base64_encode(&payload)
    );

    let source = ClipRepository::open(dir.join("source.db")).expect("open source");
    assert_eq!(source.import_xml(&xml).expect("import"), 1);

    let clips = source.clips(&ClipFilter::default()).expect("list");
    assert_eq!(clips.len(), 1);
    assert_eq!(clips[0].text, "legacy & text");
    assert!(clips[0].pinned());
    assert_eq!(clips[0].formats.len(), 1);
    assert_eq!(clips[0].formats[0].name, FORMAT_UNICODE_TEXT);
    assert_eq!(clips[0].formats[0].data, payload);

    let exported = source.export_xml().expect("export");
    assert!(exported.contains(&format!(
        "<Format name=\"CF_UNICODETEXT\">{}</Format>",
        base64_encode(&payload)
    )));
    assert!(exported.contains("text=\"legacy &amp; text\""));

    let target = ClipRepository::open(dir.join("target.db")).expect("open target");
    assert_eq!(target.import_xml(&exported).expect("re-import"), 1);
    let roundtrip = target.clips(&ClipFilter::default()).expect("list");
    assert_eq!(roundtrip.len(), 1);
    assert_eq!(roundtrip[0].text, clips[0].text);
    assert_eq!(roundtrip[0].formats, clips[0].formats);

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn legacy_ciphertext_still_decrypts() {
    let cipher: Vec<u8> = (0..LEGACY_CIPHERTEXT_HEX.len())
        .step_by(2)
        .map(|index| u8::from_str_radix(&LEGACY_CIPHERTEXT_HEX[index..index + 2], 16).unwrap())
        .collect();

    // 140 字节头 + 32 字节密文（16 字节明文 + PKCS7 填充）。
    assert_eq!(cipher.len(), 172);

    let plain = Crypto::decrypt(&cipher, "ditto-parity").expect("decrypt legacy ciphertext");
    assert_eq!(
        String::from_utf8_lossy(&plain),
        "Ditto parity fixture 你好"
    );
    assert!(Crypto::decrypt(&cipher, "wrong-password").is_err());
}
