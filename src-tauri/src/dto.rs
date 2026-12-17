//! Data transfer objects exchanged with the Vue frontend.
//!
//! The Rust side keeps the full `Clip` (including raw format payloads); the
//! list view only receives lightweight summaries so that images and large HTML
//! payloads never cross the IPC boundary unless explicitly requested.

use rditto_core::clip_format::{classify_format, FormatKind};
use rditto_core::{Clip, ClipFormat};
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ClipSummaryDto {
    pub id: i64,
    pub date: i64,
    pub text: String,
    pub quick_paste_text: String,
    pub is_group: bool,
    pub parent_id: i64,
    pub pinned: bool,
    pub dont_auto_delete: bool,
    pub crc: u32,
    /// True when the clip carries an image payload the list can preview.
    pub has_image: bool,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ClipFormatDto {
    pub name: String,
    pub data: Vec<u8>,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ClipDetailDto {
    pub id: i64,
    pub date: i64,
    pub text: String,
    pub quick_paste_text: String,
    pub is_group: bool,
    pub parent_id: i64,
    pub pinned: bool,
    pub dont_auto_delete: bool,
    pub crc: u32,
    pub formats: Vec<ClipFormatDto>,
    /// True when the clip carries an image payload the preview can render.
    pub has_image: bool,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct ClipFilterDto {
    pub parent_id: i64,
    pub include_groups: bool,
    pub limit: u32,
}

impl Default for ClipFilterDto {
    fn default() -> Self {
        Self {
            parent_id: -1,
            include_groups: false,
            limit: 200,
        }
    }
}

#[derive(Debug, Clone, Copy, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum SearchModeDto {
    Plain,
    Wildcard,
    Regex,
}

impl From<SearchModeDto> for rditto_core::SearchMode {
    fn from(value: SearchModeDto) -> Self {
        match value {
            SearchModeDto::Plain => rditto_core::SearchMode::Plain,
            SearchModeDto::Wildcard => rditto_core::SearchMode::Wildcard,
            SearchModeDto::Regex => rditto_core::SearchMode::Regex,
        }
    }
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct CapabilityDto {
    pub name: &'static str,
    pub supported: bool,
    pub note: String,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SettingsSnapshotDto {
    pub values: std::collections::BTreeMap<String, String>,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct UpdateInfoDto {
    pub version: String,
    pub current_version: String,
    pub notes: Option<String>,
}

#[derive(Debug, Clone, Serialize)]
pub struct IpcError {
    pub code: String,
    pub message: String,
}

impl IpcError {
    pub fn new(code: impl Into<String>, message: impl Into<String>) -> Self {
        Self {
            code: code.into(),
            message: message.into(),
        }
    }
}

impl From<rditto_core::RDittoError> for IpcError {
    fn from(error: rditto_core::RDittoError) -> Self {
        let code = match &error {
            rditto_core::RDittoError::InvalidPattern(_) => "invalid-pattern",
            rditto_core::RDittoError::Sql(_) => "database",
            rditto_core::RDittoError::Io(_) => "io",
            rditto_core::RDittoError::Message(_) => "operation",
        };
        IpcError::new(code, error.to_string())
    }
}

pub type IpcResult<T> = std::result::Result<T, IpcError>;

fn has_image(clip: &Clip) -> bool {
    clip.formats
        .iter()
        .any(|format| classify_format(&format.name) == FormatKind::Image)
}

fn summary_from(clip: &Clip) -> ClipSummaryDto {
    ClipSummaryDto {
        id: clip.id,
        date: clip.date,
        text: clip.text.clone(),
        quick_paste_text: clip.quick_paste_text.clone(),
        is_group: clip.is_group,
        parent_id: clip.parent_id,
        pinned: clip.pinned(),
        dont_auto_delete: clip.dont_auto_delete,
        crc: clip.crc,
        has_image: has_image(clip),
    }
}

pub fn summaries(clips: &[Clip]) -> Vec<ClipSummaryDto> {
    clips.iter().map(summary_from).collect()
}

pub fn detail(clip: &Clip) -> ClipDetailDto {
    ClipDetailDto {
        id: clip.id,
        date: clip.date,
        text: clip.text.clone(),
        quick_paste_text: clip.quick_paste_text.clone(),
        is_group: clip.is_group,
        parent_id: clip.parent_id,
        pinned: clip.pinned(),
        dont_auto_delete: clip.dont_auto_delete,
        crc: clip.crc,
        has_image: has_image(clip),
        formats: clip
            .formats
            .iter()
            .map(|format: &ClipFormat| ClipFormatDto {
                name: format.name.clone(),
                data: format.data.clone(),
            })
            .collect(),
    }
}
