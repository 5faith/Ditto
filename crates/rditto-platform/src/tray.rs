//! Tray icon description.
//!
//! Ported from `platform/include/rditto/platform/tray.h`. The actual icon and
//! menu are created by the Tauri shell; this trait keeps the command id based
//! menu model platform independent and testable.

use std::sync::Arc;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct TrayMenuItem {
    pub id: String,
    pub label: String,
    pub separator: bool,
}

impl TrayMenuItem {
    pub fn new(id: impl Into<String>, label: impl Into<String>) -> Self {
        Self {
            id: id.into(),
            label: label.into(),
            separator: false,
        }
    }

    pub fn sep() -> Self {
        Self {
            id: String::new(),
            label: String::new(),
            separator: true,
        }
    }
}

pub type TrayCommandHandler = Arc<dyn Fn(&str) + Send + Sync + 'static>;

pub trait TrayIcon: Send + Sync {
    fn show(&mut self) -> bool;
    fn hide(&mut self);
    fn set_tooltip(&mut self, tooltip: &str);
    fn set_menu(&mut self, items: &[TrayMenuItem], on_command: TrayCommandHandler);

    fn is_supported(&self) -> bool {
        true
    }

    fn capability_note(&self) -> String {
        String::new()
    }
}
