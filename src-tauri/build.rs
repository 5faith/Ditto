use std::path::{Path, PathBuf};

fn main() {
    tauri_build::build();
    emit_locales();
}

/// Embeds every locale pack found in `resources/i18n` so that shipping a new
/// language only requires dropping a JSON file next to the others; the list of
/// packs is discovered here instead of being hard-coded in Rust or Vue.
fn emit_locales() {
    let manifest = std::env::var("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR is set by cargo");
    let Some(repo_root) = Path::new(&manifest).parent() else {
        return;
    };
    let locales = repo_root.join("resources").join("i18n");
    println!("cargo:rerun-if-changed={}", locales.display());

    let mut packs: Vec<(String, PathBuf)> = Vec::new();
    if let Ok(entries) = std::fs::read_dir(&locales) {
        for entry in entries.flatten() {
            let path = entry.path();
            if path.extension().and_then(|ext| ext.to_str()) != Some("json") {
                continue;
            }
            let Some(stem) = path.file_stem().and_then(|stem| stem.to_str()) else {
                continue;
            };
            println!("cargo:rerun-if-changed={}", path.display());
            packs.push((stem.to_string(), path));
        }
    }
    packs.sort();

    let mut source = String::from(
        "/// Locale packs embedded at build time: `(id, json)`.\n\
         pub const BUILTIN_LOCALES: &[(&str, &str)] = &[\n",
    );
    for (id, path) in packs {
        source.push_str(&format!(
            "    ({:?}, include_str!({:?})),\n",
            id,
            path.display().to_string()
        ));
    }
    source.push_str("];\n");

    let out_dir = std::env::var("OUT_DIR").expect("OUT_DIR is set by cargo");
    std::fs::write(Path::new(&out_dir).join("locales.rs"), source)
        .expect("failed to write generated locales.rs");
}
