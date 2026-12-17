//! Headless backends used by tests and by CI machines without a desktop
//! session. Every implementation records what happened so that application
//! level tests can assert on it.

use std::collections::BTreeMap;
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::{Arc, Mutex};

use rditto_core::clip_format::FormatMap;

use crate::autostart::AutoStart;
use crate::clipboard::{Clipboard, ClipboardChangeHandler};
use crate::hotkey::{HotkeyCallback, HotkeyManager, HotkeySpec};
use crate::paste_injector::{PasteInjector, PermissionState};
use crate::secret_store::SecretStore;
use crate::tray::{TrayCommandHandler, TrayIcon, TrayMenuItem};
use crate::window_tracker::{WindowInfo, WindowTracker};

#[derive(Default)]
pub struct HeadlessClipboard {
    formats: FormatMap,
    handler: Option<ClipboardChangeHandler>,
    writes: AtomicU32,
}

impl HeadlessClipboard {
    pub fn new() -> Self {
        Self::default()
    }

    /// Replaces the clipboard content and notifies the monitor.
    pub fn set_content(&mut self, formats: FormatMap) {
        self.formats = formats;
        if let Some(handler) = &self.handler {
            handler();
        }
    }

    pub fn write_count(&self) -> u32 {
        self.writes.load(Ordering::Relaxed)
    }

    pub fn is_monitoring(&self) -> bool {
        self.handler.is_some()
    }
}

impl Clipboard for HeadlessClipboard {
    fn start_monitoring(&mut self, on_change: ClipboardChangeHandler) -> bool {
        self.handler = Some(on_change);
        true
    }

    fn stop_monitoring(&mut self) {
        self.handler = None;
    }

    fn read(&self) -> FormatMap {
        self.formats.clone()
    }

    fn write(&self, formats: &FormatMap) -> bool {
        self.writes.fetch_add(1, Ordering::Relaxed);
        let _ = formats;
        true
    }
}

#[derive(Default)]
pub struct HeadlessHotkeyManager {
    registered: BTreeMap<i32, (HotkeySpec, HotkeyCallback)>,
}

impl HeadlessHotkeyManager {
    pub fn new() -> Self {
        Self::default()
    }

    /// Invokes the callback registered for `id`, as a real hotkey press would.
    pub fn trigger(&self, id: i32) -> bool {
        match self.registered.get(&id) {
            Some((_, callback)) => {
                callback();
                true
            }
            None => false,
        }
    }

    pub fn registered_ids(&self) -> Vec<i32> {
        self.registered.keys().copied().collect()
    }
}

impl HotkeyManager for HeadlessHotkeyManager {
    fn register(&mut self, id: i32, spec: &HotkeySpec, callback: HotkeyCallback) -> bool {
        if !spec.valid() {
            return false;
        }
        self.registered.insert(id, (spec.clone(), callback));
        true
    }

    fn unregister(&mut self, id: i32) {
        self.registered.remove(&id);
    }

    fn unregister_all(&mut self) {
        self.registered.clear();
    }
}

#[derive(Default)]
pub struct HeadlessTray {
    visible: bool,
    tooltip: String,
    items: Vec<TrayMenuItem>,
    handler: Option<TrayCommandHandler>,
}

impl HeadlessTray {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn is_visible(&self) -> bool {
        self.visible
    }

    pub fn tooltip(&self) -> &str {
        &self.tooltip
    }

    pub fn items(&self) -> &[TrayMenuItem] {
        &self.items
    }

    pub fn click(&self, id: &str) -> bool {
        match &self.handler {
            Some(handler) => {
                handler(id);
                true
            }
            None => false,
        }
    }
}

impl TrayIcon for HeadlessTray {
    fn show(&mut self) -> bool {
        self.visible = true;
        true
    }

    fn hide(&mut self) {
        self.visible = false;
    }

    fn set_tooltip(&mut self, tooltip: &str) {
        self.tooltip = tooltip.to_string();
    }

    fn set_menu(&mut self, items: &[TrayMenuItem], on_command: TrayCommandHandler) {
        self.items = items.to_vec();
        self.handler = Some(on_command);
    }
}

#[derive(Default)]
pub struct HeadlessPasteInjector {
    granted: bool,
    paste_count: Mutex<u32>,
}

impl HeadlessPasteInjector {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn paste_count(&self) -> u32 {
        *self.paste_count.lock().unwrap()
    }
}

impl PasteInjector for HeadlessPasteInjector {
    fn paste(&self) -> bool {
        if !self.granted {
            return false;
        }
        *self.paste_count.lock().unwrap() += 1;
        true
    }

    fn permission_state(&self) -> PermissionState {
        if self.granted {
            PermissionState::Granted
        } else {
            PermissionState::Unknown
        }
    }

    fn request_permission(&self) -> bool {
        true
    }

    fn is_supported(&self) -> bool {
        true
    }

    fn capability_note(&self) -> String {
        "Headless backend: paste keystrokes are recorded, not sent.".to_string()
    }
}

#[derive(Default)]
pub struct HeadlessWindowTracker {
    focused: Mutex<WindowInfo>,
}

