//! Foreground window tracking.
//!
//! Ported from `platform/include/rditto/platform/window_tracker.h`. RDitto needs
//! this to remember which application was focused before the quick paste window
//! opened, and to bring it back before injecting Ctrl+V.

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct WindowInfo {
    pub handle: u64,
    pub pid: u64,
    pub title: String,
    pub app_name: String,
}

impl WindowInfo {
    pub fn is_valid(&self) -> bool {
        self.handle != 0
    }
}

pub trait WindowTracker: Send + Sync {
    fn foreground_window(&self) -> WindowInfo;
    fn focus_window(&self, handle: u64) -> bool;
}
