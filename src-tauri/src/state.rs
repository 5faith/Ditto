//! Shared application state: one SQLite connection and one config store, both
//! behind `Mutex` so that IPC commands, the clipboard monitor and the hotkey
//! handler never race on the database.

use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex;

use rditto_core::{ClipRepository, ConfigStore};
use rditto_platform::{migrate_legacy, AppPaths, Paths};

pub struct AppState {
    pub repository: Mutex<ClipRepository>,
    pub config: Mutex<ConfigStore>,
    pub db_path: PathBuf,
    pub monitoring: AtomicBool,
    /// Non-fatal problem from startup (e.g. the database fell back to memory).
    pub startup_warning: Mutex<Option<String>>,
}

impl AppState {
    pub fn load() -> Self {
        let paths = AppPaths::platform_default();
        let _ = paths.ensure_dirs();

        // 从旧版 Ditto 目录一次性复制历史数据，避免改名后丢记录。
        let migration = migrate_legacy(&paths).ok().flatten();

        let settings_path = paths.settings_path();
        let config = ConfigStore::new(&settings_path);

        let configured = config.get_string("General", "DBPath", "");
        let db_path = if configured.trim().is_empty() {
            paths.database_path()
        } else {
            PathBuf::from(configured.trim())
        };

        let mut warning = migration.map(|legacy_db| {
            format!(
                "已从旧版目录 {} 迁移数据库与配置到 {}（旧文件保留）。",
                legacy_db.display(),
                paths.data_dir.display()
            )
        });

        let (repository, open_warning) = match ClipRepository::open(&db_path) {
            Ok(repository) => (repository, None),
            Err(error) => {
                let fallback = ClipRepository::open_in_memory().unwrap_or_else(|inner| {
                    panic!("RDitto: failed to open the database and the fallback: {inner}")
                });
                (
                    fallback,
                    Some(format!(
                        "无法打开数据库 {}：{error}。当前使用临时内存库，记录不会保存。",
                        db_path.display()
                    )),
                )
            }
        };

        if let Some(open_warning) = open_warning {
            warning = Some(match warning {
                Some(existing) => format!("{existing} {open_warning}"),
                None => open_warning,
            });
        }

        Self {
            repository: Mutex::new(repository),
            config: Mutex::new(config),
            db_path,
            monitoring: AtomicBool::new(true),
            startup_warning: Mutex::new(warning),
        }
    }

    pub fn is_monitoring(&self) -> bool {
        self.monitoring.load(Ordering::Relaxed)
    }

    pub fn set_monitoring(&self, enabled: bool) {
        self.monitoring.store(enabled, Ordering::Relaxed);
    }
}
