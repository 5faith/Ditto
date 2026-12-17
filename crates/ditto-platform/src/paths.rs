//! Application directory layout.
//!
//! Mirrors `platform/include/ditto/platform/paths.h`. The defaults are chosen so
//! that an existing Ditto installation keeps using its own `Ditto.db` and
//! `Ditto.ini` after the rewrite:
//!
//! * Windows: `%APPDATA%\Ditto` (data), `%APPDATA%\Ditto` (config)
//! * macOS: `~/Library/Application Support/Ditto`
//! * Linux: `$XDG_DATA_HOME/Ditto`, `$XDG_CONFIG_HOME/Ditto`

use std::path::{Path, PathBuf};

pub trait Paths {
    fn data_dir(&self) -> PathBuf;
    fn config_dir(&self) -> PathBuf;
    fn cache_dir(&self) -> PathBuf;

    fn database_path(&self) -> PathBuf {
        self.data_dir().join("Ditto.db")
    }

    fn settings_path(&self) -> PathBuf {
        self.config_dir().join("Ditto.ini")
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct AppPaths {
    pub data_dir: PathBuf,
    pub config_dir: PathBuf,
    pub cache_dir: PathBuf,
}

fn home_dir() -> Option<PathBuf> {
    std::env::var_os("HOME")
        .or_else(|| std::env::var_os("USERPROFILE"))
        .map(PathBuf::from)
        .filter(|path| !path.as_os_str().is_empty())
}

fn env_path(name: &str) -> Option<PathBuf> {
    std::env::var_os(name)
        .map(PathBuf::from)
        .filter(|path| !path.as_os_str().is_empty())
}

impl AppPaths {
    /// Portable layout: everything lives next to the executable.
    pub fn portable(root: impl AsRef<Path>) -> Self {
        let root = root.as_ref().to_path_buf();
        Self {
            data_dir: root.clone(),
            config_dir: root.clone(),
            cache_dir: root,
        }
    }

    /// Per-user layout used by the installed application.
    pub fn platform_default() -> Self {
        #[cfg(target_os = "windows")]
        {
            let base = env_path("APPDATA")
                .or_else(|| home_dir().map(|home| home.join("AppData").join("Roaming")))
                .unwrap_or_else(|| PathBuf::from("."));
            let local = env_path("LOCALAPPDATA")
                .or_else(|| home_dir().map(|home| home.join("AppData").join("Local")))
                .unwrap_or_else(|| base.clone());
            Self {
                data_dir: base.join("Ditto"),
                config_dir: base.join("Ditto"),
                cache_dir: local.join("Ditto").join("Cache"),
            }
        }

        #[cfg(target_os = "macos")]
        {
            let home = home_dir().unwrap_or_else(|| PathBuf::from("."));
            let support = home
                .join("Library")
                .join("Application Support")
                .join("Ditto");
            Self {
                data_dir: support.clone(),
                config_dir: support,
                cache_dir: home.join("Library").join("Caches").join("Ditto"),
            }
        }

        #[cfg(all(not(target_os = "windows"), not(target_os = "macos")))]
        {
            let home = home_dir().unwrap_or_else(|| PathBuf::from("."));
            let data =
                env_path("XDG_DATA_HOME").unwrap_or_else(|| home.join(".local").join("share"));
            let config = env_path("XDG_CONFIG_HOME").unwrap_or_else(|| home.join(".config"));
            let cache = env_path("XDG_CACHE_HOME").unwrap_or_else(|| home.join(".cache"));
            Self {
                data_dir: data.join("Ditto"),
                config_dir: config.join("Ditto"),
                cache_dir: cache.join("Ditto"),
            }
        }
    }

    /// Creates the directories when they are missing.
    pub fn ensure_dirs(&self) -> std::io::Result<()> {
        for dir in [&self.data_dir, &self.config_dir, &self.cache_dir] {
            if !dir.as_os_str().is_empty() {
                std::fs::create_dir_all(dir)?;
            }
        }
        Ok(())
    }
}

impl Paths for AppPaths {
    fn data_dir(&self) -> PathBuf {
        self.data_dir.clone()
    }

    fn config_dir(&self) -> PathBuf {
        self.config_dir.clone()
    }

    fn cache_dir(&self) -> PathBuf {
        self.cache_dir.clone()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn portable_layout_shares_root() {
        let paths = AppPaths::portable("/tmp/ditto");
        assert_eq!(paths.data_dir, std::path::Path::new("/tmp/ditto"));
        assert_eq!(paths.database_path().file_name().unwrap(), "Ditto.db");
        assert_eq!(paths.settings_path().file_name().unwrap(), "Ditto.ini");
    }

    #[test]
    fn default_layout_is_absolute() {
        let paths = AppPaths::platform_default();
        assert!(paths.data_dir().is_absolute());
        assert!(paths.config_dir().is_absolute());
        assert!(paths.cache_dir().is_absolute());
    }
}
