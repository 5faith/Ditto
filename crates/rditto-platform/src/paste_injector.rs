//! Paste simulation and permission handling.
//!
//! Ported from `platform/include/rditto/platform/paste_injector.h`.

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum PermissionState {
    Unknown,
    Granted,
    Denied,
    Unsupported,
}

pub trait PasteInjector: Send + Sync {
    /// Simulates Ctrl+V / Cmd+V in the currently focused application.
    fn paste(&self) -> bool;
    fn permission_state(&self) -> PermissionState;
    /// Opens the platform permission guidance when needed.
    fn request_permission(&self) -> bool;
    fn is_supported(&self) -> bool;

    fn capability_note(&self) -> String {
        String::new()
    }
}
