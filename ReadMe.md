# RDitto - Cross-Platform Clipboard Manager

RDitto is a local-first clipboard manager. It saves everything placed on the clipboard — text, images, HTML, RTF, file lists and custom formats — and lets you search and re-paste any previous item later.

The application is built on a Rust stack:

| Layer | Implementation |
| --- | --- |
| Domain and storage | `crates/rditto-core` — Rust 2021, SQLite via `rusqlite` (bundled), `aes`/`cbc`/`sha2`, `regex`, `quick-xml` |
| Platform abstraction | `crates/rditto-platform` — clipboard, hotkey, tray, paste injection, window tracking, paths, autostart, secret store (headless backend for tests) |
| Desktop shell | `src-tauri` — Tauri 2, single instance, tray menu, global hotkey, Win32 clipboard monitor and `Ctrl+V` injection |
| User interface | `web` — Vue 3 + TypeScript + Pinia built with Vite |

Supported platforms:

- Windows 10/11 x64
- macOS 12+ (Apple Silicon `arm64` and Intel `x86_64`)
- Linux x64 (WebKitGTK 4.1)

## Features

- Clipboard history with plain, wildcard and regex search
- Groups, pinning, de-duplication, size/count limits and XML import/export
- Global hotkey quick-paste window (default `Ctrl+\``)
- Paste into the previous application
- Multiple copy buffers
- AES-256 encryption of stored clips, compatible with ciphertext from earlier releases
- Themes and language packs read from XML files
- Tray icon and login autostart
- Signed in-app updates from GitHub releases
- Local first: no login, no cloud, no telemetry

Not included in this release: LAN sync and script hooks.

## Status

This repository contains a single implementation: a Rust workspace with a Tauri 2 desktop shell and a Vue 3 front end. Every build, test and release path targets it, and no other runtime or build system is kept around.

## Repository layout

| Path | Purpose |
| --- | --- |
| `crates/rditto-core` | Clip model, clipboard formats, SQLite storage, search, INI config, crypto, themes, language packs, QR |
| `crates/rditto-platform` | Clipboard, hotkey, tray, paste injection, window tracking, paths, autostart and secret-store traits with a headless backend |
| `src-tauri` | Tauri 2 shell: single instance, tray menu, global hotkey, Win32 clipboard monitor and `Ctrl+V` injection, IPC commands |
| `web` | Vue 3 + TypeScript + Pinia UI: main window, quick paste window, settings |
| `resources` | Themes, language packs and icons loaded at runtime |
| `docs` | Requirements analysis and architecture decision records |
| `.scratch` | Issue tracker entries and specs (see [docs/agents/issue-tracker.md](docs/agents/issue-tracker.md)) |

## Data and compatibility

Runtime data lives in `%APPDATA%\RDitto` on Windows (`~/Library/Application Support/RDitto` on macOS, `$XDG_DATA_HOME/RDitto` on Linux): `RDitto.db` for clips and `RDitto.ini` for settings.

Existing data is migrated once on first start: when `RDitto.db` is missing and an earlier release left a `Ditto.db` in `%APPDATA%\Ditto`, that database (including `-wal`/`-shm`) and `Ditto.ini` are copied into the new location. The old files are left in place.

## Requirements

- Rust 1.77+ (stable)
- Node.js 22+
- Windows: Visual Studio Build Tools with the "Desktop development with C++" workload (MSVC compiler and Windows SDK)
- Linux: `libwebkit2gtk-4.1-dev`, `libgtk-3-dev`, `libayatana-appindicator3-dev`, `librsvg2-dev`
- macOS: Xcode command line tools

## Development commands

### First-time setup

```bash
pnpm install             # root and web workspace dependencies, including the Tauri CLI
```

The Tauri CLI is a dev dependency of the root `package.json`, so no `cargo install tauri-cli` is needed.

### Develop

```bash
pnpm run tauri dev       # starts Vite on port 5183, compiles Rust and opens the window
pnpm --dir web run dev   # UI only in a browser, no Rust backend (IPC calls fail)
```

Changes under `web/src` hot-reload; Rust changes trigger a rebuild and restart.

### Check and test

```bash
cargo fmt --all -- --check
cargo clippy --workspace --all-targets -- -D warnings
cargo test --workspace                            # 42 tests
cargo test -p rditto-core                         # core: 25 unit + 5 parity
cargo test -p rditto-core --test parity           # storage, INI, XML and ciphertext parity only
cargo test -p rditto-platform                     # platform layer: 12
pnpm --dir web run build                          # vue-tsc type check plus Vite build
```

