//! Assembly of a complete platform backend.
//!
//! Ported from `platform/include/rditto/platform/platform.h`. The desktop
//! backends (Win32 / macOS / X11) are provided by the Tauri shell; this crate
//! ships the headless backend used by tests and CI.

use crate::autostart::AutoStart;
use crate::clipboard::Clipboard;
use crate::headless::{
    HeadlessAutoStart, HeadlessClipboard, HeadlessHotkeyManager, HeadlessPasteInjector,
    HeadlessSecretStore, HeadlessTray, HeadlessWindowTracker,
};
use crate::hotkey::HotkeyManager;
use crate::paste_injector::PasteInjector;
use crate::paths::{AppPaths, Paths};
use crate::secret_store::SecretStore;
use crate::tray::TrayIcon;
use crate::window_tracker::WindowTracker;

/// Capability report used by the settings UI and by diagnostics.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Capability {
    pub name: &'static str,
    pub supported: bool,
    pub note: String,
}

pub struct PlatformBackend {
    pub name: &'static str,
    pub clipboard: Box<dyn Clipboard>,
    pub hotkeys: Box<dyn HotkeyManager>,
    pub tray: Box<dyn TrayIcon>,
    pub paste: Box<dyn PasteInjector>,
    pub windows: Box<dyn WindowTracker>,
    pub paths: AppPaths,
    pub autostart: Box<dyn AutoStart>,
    pub secrets: Box<dyn SecretStore>,
}

impl PlatformBackend {
    pub fn headless() -> Self {
        Self {
            name: "headless",
            clipboard: Box::new(HeadlessClipboard::new()),
            hotkeys: Box::new(HeadlessHotkeyManager::new()),
            tray: Box::new(HeadlessTray::new()),
            paste: Box::new(HeadlessPasteInjector::new()),
            windows: Box::new(HeadlessWindowTracker::new()),
            paths: AppPaths::platform_default(),
            autostart: Box::new(HeadlessAutoStart::new()),
            secrets: Box::new(HeadlessSecretStore::new()),
        }
    }

    /// Snapshot of what the active backend can do, for the settings page.
    pub fn capabilities(&self) -> Vec<Capability> {
        vec![
            Capability {
                name: "clipboard",
                supported: self.clipboard.is_supported(),
                note: self.clipboard.capability_note(),
            },
            Capability {
                name: "hotkey",
                supported: self.hotkeys.is_supported(),
                note: self.hotkeys.capability_note(),
            },
            Capability {
                name: "tray",
                supported: self.tray.is_supported(),
                note: self.tray.capability_note(),
            },
            Capability {
                name: "paste",
                supported: self.paste.is_supported(),
                note: self.paste.capability_note(),
            },
            Capability {
                name: "autostart",
                supported: self.autostart.is_supported(),
                note: self.autostart.capability_note(),
            },
            Capability {
                name: "secretStore",
                supported: self.secrets.is_supported(),
                note: self.secrets.capability_note(),
            },
        ]
    }

    pub fn database_path(&self) -> std::path::PathBuf {
        self.paths.database_path()
    }

    pub fn settings_path(&self) -> std::path::PathBuf {
        self.paths.settings_path()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn headless_backend_reports_capabilities() {
        let backend = PlatformBackend::headless();
        assert_eq!(backend.name, "headless");
        let capabilities = backend.capabilities();
        assert_eq!(capabilities.len(), 6);
        assert!(capabilities.iter().all(|capability| capability.supported));
        assert_eq!(
            backend.database_path().file_name().unwrap(),
            std::ffi::OsStr::new("RDitto.db")
        );
    }
}
