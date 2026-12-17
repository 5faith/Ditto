//! Clipboard format model and conversions.
//!
//! Ported from `core/src/clip_format.cpp`. The textual format names are the ones
//! the legacy Windows database stores, so `Ditto.db` data migrated into
//! `RDitto.db` stays readable. Everything here is byte oriented and platform independent.

use std::collections::BTreeMap;

use serde::{Deserialize, Serialize};

pub const FORMAT_UNICODE_TEXT: &str = "CF_UNICODETEXT";
pub const FORMAT_TEXT: &str = "CF_TEXT";
pub const FORMAT_HTML: &str = "HTML Format";
pub const FORMAT_RTF: &str = "Rich Text Format";
pub const FORMAT_DIB: &str = "CF_DIB";
pub const FORMAT_PNG: &str = "PNG";
pub const FORMAT_HDROP: &str = "CF_HDROP";

/// Raw clipboard payloads keyed by platform format name.
pub type FormatMap = BTreeMap<String, Vec<u8>>;

const DROPFILES_HEADER_SIZE: usize = 20;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum FormatKind {
    UnicodeText,
    Text,
    Html,
    Rtf,
    Image,
    FileList,
    Custom,
}

/// Structured view of a clipboard payload used by the UI and by search.
#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct ClipContent {
    pub text: String,
    pub html: String,
    pub rtf: String,
    pub image_format: String,
    pub image_data: Vec<u8>,
    pub files: Vec<String>,
    pub custom_formats: BTreeMap<String, Vec<u8>>,
}

impl ClipContent {
    pub fn is_empty(&self) -> bool {
        self.text.is_empty()
            && self.html.is_empty()
            && self.rtf.is_empty()
            && self.image_data.is_empty()
            && self.files.is_empty()
            && self.custom_formats.is_empty()
    }
}

pub fn classify_format(format: &str) -> FormatKind {
    match format {
        FORMAT_UNICODE_TEXT => FormatKind::UnicodeText,
        FORMAT_TEXT => FormatKind::Text,
        FORMAT_HTML => FormatKind::Html,
        FORMAT_RTF => FormatKind::Rtf,
        FORMAT_DIB | FORMAT_PNG | "image/png" | "image/bmp" | "image/tiff" | "TIFF" => {
            FormatKind::Image
        }
        FORMAT_HDROP | "text/uri-list" => FormatKind::FileList,
        _ => FormatKind::Custom,
    }
}

fn push_code_point(out: &mut String, cp: u32) {
    match char::from_u32(cp) {
        Some(ch) => out.push(ch),
        None => out.push(char::REPLACEMENT_CHARACTER),
    }
}

/// Decode UTF-16LE bytes into UTF-8, stopping at the first NUL code unit.
pub fn utf16le_to_utf8(bytes: &[u8]) -> String {
    utf16_units_to_utf8(bytes, true)
}

fn utf16_units_to_utf8(bytes: &[u8], stop_at_nul: bool) -> String {
    let mut out = String::new();
    let units = bytes.len() / 2;
    let mut i = 0;
    while i < units {
        let unit = u16::from_le_bytes([bytes[i * 2], bytes[i * 2 + 1]]);
        if unit == 0 {
            if stop_at_nul {
                break;
            }
            i += 1;
            continue;
        }
        if (0xD800..=0xDBFF).contains(&unit) && i + 1 < units {
            let low = u16::from_le_bytes([bytes[(i + 1) * 2], bytes[(i + 1) * 2 + 1]]);
            if (0xDC00..=0xDFFF).contains(&low) {
                let cp = 0x10000 + (((unit - 0xD800) as u32) << 10 | (low - 0xDC00) as u32);
                push_code_point(&mut out, cp);
                i += 2;
                continue;
            }
        }
        push_code_point(&mut out, unit as u32);
        i += 1;
    }
    out
}

