//! Shared application state: one SQLite connection and one config store, both
//! behind `Mutex` so that IPC commands, the clipboard monitor and the hotkey
//! handler never race on the database.

use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex;

use rditto_core::{ClipRepository, ConfigStore};
use rditto_platform::{migrate_from_user_profile, migrate_legacy, AppPaths, Paths};

pub struct AppState {
    pub repository: Mutex<ClipRepository>,
    pub config: Mutex<ConfigStore>,
    /// 数据目录：默认可执行文件所在目录（便携式）。
    pub data_dir: PathBuf,
    pub db_path: PathBuf,
    pub monitoring: AtomicBool,
    /// Non-fatal problem from startup (e.g. the database fell back to memory).
    pub startup_warning: Mutex<Option<String>>,
}

impl AppState {
    pub fn load() -> Self {
        // 可执行文件旁边就是数据目录（便携式）；不再写入 %APPDATA% / %LOCALAPPDATA%。
        let paths = AppPaths::current();
        let _ = paths.ensure_dirs();

        // 旧版本把数据放在用户目录：先复制到便携目录，再处理更早的 Ditto 目录。
        let migrated = migrate_from_user_profile(&paths)
            .ok()
            .flatten()
            .or_else(|| migrate_legacy(&paths).ok().flatten());

        let settings_path = paths.settings_path();
        let config = ConfigStore::new(&settings_path);

        let configured = config.get_string("General", "DBPath", "");
        let db_path = if configured.trim().is_empty() {
            paths.database_path()
        } else {
            PathBuf::from(configured.trim())
        };

        let mut warning = migrated.map(|legacy_db| {
            format!(
                "已从旧目录 {} 迁移数据库与配置到 {}（旧文件保留）。",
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
            data_dir: paths.data_dir.clone(),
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
