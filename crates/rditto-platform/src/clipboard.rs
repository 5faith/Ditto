//! System clipboard access.
//!
//! Ported from `platform/include/rditto/platform/clipboard.h`. The backend deals
//! in raw format payloads (`FormatMap`) so that every registered Windows
//! clipboard format survives an add/restore cycle unchanged.

use std::sync::Arc;

use rditto_core::clip_format::FormatMap;

pub type ClipboardChangeHandler = Arc<dyn Fn() + Send + Sync + 'static>;

pub trait Clipboard: Send + Sync {
    /// Starts monitoring the system clipboard. The handler is invoked whenever
    /// the clipboard content changes.
    fn start_monitoring(&mut self, on_change: ClipboardChangeHandler) -> bool;
    fn stop_monitoring(&mut self);

    fn read(&self) -> FormatMap;
    fn write(&self, formats: &FormatMap) -> bool;

    fn is_supported(&self) -> bool {
        true
    }

    /// Human readable note about platform limitations (e.g. Wayland).
    fn capability_note(&self) -> String {
        String::new()
    }
}
