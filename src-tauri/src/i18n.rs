//! Key-based translations.
//!
//! Locale packs are plain JSON files (`{"meta": {...}, "strings": {...}}`).
//! They are discovered twice:
//!
//! * at build time from `resources/i18n` and embedded into the binary, so a new
//!   language is only a new file (plus a rebuild);
//! * at runtime from `<data_dir>/Languages`, so users can drop a pack next to
//!   their database without rebuilding anything.
//!
//! Nothing in Rust or Vue is keyed by language, so adding a locale never
//! requires touching code.

use std::collections::BTreeMap;
use std::path::PathBuf;

use rditto_platform::AppPaths;
use serde::Deserialize;

use crate::dto::{IpcError, IpcResult};

include!(concat!(env!("OUT_DIR"), "/locales.rs"));

/// Missing keys fall back to this pack, then to the key itself in the UI.
/// 默认语言是中文：全新配置（以及语言文件缺失时）都落到这个包。
const DEFAULT_LOCALE: &str = "zh-CN";
const MAX_BASE_DEPTH: usize = 4;

#[derive(Debug, Clone, Default, Deserialize)]
struct LocaleMeta {
    #[serde(default)]
    label: Option<String>,
    /// Locale whose strings fill the gaps of this pack.
    #[serde(default)]
    base: Option<String>,
}

#[derive(Debug, Clone, Default, Deserialize)]
struct LocaleFile {
    #[serde(default)]
    meta: LocaleMeta,
    #[serde(default)]
    strings: BTreeMap<String, String>,
}

#[derive(serde::Serialize)]
#[serde(rename_all = "camelCase")]
pub struct LanguageInfoDto {
    pub name: String,
    pub label: String,
    /// `builtin` for embedded packs, `user` for files under `<data>/Languages`.
    pub origin: String,
}

#[derive(serde::Serialize)]
#[serde(rename_all = "camelCase")]
pub struct LanguageDto {
    pub name: String,
    pub label: String,
    pub strings: BTreeMap<String, String>,
}

fn user_locale_dir() -> PathBuf {
    AppPaths::current().data_dir.join("Languages")
}

fn parse(text: &str) -> Option<LocaleFile> {
    serde_json::from_str(text).ok()
}

/// User packs win over embedded ones so a translation can be fixed without a
/// new release.
fn load_pack(id: &str) -> Option<LocaleFile> {
    let path = user_locale_dir().join(format!("{id}.json"));
    if let Ok(text) = std::fs::read_to_string(&path) {
        if let Some(file) = parse(&text) {
            return Some(file);
        }
    }
    BUILTIN_LOCALES
        .iter()
        .find(|(name, _)| name.eq_ignore_ascii_case(id))
        .and_then(|(_, text)| parse(text))
}

fn is_user_pack(id: &str) -> bool {
    user_locale_dir().join(format!("{id}.json")).is_file()
}

/// Ids of every pack, embedded or dropped into the user directory.
fn locale_ids() -> Vec<String> {
    let mut ids: Vec<String> = BUILTIN_LOCALES
        .iter()
        .map(|(name, _)| (*name).to_string())
        .collect();
    if let Ok(entries) = std::fs::read_dir(user_locale_dir()) {
        for entry in entries.flatten() {
            let path = entry.path();
            if path.extension().and_then(|ext| ext.to_str()) != Some("json") {
                continue;
            }
            if let Some(stem) = path.file_stem().and_then(|stem| stem.to_str()) {
                if !ids.iter().any(|id| id.eq_ignore_ascii_case(stem)) {
                    ids.push(stem.to_string());
                }
            }
        }
    }
    ids.sort();
    ids
}

fn label_of(id: &str, pack: &LocaleFile) -> String {
    pack.meta
        .label
        .clone()
        .filter(|label| !label.trim().is_empty())
        .unwrap_or_else(|| id.to_string())
}

#[tauri::command]
pub fn list_languages() -> Vec<LanguageInfoDto> {
    locale_ids()
        .into_iter()
        .filter_map(|id| {
            let pack = load_pack(&id)?;
            let origin = if is_user_pack(&id) { "user" } else { "builtin" };
            Some(LanguageInfoDto {
                label: label_of(&id, &pack),
                name: id,
                origin: origin.to_string(),
            })
        })
        .collect()
}

#[tauri::command]
pub fn load_language(name: String) -> IpcResult<LanguageDto> {
    let requested = locale_ids()
        .into_iter()
        .find(|id| id.eq_ignore_ascii_case(name.trim()))
        .ok_or_else(|| IpcError::new("not-found", format!("未知语言：{name}")))?;
    resolve_bundle(&requested)
        .ok_or_else(|| IpcError::new("parse", format!("语言包 {requested} 解析失败")))
}

/// Resolves a pack with its `base` chain already merged in.
fn resolve_bundle(id: &str) -> Option<LanguageDto> {
    let pack = load_pack(id)?;

    // Walk the `base` chain (requested -> base -> ...) and merge from the
    // deepest fallback upwards so the requested pack always wins.
    let mut chain = vec![id.to_string()];
    let mut current = pack.meta.base.clone();
    while let Some(next) = current {
        if chain.len() >= MAX_BASE_DEPTH
            || chain.iter().any(|known| known.eq_ignore_ascii_case(&next))
        {
            break;
        }
        match load_pack(&next) {
            Some(file) => {
                current = file.meta.base.clone();
                chain.push(next);
            }
            None => break,
        }
    }
    if !chain
        .iter()
        .any(|known| known.eq_ignore_ascii_case(DEFAULT_LOCALE))
    {
        chain.push(DEFAULT_LOCALE.to_string());
    }

    let mut strings = BTreeMap::new();
    for id in chain.iter().rev() {
        if let Some(file) = load_pack(id) {
            for (key, value) in file.strings {
                strings.insert(key, value);
            }
        }
    }

    Some(LanguageDto {
        label: label_of(id, &pack),
        name: id.to_string(),
        strings,
    })
}

/// Translates a single key for code that runs outside the web view (tray menu).
/// Unknown ids or keys fall back to the key itself.
pub fn translate(locale: &str, key: &str) -> String {
    locale_ids()
        .into_iter()
        .find(|id| id.eq_ignore_ascii_case(locale.trim()))
        .and_then(|id| resolve_bundle(&id))
        .and_then(|bundle| bundle.strings.get(key).cloned())
        .unwrap_or_else(|| key.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn embedded_packs_parse() {
        assert!(!BUILTIN_LOCALES.is_empty());
        for (id, text) in BUILTIN_LOCALES {
            let pack = parse(text).unwrap_or_else(|| panic!("locale {id} is not valid JSON"));
            assert!(
                pack.strings.contains_key("common.save"),
                "locale {id} misses the common.save key"
            );
        }
    }

    #[test]
    fn default_locale_is_embedded() {
        assert!(BUILTIN_LOCALES
            .iter()
            .any(|(id, _)| id.eq_ignore_ascii_case(DEFAULT_LOCALE)));
    }
}