/// Decode UTF-8 into UTF-16LE bytes, byte-oriented like the C++ implementation.
pub fn utf8_to_utf16le(text: &str) -> Vec<u8> {
    let bytes = text.as_bytes();
    let mut out = Vec::with_capacity(bytes.len() * 2);
    let mut i = 0;
    while i < bytes.len() {
        let first = bytes[i];
        let mut cp: u32;
        let mut extra = 0usize;
        if first < 0x80 {
            cp = first as u32;
        } else if (first & 0xE0) == 0xC0 {
            cp = (first & 0x1F) as u32;
            extra = 1;
        } else if (first & 0xF0) == 0xE0 {
            cp = (first & 0x0F) as u32;
            extra = 2;
        } else if (first & 0xF8) == 0xF0 {
            cp = (first & 0x07) as u32;
            extra = 3;
        } else {
            cp = 0xFFFD;
        }
        i += 1;
        let mut consumed = 0usize;
        while consumed < extra && i < bytes.len() {
            let byte = bytes[i];
            if (byte & 0xC0) != 0x80 {
                cp = 0xFFFD;
                break;
            }
            cp = (cp << 6) | (byte & 0x3F) as u32;
            i += 1;
            consumed += 1;
        }
        if cp <= 0xFFFF {
            out.extend_from_slice(&(cp as u16).to_le_bytes());
        } else {
            let cp = cp - 0x10000;
            let high = 0xD800 + ((cp >> 10) as u16);
            let low = 0xDC00 + ((cp & 0x3FF) as u16);
            out.extend_from_slice(&high.to_le_bytes());
            out.extend_from_slice(&low.to_le_bytes());
        }
    }
    out
}

fn bytes_to_string(data: &[u8]) -> String {
    let mut end = data.len();
    while end > 0 && data[end - 1] == 0 {
        end -= 1;
    }
    String::from_utf8_lossy(&data[..end]).into_owned()
}

fn decode_file_list(data: &[u8]) -> Vec<String> {
    let mut files = Vec::new();
    if data.is_empty() {
        return files;
    }

    let mut offset = 0usize;
    if data.len() >= DROPFILES_HEADER_SIZE {
        let p_files = u32::from_le_bytes([data[0], data[1], data[2], data[3]]);
        let f_wide = i32::from_le_bytes([data[16], data[17], data[18], data[19]]);
        if p_files as usize == DROPFILES_HEADER_SIZE
            && f_wide != 0
            && (p_files as usize) < data.len()
        {
            offset = p_files as usize;
        }
    }

    let mut pos = offset;
    while pos + 1 < data.len() {
        let start = pos;
        let mut units = 0usize;
        while pos + 1 < data.len() {
            let unit = u16::from_le_bytes([data[pos], data[pos + 1]]);
            pos += 2;
            if unit == 0 {
                break;
            }
            units += 1;
        }
        if units == 0 {
            break;
        }
        let path = utf16_units_to_utf8(&data[start..start + units * 2], true);
        if !path.is_empty() {
            files.push(path);
        }
    }
    files
}

fn encode_file_list(files: &[String]) -> Vec<u8> {
    let mut out = vec![0u8; DROPFILES_HEADER_SIZE];
    out[0..4].copy_from_slice(&(DROPFILES_HEADER_SIZE as u32).to_le_bytes());
    out[16..20].copy_from_slice(&1i32.to_le_bytes());
    for file in files {
        out.extend_from_slice(&utf8_to_utf16le(file));
        out.extend_from_slice(&[0, 0]);
    }
    out.extend_from_slice(&[0, 0]);
    out
}

pub fn format_map_to_content(formats: &FormatMap) -> ClipContent {
    let mut content = ClipContent::default();

    if let Some(data) = formats.get(FORMAT_UNICODE_TEXT) {
        content.text = utf16le_to_utf8(data);
    }
    if content.text.is_empty() {
        if let Some(data) = formats.get(FORMAT_TEXT) {
            content.text = bytes_to_string(data);
        }
    }
    if content.text.is_empty() {
        for name in ["text/plain;charset=utf-8", "text/plain", "UTF8_STRING"] {
            if let Some(data) = formats.get(name) {
                content.text = bytes_to_string(data);
                break;
            }
        }
    }

    if let Some(data) = formats
        .get(FORMAT_HTML)
        .or_else(|| formats.get("text/html"))
    {
        content.html = bytes_to_string(data);
    }
    if let Some(data) = formats.get(FORMAT_RTF).or_else(|| formats.get("text/rtf")) {
        content.rtf = bytes_to_string(data);
    }

    for (name, data) in formats {
        match classify_format(name) {
            FormatKind::Image => {
                if content.image_data.is_empty() || name == FORMAT_PNG {
                    content.image_format = name.clone();
                    content.image_data = data.clone();
                }
            }
            FormatKind::FileList => {
                if name == FORMAT_HDROP || content.files.is_empty() {
                    content.files = decode_file_list(data);
                }
            }
            FormatKind::Custom => {
                content.custom_formats.insert(name.clone(), data.clone());
            }
            _ => {}
        }
    }

    content
}

