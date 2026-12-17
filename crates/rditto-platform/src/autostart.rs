//! Login autostart.
//!
//! Ported from `platform/include/rditto/platform/autostart.h`.

pub trait AutoStart: Send + Sync {
    fn is_enabled(&self) -> bool;
    fn set_enabled(&self, enabled: bool, executable_path: &str) -> bool;

    fn is_supported(&self) -> bool {
        true
    }

    fn capability_note(&self) -> String {
        String::new()
    }
}