impl HeadlessWindowTracker {
    pub fn new() -> Self {
        Self::default()
    }
}

impl WindowTracker for HeadlessWindowTracker {
    fn foreground_window(&self) -> WindowInfo {
        self.focused.lock().unwrap().clone()
    }

    fn focus_window(&self, handle: u64) -> bool {
        let mut focused = self.focused.lock().unwrap();
        focused.handle = handle;
        true
    }
}

#[derive(Default)]
pub struct HeadlessAutoStart {
    enabled: Mutex<bool>,
}

impl HeadlessAutoStart {
    pub fn new() -> Self {
        Self::default()
    }
}

impl AutoStart for HeadlessAutoStart {
    fn is_enabled(&self) -> bool {
        *self.enabled.lock().unwrap()
    }

    fn set_enabled(&self, enabled: bool, _executable_path: &str) -> bool {
        *self.enabled.lock().unwrap() = enabled;
        true
    }

    fn capability_note(&self) -> String {
        "Headless backend: autostart state is kept in memory only.".to_string()
    }
}

#[derive(Default)]
pub struct HeadlessSecretStore {
    secrets: Mutex<BTreeMap<String, String>>,
}

impl HeadlessSecretStore {
    pub fn new() -> Self {
        Self::default()
    }
}

impl SecretStore for HeadlessSecretStore {
    fn set_secret(&self, key: &str, value: &str) -> bool {
        self.secrets
            .lock()
            .unwrap()
            .insert(key.to_string(), value.to_string());
        true
    }

    fn get_secret(&self, key: &str) -> Option<String> {
        self.secrets.lock().unwrap().get(key).cloned()
    }

    fn delete_secret(&self, key: &str) -> bool {
        self.secrets.lock().unwrap().remove(key).is_some()
    }

    fn is_supported(&self) -> bool {
        true
    }

    fn capability_note(&self) -> String {
        "Headless backend: secrets are kept in memory only.".to_string()
    }
}

/// Shared change handler used by the headless tests.
pub fn counting_handler(counter: Arc<Mutex<u32>>) -> ClipboardChangeHandler {
    Arc::new(move || {
        *counter.lock().unwrap() += 1;
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn clipboard_monitor_fires_on_change() {
        let mut clipboard = HeadlessClipboard::new();
        let counter = Arc::new(Mutex::new(0u32));
        assert!(clipboard.start_monitoring(counting_handler(counter.clone())));

        let mut formats = FormatMap::new();
        formats.insert("CF_UNICODETEXT".to_string(), vec![b'a', 0, b'b', 0]);
        clipboard.set_content(formats);

        assert_eq!(*counter.lock().unwrap(), 1);
        assert!(clipboard.read().contains_key("CF_UNICODETEXT"));

        clipboard.stop_monitoring();
        assert!(!clipboard.is_monitoring());
    }

    #[test]
    fn hotkeys_register_and_trigger() {
        let mut manager = HeadlessHotkeyManager::new();
        let counter = Arc::new(Mutex::new(0u32));
        let callback_counter = counter.clone();
        assert!(manager.register(
            1,
            &HotkeySpec::default_quick_paste(),
            Arc::new(move || *callback_counter.lock().unwrap() += 1)
        ));

        assert!(!manager.trigger(2));
        assert!(manager.trigger(1));
        assert_eq!(*counter.lock().unwrap(), 1);

        manager.unregister(1);
        assert!(manager.registered_ids().is_empty());
    }

    #[test]
    fn tray_reports_commands() {
        let mut tray = HeadlessTray::new();
        assert!(tray.show());
        tray.set_tooltip("RDitto");
        let clicked = Arc::new(Mutex::new(String::new()));
        let clicked_clone = clicked.clone();
        tray.set_menu(
            &[TrayMenuItem::new("show", "Show"), TrayMenuItem::sep()],
            Arc::new(move |id| *clicked_clone.lock().unwrap() = id.to_string()),
        );

        assert_eq!(tray.tooltip(), "RDitto");
        assert_eq!(tray.items().len(), 2);
        assert_eq!(tray.items()[1], TrayMenuItem::sep());
        assert!(tray.click("show"));
        assert_eq!(*clicked.lock().unwrap(), "show");
    }

    #[test]
    fn paste_injector_needs_permission() {
        let injector = HeadlessPasteInjector::new();
        assert_eq!(injector.permission_state(), PermissionState::Unknown);
        assert!(!injector.paste());
        assert_eq!(injector.paste_count(), 0);
    }

    #[test]
    fn autostart_and_secrets() {
        let autostart = HeadlessAutoStart::new();
        assert!(!autostart.is_enabled());
        assert!(autostart.set_enabled(true, "rditto.exe"));
        assert!(autostart.is_enabled());

        let secrets = HeadlessSecretStore::new();
        assert!(secrets.set_secret("k", "v"));
        assert_eq!(secrets.get_secret("k").as_deref(), Some("v"));
        assert!(secrets.delete_secret("k"));
        assert!(secrets.get_secret("k").is_none());
    }
}
