//! INI configuration store, ported from `core/src/config.cpp`.
//!
//! Section and key names, the default `General` section, comment handling and
//! value parsing keep the legacy semantics so `Ditto.ini` files created by the
//! C++ build still load unchanged.

use std::collections::BTreeMap;
use std::fs;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::error::{RDittoError, Result};

type Section = BTreeMap<String, String>;

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct ConfigStore {
    path: PathBuf,
    data: BTreeMap<String, Section>,
}

impl ConfigStore {
    pub fn new(path: impl Into<PathBuf>) -> Self {
        let mut store = Self::default();
        store.load(path).ok();
        store
    }

    /// Loads the file, silently ignoring a missing or unreadable file like the
    /// C++ implementation does.
    pub fn load(&mut self, path: impl Into<PathBuf>) -> Result<()> {
        self.path = path.into();
        self.data.clear();
        if self.path.as_os_str().is_empty() {
            return Ok(());
        }
        let content = match fs::read(&self.path) {
            Ok(bytes) => bytes,
            Err(_) => return Ok(()),
        };
        let text = String::from_utf8_lossy(&content).into_owned();

        let mut section = String::from("General");
        for (index, raw) in text.lines().enumerate() {
            let mut line = raw;
            if index == 0 {
                line = line.strip_prefix('\u{feff}').unwrap_or(line);
            }
            let line = line.trim();
            if line.is_empty() || line.starts_with(';') || line.starts_with('#') {
                continue;
            }
            if line.starts_with('[') && line.ends_with(']') {
                section = line[1..line.len() - 1].trim().to_string();
                continue;
            }
            if let Some((key, value)) = line.split_once('=') {
                let key = key.trim();
                if !key.is_empty() {
                    self.data
                        .entry(section.clone())
                        .or_default()
                        .insert(key.to_string(), value.trim().to_string());
                }
            }
        }
        Ok(())
    }

    pub fn save(&self) -> Result<()> {
        if self.path.as_os_str().is_empty() {
            return Ok(());
        }
        self.save_as(&self.path)
    }

    pub fn save_as(&self, path: impl AsRef<Path>) -> Result<()> {
        let path = path.as_ref();
        if let Some(parent) = path.parent() {
            if !parent.as_os_str().is_empty() {
                fs::create_dir_all(parent).map_err(|error| {
                    RDittoError::message(format!("Failed to create config directory: {error}"))
                })?;
            }
        }
        let mut out = String::new();
        for (section, values) in &self.data {
            out.push('[');
            out.push_str(section);
            out.push_str("]\n");
            for (key, value) in values {
                out.push_str(key);
                out.push('=');
                out.push_str(value);
                out.push('\n');
            }
            out.push('\n');
        }
        fs::write(path, out).map_err(|_| {
            RDittoError::message(format!("Failed to write config file: {}", path.display()))
        })
    }

    pub fn path(&self) -> &Path {
        &self.path
    }

    pub fn sections(&self) -> &BTreeMap<String, Section> {
        &self.data
    }

    pub fn get_string(&self, section: &str, key: &str, fallback: &str) -> String {
        self.data
            .get(section)
            .and_then(|values| values.get(key))
            .cloned()
            .unwrap_or_else(|| fallback.to_string())
    }

    pub fn get_int(&self, section: &str, key: &str, fallback: i32) -> i32 {
        match self.get_string(section, key, "") {
            value if value.is_empty() => fallback,
            value => parse_int_prefix(&value).unwrap_or(fallback),
        }
    }

    pub fn get_double(&self, section: &str, key: &str, fallback: f64) -> f64 {
        match self.get_string(section, key, "") {
            value if value.is_empty() => fallback,
            value => parse_double_prefix(&value).unwrap_or(fallback),
        }
    }

    pub fn get_bool(&self, section: &str, key: &str, fallback: bool) -> bool {
        let value = self.get_string(section, key, "").to_ascii_lowercase();
        match value.as_str() {
            "" => fallback,
            "1" | "true" | "yes" | "on" => true,
            "0" | "false" | "no" | "off" => false,
            _ => fallback,
        }
    }

    pub fn set_string(&mut self, section: &str, key: &str, value: &str) {
        self.data
            .entry(section.to_string())
            .or_default()
            .insert(key.to_string(), value.to_string());
    }

    pub fn set_int(&mut self, section: &str, key: &str, value: i32) {
        self.set_string(section, key, &value.to_string());
    }

