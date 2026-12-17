//! Platform abstraction layer for RDitto.
//!
//! Trait definitions mirror `platform/include/rditto/platform/*.h` from the C++
//! tree. The crate stays free of Win32 / AppKit / X11 headers: concrete desktop
//! backends live in the Tauri shell, while [`headless`] provides deterministic
//! implementations for tests and CI.

pub mod autostart;
pub mod clipboard;
pub mod headless;
pub mod hotkey;
pub mod paste_injector;
pub mod paths;
pub mod platform;
pub mod secret_store;
pub mod tray;
pub mod window_tracker;

pub use autostart::AutoStart;
pub use clipboard::{Clipboard, ClipboardChangeHandler};
pub use headless::{
    HeadlessAutoStart, HeadlessClipboard, HeadlessHotkeyManager, HeadlessPasteInjector,
    HeadlessSecretStore, HeadlessTray, HeadlessWindowTracker,
};
pub use hotkey::{
    HotkeyCallback, HotkeyManager, HotkeySpec, MOD_ALT, MOD_CTRL, MOD_META, MOD_SHIFT,
};
pub use paste_injector::{PasteInjector, PermissionState};
pub use paths::{migrate_from_user_profile, migrate_legacy, AppPaths, Paths};
pub use platform::{Capability, PlatformBackend};
pub use secret_store::{JsonFileSecretStore, SecretStore};
pub use tray::{TrayCommandHandler, TrayIcon, TrayMenuItem};
pub use window_tracker::{WindowInfo, WindowTracker};
