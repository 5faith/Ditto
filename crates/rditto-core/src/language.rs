//! Language pack parsing, ported from `core/src/language.cpp`.
//!
//! Legacy language XML files declare `LanguageCode` and contain
//! `<Item English_Text="Paste">粘贴</Item>` entries; the English text is the
//! lookup key, with an optional `\tCtrl-V` accelerator suffix stripped.

use std::collections::BTreeMap;
use std::fs;
use std::path::Path;

use regex::Regex;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct LanguageCatalog {
    language_code: String,
    entries: BTreeMap<String, String>,
}

impl LanguageCatalog {
    /// Loads from file and keeps the file stem as the language code when the
    /// XML omits the `LanguageCode` attribute.
    pub fn from_file(path: impl AsRef<Path>) -> (LanguageCatalog, bool) {
        let path = path.as_ref();
        let Ok(bytes) = fs::read(path) else {
            return (LanguageCatalog::default(), false);
        };
        let xml = repair_utf8(&bytes);
        let mut catalog = LanguageCatalog::default();
        catalog.parse(&xml);
        if catalog.language_code.is_empty() {
            catalog.language_code = path
                .file_stem()
                .map(|stem| stem.to_string_lossy().into_owned())
                .unwrap_or_default();
        }
        (catalog, true)
    }

    pub fn from_xml(xml: &str) -> LanguageCatalog {
        let mut catalog = LanguageCatalog::default();
        catalog.parse(xml);
        catalog
    }

    fn parse(&mut self, xml: &str) {
        self.language_code.clear();
        self.entries.clear();

        let code_re = Regex::new(r#"LanguageCode\s*=\s*"([^"]*)""#).expect("static regex");
        if let Some(captures) = code_re.captures(xml) {
            self.language_code = captures[1].to_string();
        }

        let item_re = Regex::new(r"<Item\b([^>]*)>([^<]*)</Item\s*>").expect("static regex");
        let english_re = Regex::new(r#"English_Text\s*=\s*"([^"]*)""#).expect("static regex");
        for captures in item_re.captures_iter(xml) {
            let attrs = &captures[1];
            let value = unescape_xml(&captures[2]);
            if value.is_empty() {
                continue;
            }
            if let Some(english) = english_re.captures(attrs) {
                let key = unescape_xml(&english[1]);
                let key = match key.find('\t') {
                    Some(tab) => key[..tab].to_string(),
                    None => key,
                };
                self.entries.insert(key, value);
            }
        }
    }

    pub fn language_code(&self) -> &str {
        &self.language_code
    }

    pub fn len(&self) -> usize {
        self.entries.len()
    }

    pub fn is_empty(&self) -> bool {
        self.entries.is_empty()
    }

    pub fn entries(&self) -> &BTreeMap<String, String> {
        &self.entries
    }

    /// Returns the translated text, or the English key when missing.
    pub fn translate(&self, english_text: &str) -> String {
        self.entries
            .get(english_text)
            .cloned()
            .unwrap_or_else(|| english_text.to_string())
    }
}

/// Repairs stray Latin-1 bytes in files that declare UTF-8.
fn repair_utf8(bytes: &[u8]) -> String {
    let mut out: Vec<u8> = Vec::with_capacity(bytes.len());
    let mut index = 0usize;
    while index < bytes.len() {
        let first = bytes[index];
        if first < 0x80 {
            out.push(first);
            index += 1;
            continue;
        }
        let length = if (first & 0xE0) == 0xC0 {
            2
        } else if (first & 0xF0) == 0xE0 {
            3
        } else if (first & 0xF8) == 0xF0 {
            4
        } else {
            0
        };
        let mut valid = length > 0 && index + length <= bytes.len();
        if valid && length == 2 && first < 0xC2 {
            valid = false;
        }
        if valid {
            for offset in 1..length {
                if (bytes[index + offset] & 0xC0) != 0x80 {
                    valid = false;
                    break;
                }
            }
        }
        if valid {
            out.extend_from_slice(&bytes[index..index + length]);
            index += length;
        } else {
            out.push(0xC0 | (first >> 6));
            out.push(0x80 | (first & 0x3F));
            index += 1;
        }
    }
    String::from_utf8_lossy(&out).into_owned()
}

fn unescape_xml(value: &str) -> String {
    let mut out = String::with_capacity(value.len());
    let bytes = value.as_bytes();
    let mut index = 0usize;
    while index < bytes.len() {
        if bytes[index] == b'&' {
            if let Some(semi_offset) = value[index..].find(';') {
                let semi = index + semi_offset;
                let entity = &value[index + 1..semi];
                let replacement = match entity {
                    "amp" => Some('&'),
                    "lt" => Some('<'),
                    "gt" => Some('>'),
                    "quot" => Some('"'),
                    "apos" => Some('\''),
                    _ => {
                        if let Some(rest) = entity.strip_prefix('#') {
                            let code = if let Some(hex) =
                                rest.strip_prefix('x').or_else(|| rest.strip_prefix('X'))
                            {
                                u32::from_str_radix(hex, 16).ok()
                            } else {
                                rest.parse::<u32>().ok()
                            };
                            code.and_then(char::from_u32)
                        } else {
                            None
                        }
                    }
                };
                if let Some(ch) = replacement {
                    out.push(ch);
                    index = semi + 1;
                    continue;
                }
            }
        }
        let ch_len = value[index..]
            .chars()
            .next()
            .map(char::len_utf8)
            .unwrap_or(1);
        out.push_str(&value[index..index + ch_len]);
        index += ch_len;
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn language_xml_parsing() {
        let inline = "<RDitto_Language_File LanguageCode=\"TST\">\
                      <RDitto_Right_Click_Menu><Item English_Text=\"Paste\tCtrl-V\" ID=\"1\">粘贴</Item>\
                      </RDitto_Right_Click_Menu></RDitto_Language_File>";
        let catalog = LanguageCatalog::from_xml(inline);
        assert_eq!(catalog.language_code(), "TST");
        assert_eq!(catalog.translate("Paste"), "粘贴");
        assert_eq!(catalog.translate("Untranslated Key"), "Untranslated Key");
    }

    #[test]
    fn parses_bundled_language_file() {
        let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("../../resources/Language/Chinese Simplified.xml");
        let (catalog, loaded) = LanguageCatalog::from_file(&path);
        assert!(loaded, "failed to load {}", path.display());
        assert_eq!(catalog.language_code(), "CHN");
        assert!(catalog.len() > 100);
        assert_eq!(catalog.translate("Groups"), "组");
    }
}
