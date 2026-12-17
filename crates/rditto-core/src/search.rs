//! Plain / wildcard / regex search over clips, ported from `core/src/search.cpp`.

use regex::{Regex, RegexBuilder};
use serde::{Deserialize, Serialize};

use crate::clip::Clip;
use crate::error::{RDittoError, Result};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum SearchMode {
    #[default]
    Plain,
    Wildcard,
    Regex,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct SearchOptions {
    pub query: String,
    pub mode: SearchMode,
    pub case_sensitive: bool,
}

fn is_regex_meta(byte: u8) -> bool {
    matches!(
        byte,
        b'.' | b'^'
            | b'$'
            | b'|'
            | b'('
            | b')'
            | b'['
            | b']'
            | b'{'
            | b'}'
            | b'*'
            | b'+'
            | b'?'
            | b'\\'
    )
}

/// Translates the user query into a regex pattern, escaping literals for the
/// plain and wildcard modes.
pub fn build_search_pattern(options: &SearchOptions) -> String {
    if options.mode == SearchMode::Regex {
        return options.query.clone();
    }

    let mut out: Vec<u8> = Vec::with_capacity(options.query.len() * 2);
    for &byte in options.query.as_bytes() {
        if options.mode == SearchMode::Wildcard {
            match byte {
                b'*' => out.extend_from_slice(b".*"),
                b'?' => out.push(b'.'),
                _ => {
                    if is_regex_meta(byte) {
                        out.push(b'\\');
                    }
                    out.push(byte);
                }
            }
        } else {
            if is_regex_meta(byte) {
                out.push(b'\\');
            }
            out.push(byte);
        }
    }
    String::from_utf8_lossy(&out).into_owned()
}

fn compile(options: &SearchOptions) -> Result<Regex> {
    let pattern = build_search_pattern(options);
    RegexBuilder::new(&pattern)
        .case_insensitive(!options.case_sensitive)
        .build()
        .map_err(|error| RDittoError::InvalidPattern(error.to_string()))
}

pub fn matches_query(haystack: &str, options: &SearchOptions) -> Result<bool> {
    if options.query.is_empty() {
        return Ok(true);
    }
    Ok(compile(options)?.is_match(haystack))
}

/// Returns the clips whose display text or quick-paste text matches the query.
pub fn filter_clips(clips: &[Clip], options: &SearchOptions) -> Result<Vec<Clip>> {
    if options.query.is_empty() {
        return Ok(clips.to_vec());
    }
    let regex = compile(options)?;
    Ok(clips
        .iter()
        .filter(|clip| {
            regex.is_match(&clip.text)
                || (!clip.quick_paste_text.is_empty()
                    && clip.quick_paste_text != clip.text
                    && regex.is_match(&clip.quick_paste_text))
        })
        .cloned()
        .collect())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn clips() -> Vec<Clip> {
        vec![
            Clip {
                text: "Hello World".into(),
                quick_paste_text: "Hello World".into(),
                ..Clip::default()
            },
            Clip {
                text: "clipboard manager".into(),
                quick_paste_text: "clipboard manager".into(),
                ..Clip::default()
            },
            Clip {
                text: "HELLO again".into(),
                quick_paste_text: "HELLO again".into(),
                ..Clip::default()
            },
        ]
    }

    #[test]
    fn plain_search_is_case_insensitive_by_default() {
        let options = SearchOptions {
            query: "hello".into(),
            ..SearchOptions::default()
        };
        assert_eq!(filter_clips(&clips(), &options).unwrap().len(), 2);
    }

    #[test]
    fn plain_search_can_be_case_sensitive() {
        let options = SearchOptions {
            query: "Hello".into(),
            case_sensitive: true,
            ..SearchOptions::default()
        };
        assert_eq!(filter_clips(&clips(), &options).unwrap().len(), 1);

        let lower = SearchOptions {
            query: "hello".into(),
            case_sensitive: true,
            ..SearchOptions::default()
        };
        assert_eq!(filter_clips(&clips(), &lower).unwrap().len(), 0);
    }

    #[test]
    fn wildcard_search() {
        let options = SearchOptions {
            query: "clip*m?nager".into(),
            mode: SearchMode::Wildcard,
            ..SearchOptions::default()
        };
        assert_eq!(filter_clips(&clips(), &options).unwrap().len(), 1);
    }

    #[test]
    fn regex_search_and_invalid_pattern() {
        let options = SearchOptions {
            query: "^HELLO".into(),
            mode: SearchMode::Regex,
            case_sensitive: true,
        };
        assert_eq!(filter_clips(&clips(), &options).unwrap().len(), 1);

        let invalid = SearchOptions {
            query: "(".into(),
            mode: SearchMode::Regex,
            case_sensitive: true,
        };
        assert!(matches_query("Hello World", &invalid).is_err());
    }
}
