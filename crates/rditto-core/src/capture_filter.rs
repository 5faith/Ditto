//! Capture filtering rules, ported from `core/src/capture_filter.cpp`.

use serde::{Deserialize, Serialize};

use crate::clip_format::FormatMap;

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct CaptureFilterOptions {
    pub ignored_formats: Vec<String>,
    pub ignored_apps: Vec<String>,
    /// 0 means unlimited.
    pub max_bytes: i64,
}

impl CaptureFilterOptions {
    pub fn from_config_strings(
        ignored_formats_csv: &str,
        ignored_apps_csv: &str,
        max_bytes: i64,
    ) -> Self {
        Self {
            ignored_formats: split_csv(ignored_formats_csv),
            ignored_apps: split_csv(ignored_apps_csv),
            max_bytes: max_bytes.max(0),
        }
    }
}

fn split_csv(csv: &str) -> Vec<String> {
    csv.split(',')
        .map(str::trim)
        .filter(|part| !part.is_empty())
        .map(str::to_string)
        .collect()
}

fn contains_ignore_case(values: &[String], needle: &str) -> bool {
    let needle = needle.to_lowercase();
    values.iter().any(|value| value.to_lowercase() == needle)
}

fn app_ignored(ignored_apps: &[String], source_app: &str) -> bool {
    if source_app.is_empty() {
        return false;
    }
    let app = source_app.to_lowercase();
    ignored_apps
        .iter()
        .map(|token| token.to_lowercase())
        .any(|token| !token.is_empty() && app.contains(&token))
}

/// Drops ignored formats and rejects payloads that exceed the size limit.
/// An ignored source application rejects the whole payload.
pub fn apply_capture_filter(
    formats: &FormatMap,
    source_app: &str,
    options: &CaptureFilterOptions,
) -> FormatMap {
    if app_ignored(&options.ignored_apps, source_app) {
        return FormatMap::new();
    }
    let mut filtered = FormatMap::new();
    let mut total_bytes: i64 = 0;
    for (name, data) in formats {
        if contains_ignore_case(&options.ignored_formats, name) {
            continue;
        }
        total_bytes += data.len() as i64;
        if options.max_bytes > 0 && total_bytes > options.max_bytes {
            return FormatMap::new();
        }
        filtered.insert(name.clone(), data.clone());
    }
    filtered
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clip_format::{utf8_to_utf16le, FORMAT_HTML, FORMAT_UNICODE_TEXT};

    fn formats() -> FormatMap {
        let mut map = FormatMap::new();
        map.insert(FORMAT_UNICODE_TEXT.to_string(), utf8_to_utf16le("hello"));
        map.insert(FORMAT_HTML.to_string(), b"<b>hi</b>".to_vec());
        map
    }

    #[test]
    fn filters_formats_apps_and_size() {
        let options = CaptureFilterOptions {
            ignored_formats: vec!["HTML Format".to_string()],
            ..CaptureFilterOptions::default()
        };
        let filtered = apply_capture_filter(&formats(), "Editor", &options);
        assert_eq!(filtered.len(), 1);
        assert!(filtered.contains_key(FORMAT_UNICODE_TEXT));

        let app_filter = CaptureFilterOptions {
            ignored_apps: vec!["keepass".to_string()],
            ..CaptureFilterOptions::default()
        };
        assert!(apply_capture_filter(&formats(), "KeePassXC", &app_filter).is_empty());
        assert_eq!(
            apply_capture_filter(&formats(), "TextEditor", &app_filter).len(),
            2
        );

        let size_filter = CaptureFilterOptions {
            max_bytes: 4,
            ..CaptureFilterOptions::default()
        };
        assert!(apply_capture_filter(&formats(), "Editor", &size_filter).is_empty());

        let parsed =
            CaptureFilterOptions::from_config_strings(" HTML Format , CF_DIB ", "AppA, AppB ", 100);
        assert_eq!(parsed.ignored_formats.len(), 2);
        assert_eq!(parsed.ignored_apps.len(), 2);
        assert_eq!(parsed.max_bytes, 100);
    }
}
