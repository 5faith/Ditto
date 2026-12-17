//! Theme XML parsing, ported from `core/src/theme.cpp`.
//!
//! The legacy format is a flat list of elements such as
//! `<ListBoxSelectedBG>RGB(30, 116, 211)</ListBoxSelectedBG>`; values are
//! exposed as-is so the frontend can map them to CSS custom properties.

use std::collections::BTreeMap;
use std::fs;
use std::path::Path;

use serde::{Deserialize, Serialize};

use crate::error::{RDittoError, Result};

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct Theme {
    pub entries: BTreeMap<String, String>,
}

impl Theme {
    pub fn from_xml(xml: &str) -> Theme {
        let mut theme = Theme::default();
        for (name, value) in parse_elements(xml) {
            theme.entries.insert(name, value.trim().to_string());
        }
        theme
    }

    pub fn load_from_file(path: impl AsRef<Path>) -> Result<Theme> {
        let path = path.as_ref();
        let bytes = fs::read(path).map_err(|_| {
            RDittoError::message(format!("Failed to open theme file: {}", path.display()))
        })?;
        Ok(Theme::from_xml(&String::from_utf8_lossy(&bytes)))
    }

    pub fn classic() -> Theme {
        Theme::from_pairs([
            ("CaptionLeft", "RGB(122, 150, 223)"),
            ("CaptionRight", "RGB(157, 185, 235)"),
            ("CaptionTextColor", "RGB(255, 255, 255)"),
            ("ListBoxOddRowsBG", "RGB(255, 255, 255)"),
            ("ListBoxEvenRowsBG", "RGB(240, 240, 240)"),
            ("ListBoxOddRowsText", "RGB(0, 0, 0)"),
            ("ListBoxEvenRowsText", "RGB(0, 0, 0)"),
            ("ListBoxSelectedBG", "RGB(30, 116, 211)"),
            ("ListBoxSelectedText", "RGB(255, 255, 255)"),
            ("MainWindowBG", "RGB(240, 240, 240)"),
        ])
    }

    pub fn dark() -> Theme {
        Theme::from_pairs([
            ("CaptionLeft", "RGB(45, 53, 66)"),
            ("CaptionRight", "RGB(60, 70, 85)"),
            ("CaptionTextColor", "RGB(240, 240, 240)"),
            ("ListBoxOddRowsBG", "RGB(32, 35, 40)"),
            ("ListBoxEvenRowsBG", "RGB(42, 46, 52)"),
            ("ListBoxOddRowsText", "RGB(230, 230, 230)"),
            ("ListBoxEvenRowsText", "RGB(230, 230, 230)"),
            ("ListBoxSelectedBG", "RGB(0, 120, 215)"),
            ("ListBoxSelectedText", "RGB(255, 255, 255)"),
            ("MainWindowBG", "RGB(28, 30, 34)"),
        ])
    }

    fn from_pairs<const N: usize>(pairs: [(&str, &str); N]) -> Theme {
        let mut theme = Theme::default();
        for (key, value) in pairs {
            theme.entries.insert(key.to_string(), value.to_string());
        }
        theme
    }

    pub fn get(&self, key: &str, fallback: &str) -> String {
        self.entries
            .get(key)
            .cloned()
            .unwrap_or_else(|| fallback.to_string())
    }

    pub fn rgb(&self, key: &str) -> Option<(u8, u8, u8)> {
        self.entries.get(key).and_then(|value| parse_rgb(value))
    }
}

fn parse_rgb(value: &str) -> Option<(u8, u8, u8)> {
    let start = value.find("RGB")?;
    let rest = &value[start + 3..];
    let open = rest.find('(')?;
    let close = rest.find(')')?;
    if close < open {
        return None;
    }
    let parts: Vec<&str> = rest[open + 1..close].split(',').collect();
    if parts.len() != 3 {
        return None;
    }
    let mut channels = [0u8; 3];
    for (index, part) in parts.iter().enumerate() {
        let digits: String = part.chars().filter(|c| c.is_ascii_digit()).collect();
        channels[index] = digits.parse::<u8>().ok()?;
    }
    Some((channels[0], channels[1], channels[2]))
}

/// Minimal element scanner: records `name -> text` for elements whose content
/// contains no nested markup, matching the legacy regex behaviour.
fn parse_elements(xml: &str) -> Vec<(String, String)> {
    let bytes = xml.as_bytes();
    let mut result = Vec::new();
    let mut index = 0usize;
    while let Some(offset) = xml[index..].find('<') {
        let tag_start = index + offset;
        let mut cursor = tag_start + 1;
        if cursor >= bytes.len() {
            break;
        }
        // Skip closing / comment / declaration tags.
        let first = bytes[cursor];
        if !(first.is_ascii_alphabetic() || first == b'_') {
            match xml[cursor..].find('>') {
                Some(end) => {
                    index = cursor + end + 1;
                    continue;
                }
                None => break,
            }
        }
        let name_start = cursor;
        while cursor < bytes.len()
            && (bytes[cursor].is_ascii_alphanumeric() || bytes[cursor] == b'_')
        {
            cursor += 1;
        }
        let name = &xml[name_start..cursor];
        let Some(tag_end_offset) = xml[cursor..].find('>') else {
            break;
        };
        let content_start = cursor + tag_end_offset + 1;
        let Some(content_len) = xml[content_start..].find('<') else {
            break;
        };
        let content_end = content_start + content_len;
        let closing = &xml[content_end + 1..];
        let closes_element = closing
            .strip_prefix('/')
            .map(|rest| rest.trim_start().starts_with(name))
            .unwrap_or(false);
        if closes_element {
            let value = &xml[content_start..content_end];
            result.push((name.to_string(), value.to_string()));
            let Some(close_end) = xml[content_end..].find('>') else {
                break;
            };
            index = content_end + close_end + 1;
        } else {
            index = content_end;
        }
    }
    result
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn theme_xml_parsing() {
        let xml = "<RDitto_Theme_File Version=\"3\">\
                   <CaptionLeft>RGB(122, 150, 223)</CaptionLeft>\
                   <ListBoxSelectedBG>RGB(30, 116, 211)</ListBoxSelectedBG>\
                   <CaptionSize>18</CaptionSize>\
                   </RDitto_Theme_File>";
        let theme = Theme::from_xml(xml);
        assert_eq!(theme.get("CaptionSize", ""), "18");
        let rgb = theme.rgb("ListBoxSelectedBG").unwrap();
        assert_eq!(rgb, (30, 116, 211));
        assert!(theme.rgb("Missing").is_none());
        assert!(!theme.entries.contains_key("RDitto_Theme_File"));
    }

    #[test]
    fn builtin_themes() {
        assert!(Theme::dark().rgb("ListBoxOddRowsBG").is_some());
        assert!(Theme::classic().rgb("ListBoxSelectedBG").is_some());
    }
}