    pub fn set_double(&mut self, section: &str, key: &str, value: f64) {
        self.set_string(section, key, &value.to_string());
    }

    pub fn set_bool(&mut self, section: &str, key: &str, value: bool) {
        self.set_string(section, key, if value { "1" } else { "0" });
    }

    pub fn remove(&mut self, section: &str, key: &str) -> bool {
        match self.data.get_mut(section) {
            Some(values) => values.remove(key).is_some(),
            None => false,
        }
    }

    pub fn has(&self, section: &str, key: &str) -> bool {
        self.data
            .get(section)
            .map(|values| values.contains_key(key))
            .unwrap_or(false)
    }
}

/// `std::stoi`-alike: parses a numeric prefix and ignores trailing garbage.
fn parse_int_prefix(value: &str) -> Option<i32> {
    let trimmed = value.trim_start();
    let bytes = trimmed.as_bytes();
    let mut index = 0usize;
    if index < bytes.len() && (bytes[index] == b'+' || bytes[index] == b'-') {
        index += 1;
    }
    let digits_start = index;
    while index < bytes.len() && bytes[index].is_ascii_digit() {
        index += 1;
    }
    if index == digits_start {
        return None;
    }
    trimmed[..index].parse::<i32>().ok()
}

/// `std::stod`-alike: parses a floating point prefix and ignores trailing text.
fn parse_double_prefix(value: &str) -> Option<f64> {
    let trimmed = value.trim_start();
    let bytes = trimmed.as_bytes();
    let mut index = 0usize;
    if index < bytes.len() && (bytes[index] == b'+' || bytes[index] == b'-') {
        index += 1;
    }
    let mut digits = 0usize;
    while index < bytes.len() && bytes[index].is_ascii_digit() {
        index += 1;
        digits += 1;
    }
    if index < bytes.len() && bytes[index] == b'.' {
        index += 1;
        while index < bytes.len() && bytes[index].is_ascii_digit() {
            index += 1;
            digits += 1;
        }
    }
    if digits == 0 {
        return None;
    }
    if index < bytes.len() && (bytes[index] == b'e' || bytes[index] == b'E') {
        let exponent_start = index;
        index += 1;
        if index < bytes.len() && (bytes[index] == b'+' || bytes[index] == b'-') {
            index += 1;
        }
        let digits_before = index;
        while index < bytes.len() && bytes[index].is_ascii_digit() {
            index += 1;
        }
        if index == digits_before {
            index = exponent_start;
        }
    }
    trimmed[..index].parse::<f64>().ok()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp_dir(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!(
            "rditto-rs-{name}-{}-{:?}",
            std::process::id(),
            std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        fs::create_dir_all(&dir).unwrap();
        dir
    }

    #[test]
    fn config_load_save_roundtrip() {
        let dir = temp_dir("config");
        let path = dir.join("RDitto.ini");

        let mut config = ConfigStore::new(&path);
        assert_eq!(
            config.get_string("General", "Missing", "fallback"),
            "fallback"
        );
        assert_eq!(config.get_int("General", "MaxClips", 7), 7);
        assert!(config.get_bool("QuickPaste", "AutoPaste", true));

        config.set_string("General", "Language", "Chinese Simplified");
        config.set_int("General", "MaxClips", 500);
        config.set_bool("QuickPaste", "AutoPaste", false);
        config.set_double("Window", "Opacity", 0.75);
        config.save().unwrap();

        let mut reloaded = ConfigStore::new(&path);
        assert_eq!(
            reloaded.get_string("General", "Language", ""),
            "Chinese Simplified"
        );
        assert_eq!(reloaded.get_int("General", "MaxClips", 0), 500);
        assert!(!reloaded.get_bool("QuickPaste", "AutoPaste", true));
        assert!((reloaded.get_double("Window", "Opacity", 0.0) - 0.75).abs() < 0.01);
        assert!(reloaded.has("General", "Language"));
        assert!(reloaded.remove("General", "Language"));
        assert!(!reloaded.has("General", "Language"));

        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn parses_numeric_prefixes() {
        assert_eq!(parse_int_prefix("500abc"), Some(500));
        assert_eq!(parse_int_prefix("abc"), None);
        assert!((parse_double_prefix("0.75 trailing").unwrap() - 0.75).abs() < f64::EPSILON);
        assert_eq!(parse_double_prefix("nope"), None);
    }
}