### Debug

```bash
./target/debug/RDitto.exe                 # run from a terminal to see panic output
RUST_BACKTRACE=1 ./target/debug/RDitto.exe
```

Runtime files are `RDitto.db` and `RDitto.ini` under `%APPDATA%\RDitto` (`~/Library/Application Support/RDitto` on macOS, `$XDG_DATA_HOME/RDitto` on Linux).

## Run

After a local build, start `target/debug/RDitto.exe`. The process lives in the tray and does not show the main window at startup, so an invisible window does not mean a failed start:

- click the tray icon to open the main window
- `Ctrl+\`` opens the quick-paste window (configurable through `RDitto.ini`)
- the tray menu exposes main window, quick paste, capture now and exit

## Build

```bash
cargo build -p rditto              # target/debug/RDitto.exe
cargo build -p rditto --release    # target/release/RDitto.exe
cargo check --workspace            # type check only, fastest feedback
```

## Package

```bash
pnpm run tauri build                    # every bundle for the current platform
pnpm run tauri build -- --bundles nsis  # Windows installer only
pnpm run tauri build -- --bundles msi   # Windows MSI only
```

| Platform | Output |
| --- | --- |
| Windows | `target/release/bundle/msi/RDitto_<version>_x64_en-US.msi`, `target/release/bundle/nsis/RDitto_<version>_x64-setup.exe` |
| macOS | `target/release/bundle/dmg/RDitto_<version>_*.dmg` |
| Linux | `target/release/bundle/appimage/`, `target/release/bundle/deb/` |

Installer tooling (WiX, NSIS, `dpkg-deb`) is bundled by the Tauri CLI, so no extra setup is needed on top of the build requirements.

## Updates

Releases are signed with a minisign key and announced through `latest.json` on the GitHub release, so an installed RDitto can update itself: **Settings → 诊断 → 检查更新**.

- The public key lives in `src-tauri/tauri.conf.json` (`plugins.updater.pubkey`), the endpoint is `https://github.com/<owner>/RDitto/releases/latest/download/latest.json`.
- The private key stays outside the repository. Generate one with:

```bash
pnpm run tauri signer generate -w ~/.tauri/rditto.key
```

Copy the matching public key from `~/.tauri/rditto.key.pub` into `plugins.updater.pubkey`, then add two repository secrets for the release workflow:

| Secret | Value |
| --- | --- |
| `TAURI_SIGNING_PRIVATE_KEY` | contents of `~/.tauri/rditto.key` |
| `TAURI_SIGNING_PRIVATE_KEY_PASSWORD` | the password chosen when generating it, empty if none |

`bundle.createUpdaterArtifacts` is enabled, so a local `pnpm run tauri build` needs the same key in the environment:

```bash
TAURI_SIGNING_PRIVATE_KEY="$(cat ~/.tauri/rditto.key)" pnpm run tauri build
```

Without the secret the release workflow still publishes installers; it only turns off `createUpdaterArtifacts` for that run, so no `latest.json` is uploaded and existing installs keep their version. Losing the private key means shipped clients can no longer verify updates.

## Versioning

The version has two sources of truth, both updated together:

- `Cargo.toml` → `[workspace.package] version`
- `src-tauri/tauri.conf.json` → `"version"`

## Release

Push a semantic version tag (`vX.Y.Z`) to trigger `.github/workflows/build-and-release.yml`, which builds the desktop bundles on Windows, macOS and Linux and creates a draft GitHub Release. When `TAURI_SIGNING_PRIVATE_KEY` is configured the workflow also signs every bundle and uploads the `latest.json` updater manifest that installed copies poll. Continuous integration for every push/PR runs `.github/workflows/rust.yml` (fmt, clippy, tests, web build and a three-platform link check).

## Documentation

- Requirements analysis: [docs/跨平台改造需求分析-Rust-Vue.md](docs/跨平台改造需求分析-Rust-Vue.md)
- Architecture decisions: [docs/adr/](docs/adr/)
- Issue tracker and specs: [.scratch/](.scratch/)

## Windows Code-Signing Policy

Free code signing on Windows binaries provided by SignPath.io, certificate by SignPath Foundation.

## License

GPL-3.0 — see [LICENSE](LICENSE).
