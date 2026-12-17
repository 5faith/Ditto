//! Clip data model, mirrored field-for-field from the legacy Windows database
//! so records stay interchangeable with the C++ implementation.

use serde::{Deserialize, Serialize};

use crate::clip_format::FormatMap;

/// A single clipboard payload: the raw format map the OS clipboard held.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct ClipFormat {
    pub name: String,
    pub data: Vec<u8>,
}

/// Row of the `Main` table plus its `Data` rows.
#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Clip {
    pub id: i64,
    /// Epoch milliseconds.
    pub date: i64,
    /// Display / search text.
    pub text: String,
    pub quick_paste_text: String,
    pub shortcut: i64,
    pub dont_auto_delete: bool,
    pub crc: u32,
    pub is_group: bool,
    pub parent_id: i64,
    pub clip_order: f64,
    pub clip_group_order: f64,
    pub sticky_clip_order: f64,
    pub sticky_clip_group_order: f64,
    pub global_shortcut: i64,
    pub last_paste_date: i64,
    pub move_to_group_shortcut: i64,
    pub global_move_to_group_shortcut: i64,
    pub formats: Vec<ClipFormat>,
}

impl Clip {
    pub fn pinned(&self) -> bool {
        self.sticky_clip_order != 0.0 || self.sticky_clip_group_order != 0.0
    }

    /// Format map built from the stored formats (later entries win).
    pub fn format_map(&self) -> FormatMap {
        let mut map = FormatMap::new();
        for format in &self.formats {
            map.insert(format.name.clone(), format.data.clone());
        }
        map
    }
}
