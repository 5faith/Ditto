//! Application directory layout.
//!
//! Mirrors `platform/include/rditto/platform/paths.h`. The running app is
//! portable: everything lives next to the executable (`app_paths()`), matching
//! `appDirectoriesOverride` in `tauri.conf.json` so nothing is written to
//! `%APPDATA%` / `%LOCALAPPDATA%`.
//!
//! The per-user layouts (`platform_default`, `legacy_default`) are only used as
//! migration sources for data written by earlier versions:
//!
//! * Windows: `%APPDATA%\RDitto` (data and config)
//! * macOS: `~/Library/Application Support/RDitto`
//! * Linux: `$XDG_DATA_HOME/RDitto`, `$XDG_CONFIG_HOME/RDitto`

use std::path::{Path, PathBuf};

pub trait Paths {
    fn data_dir(&self) -> PathBuf;
    fn config_dir(&self) -> PathBuf;
    fn cache_dir(&self) -> PathBuf;

    fn database_path(&self) -> PathBuf {
        self.data_dir().join("RDitto.db")
    }

    fn settings_path(&self) -> PathBuf {
        self.config_dir().join("RDitto.ini")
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

    /// Layout rooted next to the running executable. `None` when the executable
    /// path cannot be resolved.
    pub fn next_to_executable() -> Option<Self> {
        let executable = std::env::current_exe().ok()?;
        let dir = executable.parent()?.to_path_buf();
        Some(Self::portable(dir))
    }

    /// Layout used at start-up: portable next to the executable, with the data
    /// directory optionally moved through `[General] DataDir` in `RDitto.ini`.
    /// The settings file itself always stays next to the executable so the data
    /// location can be resolved before anything else is read.
    pub fn current() -> Self {
        let base = Self::next_to_executable().unwrap_or_else(Self::platform_default);
        let data_dir =
            read_data_dir(&base.settings_path()).unwrap_or_else(|| base.data_dir.clone());
        Self {
            cache_dir: data_dir.clone(),
            data_dir,
            config_dir: base.config_dir,
        }
    }

    /// Per-user layout used by the installed application.
    pub fn platform_default() -> Self {
        Self::default_with_app_name("RDitto")
    }

    /// 旧版（沿用 Ditto 命名的目录与文件名），仅用于一次性数据迁移。
    pub fn legacy_default() -> Self {
        Self::default_with_app_name("Ditto")
    }

    fn default_with_app_name(name: &str) -> Self {
        #[cfg(target_os = "windows")]
        {
            let base = env_path("APPDATA")
                .or_else(|| home_dir().map(|home| home.join("AppData").join("Roaming")))
                .unwrap_or_else(|| PathBuf::from("."));
            let local = env_path("LOCALAPPDATA")
                .or_else(|| home_dir().map(|home| home.join("AppData").join("Local")))
                .unwrap_or_else(|| base.clone());
            Self {
                data_dir: base.join(name),
                config_dir: base.join(name),
                cache_dir: local.join(name).join("Cache"),
            }
        }

        #[cfg(target_os = "macos")]
        {
            let home = home_dir().unwrap_or_else(|| PathBuf::from("."));
            let support = home.join("Library").join("Application Support").join(name);
            Self {
                data_dir: support.clone(),
                config_dir: support,
                cache_dir: home.join("Library").join("Caches").join(name),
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
                data_dir: data.join(name),
                config_dir: config.join(name),
                cache_dir: cache.join(name),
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

/// 读取设置文件里 `[General] DataDir`。相对路径按配置文件所在目录（exe 旁）解析。
fn read_data_dir(settings: &Path) -> Option<PathBuf> {
    let text = std::fs::read_to_string(settings).ok()?;
    let mut in_general = false;
    for raw in text.lines() {
        let line = raw.trim();
        if line.starts_with('[') {
            in_general = line.eq_ignore_ascii_case("[General]");
            continue;
        }
        if !in_general {
            continue;
        }
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        if !key.trim().eq_ignore_ascii_case("DataDir") {
            continue;
        }
        let value = value.trim().trim_matches('"');
        if value.is_empty() {
            return None;
        }
        let path = PathBuf::from(value);
        return Some(if path.is_absolute() {
            path
        } else {
            settings.parent()?.join(path)
        });
    }
    None
}

/// 一次性迁移：把旧版本写在用户目录里的 `RDitto.db` / `RDitto.ini` 复制到
/// 便携目录（可执行文件旁）。返回被迁移的旧数据库路径，没有可迁移数据时为 `None`。
pub fn migrate_from_user_profile(target: &AppPaths) -> std::io::Result<Option<PathBuf>> {
    let source = AppPaths::platform_default();
    if source.data_dir == target.data_dir || target.database_path().exists() {
        return Ok(None);
    }
    let source_db = source.database_path();
    if !source_db.exists() {
        return Ok(None);
    }

    target.ensure_dirs()?;
    for suffix in ["", "-wal", "-shm"] {
        let from = source.data_dir.join(format!("RDitto.db{suffix}"));
        if from.exists() {
            let _ = std::fs::copy(&from, target.data_dir.join(format!("RDitto.db{suffix}")));
        }
    }
    if source.settings_path().exists() && !target.settings_path().exists() {
        let _ = std::fs::copy(source.settings_path(), target.settings_path());
    }
    Ok(Some(source_db))
}

/// 一次性迁移：把旧版 `Ditto` 目录里的数据库与配置复制到 `RDitto` 目录。
///
/// 返回旧数据库路径（未发生迁移时为 `None`）。旧文件保留在磁盘上，由用户
/// 自行清理，避免误删唯一的历史数据。
pub fn migrate_legacy(target: &AppPaths) -> std::io::Result<Option<PathBuf>> {
    let legacy = AppPaths::legacy_default();
    if legacy.data_dir == target.data_dir {
        return Ok(None);
    }
    let legacy_db = legacy.data_dir.join("Ditto.db");
    if target.database_path().exists() || !legacy_db.exists() {
        return Ok(None);
    }

    target.ensure_dirs()?;
    for suffix in ["", "-wal", "-shm"] {
        let from = legacy.data_dir.join(format!("Ditto.db{suffix}"));
        if from.exists() {
            let _ = std::fs::copy(&from, target.data_dir.join(format!("RDitto.db{suffix}")));
        }
    }
    let legacy_ini = legacy.config_dir.join("Ditto.ini");
    if legacy_ini.exists() && !target.settings_path().exists() {
        let _ = std::fs::copy(&legacy_ini, target.settings_path());
    }
    Ok(Some(legacy_db))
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
        let paths = AppPaths::portable("/tmp/rditto");
        assert_eq!(paths.data_dir, std::path::Path::new("/tmp/rditto"));
        assert_eq!(paths.database_path().file_name().unwrap(), "RDitto.db");
        assert_eq!(paths.settings_path().file_name().unwrap(), "RDitto.ini");
    }

    #[test]
    fn portable_paths_follow_the_executable() {
        let paths = AppPaths::next_to_executable().expect("test binary path");
        assert_eq!(paths.data_dir, paths.config_dir);
        assert_eq!(paths.data_dir, paths.cache_dir);
        assert!(paths.database_path().is_absolute());
    }

    #[test]
    fn default_layout_is_absolute() {
        let paths = AppPaths::platform_default();
        assert!(paths.data_dir().is_absolute());
        assert!(paths.config_dir().is_absolute());
        assert!(paths.cache_dir().is_absolute());
    }
}
