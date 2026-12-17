//! Global hotkey descriptions and registration.
//!
//! Ported from `platform/include/rditto/platform/hotkey.h`. The text form is the
//! one stored in `RDitto.ini` (`Ctrl+` + `` ` ``  for the quick paste window), so
//! parsing must stay compatible with the C++ implementation.

use std::fmt;
use std::str::FromStr;
use std::sync::Arc;

use serde::{Deserialize, Serialize};

pub const MOD_CTRL: u32 = 1 << 0;
pub const MOD_ALT: u32 = 1 << 1;
pub const MOD_SHIFT: u32 = 1 << 2;
/// Command on macOS, Super on Linux.
pub const MOD_META: u32 = 1 << 3;

pub type HotkeyCallback = Arc<dyn Fn() + Send + Sync + 'static>;

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct HotkeySpec {
    pub modifiers: u32,
    /// `"` + "`" + `"`, `"V"`, `"F1"`, `"Space"`, `"Enter"`, `"Escape"`, `"Tab"`, ...
    pub key: String,
}

impl HotkeySpec {
    pub fn new(modifiers: u32, key: impl Into<String>) -> Self {
        Self {
            modifiers,
            key: key.into(),
        }
    }

    pub fn valid(&self) -> bool {
        !self.key.is_empty()
    }

    pub fn has(&self, modifier: u32) -> bool {
        self.modifiers & modifier != 0
    }

    /// Default quick paste window hotkey, `Ctrl+` + backtick.
    pub fn default_quick_paste() -> Self {
        Self::new(MOD_CTRL, "`")
    }
}

impl fmt::Display for HotkeySpec {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        if self.has(MOD_CTRL) {
            f.write_str("Ctrl+")?;
        }
        if self.has(MOD_ALT) {
            f.write_str("Alt+")?;
        }
        if self.has(MOD_SHIFT) {
            f.write_str("Shift+")?;
        }
        if self.has(MOD_META) {
            f.write_str("Meta+")?;
        }
        f.write_str(&self.key)
    }
}

impl FromStr for HotkeySpec {
    type Err = std::convert::Infallible;

    fn from_str(text: &str) -> Result<Self, Self::Err> {
        let parts: Vec<&str> = text.split('+').filter(|part| !part.is_empty()).collect();
        let Some((key, modifiers)) = parts.split_last() else {
            return Ok(Self::default());
        };
        let mut spec = Self {
            modifiers: 0,
            key: (*key).to_string(),
        };
        for modifier in modifiers {
            match modifier.to_ascii_lowercase().as_str() {
                "ctrl" | "control" => spec.modifiers |= MOD_CTRL,
                "alt" => spec.modifiers |= MOD_ALT,
                "shift" => spec.modifiers |= MOD_SHIFT,
                "meta" | "cmd" | "command" | "super" | "win" => spec.modifiers |= MOD_META,
                _ => {}
            }
        }
        Ok(spec)
    }
}

pub trait HotkeyManager: Send + Sync {
    fn register(&mut self, id: i32, spec: &HotkeySpec, callback: HotkeyCallback) -> bool;
    fn unregister(&mut self, id: i32);
    fn unregister_all(&mut self);

    fn is_supported(&self) -> bool {
        true
    }

    fn capability_note(&self) -> String {
        String::new()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn default_quick_paste_roundtrip() {
        let spec = HotkeySpec::default_quick_paste();
        assert_eq!(spec.to_string(), "Ctrl+`");
        assert_eq!(HotkeySpec::from_str("Ctrl+`").unwrap(), spec);
    }

    #[test]
    fn parses_modifier_aliases() {
        let spec = HotkeySpec::from_str("ctrl+shift+v").unwrap();
        assert_eq!(spec.modifiers, MOD_CTRL | MOD_SHIFT);
        assert_eq!(spec.key, "v");

        let spec = HotkeySpec::from_str("Win+Alt+F1").unwrap();
        assert_eq!(spec.modifiers, MOD_META | MOD_ALT);
        assert_eq!(spec.key, "F1");
        assert_eq!(spec.to_string(), "Alt+Meta+F1");
    }

    #[test]
    fn empty_text_is_invalid() {
        let spec = HotkeySpec::from_str("").unwrap();
        assert!(!spec.valid());
    }
}
