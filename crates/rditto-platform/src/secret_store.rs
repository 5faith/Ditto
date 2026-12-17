//! Storage for small secrets (master password, sync tokens).
//!
//! Ported from `platform/include/rditto/platform/secret_store.h`. On Windows the
//! Tauri shell prefers DPAPI; the JSON file store below is the fallback used on
//! every platform and by tests.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

pub trait SecretStore: Send + Sync {
    fn set_secret(&self, key: &str, value: &str) -> bool;
    fn get_secret(&self, key: &str) -> Option<String>;
    fn delete_secret(&self, key: &str) -> bool;
    fn is_supported(&self) -> bool;
    fn capability_note(&self) -> String;
}

/// Plain JSON file store. Keeps values in a single `secrets.json` next to the
/// configuration file and restricts permissions on Unix.
pub struct JsonFileSecretStore {
    path: PathBuf,
}

impl JsonFileSecretStore {
    pub fn new(path: impl AsRef<Path>) -> Self {
        Self {
            path: path.as_ref().to_path_buf(),
        }
    }

    pub fn path(&self) -> &Path {
        &self.path
    }

    fn load(&self) -> BTreeMap<String, String> {
        std::fs::read_to_string(&self.path)
            .ok()
            .and_then(|text| serde_json::from_str(&text).ok())
            .unwrap_or_default()
    }

    fn save(&self, secrets: &BTreeMap<String, String>) -> bool {
        if let Some(parent) = self.path.parent() {
            if !parent.as_os_str().is_empty() && std::fs::create_dir_all(parent).is_err() {
                return false;
            }
        }
        let Ok(text) = serde_json::to_string_pretty(secrets) else {
            return false;
        };
        let written = std::fs::write(&self.path, text).is_ok();
        #[cfg(unix)]
        if written {
            use std::os::unix::fs::PermissionsExt;
            let _ = std::fs::set_permissions(&self.path, std::fs::Permissions::from_mode(0o600));
        }
        written
    }
}

impl SecretStore for JsonFileSecretStore {
    fn set_secret(&self, key: &str, value: &str) -> bool {
        let mut secrets = self.load();
        secrets.insert(key.to_string(), value.to_string());
        self.save(&secrets)
    }

    fn get_secret(&self, key: &str) -> Option<String> {
        self.load().remove(key)
    }

    fn delete_secret(&self, key: &str) -> bool {
        let mut secrets = self.load();
        if secrets.remove(key).is_none() {
            return false;
        }
        self.save(&secrets)
    }

    fn is_supported(&self) -> bool {
        true
    }

    fn capability_note(&self) -> String {
        "Secrets are stored in a permission restricted JSON file.".to_string()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stores_and_removes_secrets() {
        let dir = std::env::temp_dir().join(format!(
            "rditto-secret-test-{}-{}",
            std::process::id(),
            std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        let store = JsonFileSecretStore::new(dir.join("secrets.json"));

        assert!(store.get_secret("master").is_none());
        assert!(store.set_secret("master", "s3cret"));
        assert_eq!(store.get_secret("master").as_deref(), Some("s3cret"));
        assert!(store.delete_secret("master"));
        assert!(store.get_secret("master").is_none());
        assert!(!store.delete_secret("master"));

        let _ = std::fs::remove_dir_all(&dir);
    }
}
