//! Platform-agnostic core for RDitto.
//!
//! Modules are ported from the C++17 core (`core/` in the CMake tree) and must
//! stay free of any operating-system specific API.

pub mod capture_filter;
pub mod clip;
pub mod clip_format;
pub mod config;
pub mod crypto;
pub mod error;
pub mod language;
pub mod qr;
pub mod repository;
pub mod search;
pub mod theme;

pub use capture_filter::{apply_capture_filter, CaptureFilterOptions};
pub use clip::{Clip, ClipFormat};
pub use clip_format::{ClipContent, FormatKind, FormatMap};
pub use config::ConfigStore;
pub use crypto::Crypto;
pub use error::{RDittoError, Result};
pub use language::LanguageCatalog;
pub use qr::{generate_qr_code, QrMatrix};
pub use repository::{ClipFilter, ClipRepository, RepositoryStats};
pub use search::{SearchMode, SearchOptions};
pub use theme::Theme;