pub fn content_to_format_map(content: &ClipContent) -> FormatMap {
    let mut formats = FormatMap::new();
    if !content.text.is_empty() {
        formats.insert(
            FORMAT_UNICODE_TEXT.to_string(),
            utf8_to_utf16le(&content.text),
        );
    }
    if !content.html.is_empty() {
        formats.insert(FORMAT_HTML.to_string(), content.html.as_bytes().to_vec());
    }
    if !content.rtf.is_empty() {
        formats.insert(FORMAT_RTF.to_string(), content.rtf.as_bytes().to_vec());
    }
    if !content.image_data.is_empty() {
        let name = if content.image_format.is_empty() {
            FORMAT_PNG.to_string()
        } else {
            content.image_format.clone()
        };
        formats.insert(name, content.image_data.clone());
    }
    if !content.files.is_empty() {
        formats.insert(FORMAT_HDROP.to_string(), encode_file_list(&content.files));
    }
    for (name, data) in &content.custom_formats {
        formats.entry(name.clone()).or_insert_with(|| data.clone());
    }
    formats
}

/// Display label used when a clip has no plain text.
pub fn content_preview(content: &ClipContent) -> String {
    if !content.text.is_empty() {
        return content.text.clone();
    }
    if !content.files.is_empty() {
        return content.files.join("\n");
    }
    if !content.html.is_empty() {
        return "[HTML]".to_string();
    }
    if !content.rtf.is_empty() {
        return "[RTF]".to_string();
    }
    if !content.image_data.is_empty() {
        return "[Image]".to_string();
    }
    if let Some(name) = content.custom_formats.keys().next() {
        return format!("[{name}]");
    }
    String::new()
}

/// CRC-32 (IEEE) used for de-duplication and legacy `Main.CRC` compatibility.
pub fn crc32_of(data: &[u8]) -> u32 {
    crc32fast::hash(data)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn utf16_roundtrip() {
        let text = "Hello 世界 😀";
        let encoded = utf8_to_utf16le(text);
        assert_eq!(encoded.len(), 22);
        assert_eq!(utf16le_to_utf8(&encoded), text);
    }

    #[test]
    fn format_map_roundtrip() {
        let mut content = ClipContent {
            text: "clip text".into(),
            html: "<b>clip</b>".into(),
            rtf: "{\\rtf1 clip}".into(),
            image_format: FORMAT_PNG.into(),
            image_data: vec![0x89, b'P', b'N', b'G', 1, 2, 3],
            files: vec!["/tmp/a.txt".into(), "/tmp/b 中文.txt".into()],
            ..ClipContent::default()
        };
        content
            .custom_formats
            .insert("MyCustomFormat".into(), vec![1, 2, 3, 4]);

        let formats = content_to_format_map(&content);
        for name in [
            FORMAT_UNICODE_TEXT,
            FORMAT_HTML,
            FORMAT_RTF,
            FORMAT_PNG,
            FORMAT_HDROP,
            "MyCustomFormat",
        ] {
            assert!(formats.contains_key(name), "missing {name}");
        }

        let decoded = format_map_to_content(&formats);
        assert_eq!(decoded.text, content.text);
        assert_eq!(decoded.html, content.html);
        assert_eq!(decoded.rtf, content.rtf);
        assert_eq!(decoded.image_format, content.image_format);
        assert_eq!(decoded.image_data, content.image_data);
        assert_eq!(decoded.files, content.files);
        assert_eq!(
            decoded.custom_formats.get("MyCustomFormat"),
            content.custom_formats.get("MyCustomFormat")
        );
    }

    #[test]
    fn preview_fallbacks() {
        let mut content = ClipContent::default();
        assert!(content_preview(&content).is_empty());
        content.files = vec!["a".into(), "b".into()];
        assert_eq!(content_preview(&content), "a\nb");
        content.files.clear();
        content.image_data = vec![1];
        assert_eq!(content_preview(&content), "[Image]");
        content.image_data.clear();
        content.custom_formats.insert("Foo".into(), vec![1]);
        assert_eq!(content_preview(&content), "[Foo]");
    }

    #[test]
    fn crc32_known_values() {
        assert_eq!(crc32_of(b"123456789"), 0xCBF4_3926);
        assert_eq!(crc32_of(b""), 0);
    }

    #[test]
    fn classify_formats() {
        assert_eq!(
            classify_format(FORMAT_UNICODE_TEXT),
            FormatKind::UnicodeText
        );
        assert_eq!(classify_format(FORMAT_HTML), FormatKind::Html);
        assert_eq!(classify_format(FORMAT_RTF), FormatKind::Rtf);
        assert_eq!(classify_format(FORMAT_PNG), FormatKind::Image);
        assert_eq!(classify_format(FORMAT_HDROP), FormatKind::FileList);
        assert_eq!(classify_format("X-Custom"), FormatKind::Custom);
    }
}
