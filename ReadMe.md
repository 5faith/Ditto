# RDitto - Cross-Platform Clipboard Manager

RDitto is a local-first clipboard manager. It saves everything placed on the clipboard — text, images, HTML, RTF, file lists and custom formats — and lets you search and re-paste any previous item later.

Built with a Rust core (`crates/rditto-core`, `crates/rditto-platform`), a platform abstraction layer and a Vue 3 + TypeScript UI on Tauri 2, supporting:

- Windows 10/11 x64
- macOS 12+ (Apple Silicon `arm64` and Intel `x86_64`)
- Linux x64 (WebKitGTK 4.1)

## Features

- Clipboard history with plain, wildcard and regex search
- Groups, pinning, de-duplication, size/count limits and XML import/export
- Global hotkey quick-paste window (default `Ctrl+\``)
- Paste into the previous application
- Multiple copy buffers
- Encryption compatible with the existing RDitto ciphertext format
- Themes and language packs from the existing XML format
- Tray icon and login autostart
- Local first: no login, no cloud, no telemetry

Not included in this release (deferred, see [ADR-0005](docs/adr/0005-retire-cpp-qt.md)): LAN sync and script hooks.

Existing data is migrated once on first start: when `%APPDATA%\RDitto\RDitto.db` is missing and the legacy `%APPDATA%\Ditto\Ditto.db` exists, the database (including `-wal`/`-shm`) and `Ditto.ini` are copied into the new location. The legacy files are left in place.

## Requirements

- Rust 1.77+ (stable)
- Node.js 22+
- Windows: either the MSVC toolchain (Visual Studio Build Tools with "Desktop development with C++") or `rustup target add x86_64-pc-windows-gnu` with a MinGW-w64 GCC/LLVM-MinGW toolchain on `PATH`
- Linux: `libwebkit2gtk-4.1-dev`, `libgtk-3-dev`, `libayatana-appindicator3-dev`, `librsvg2-dev`
- macOS: Xcode command line tools

## Build and test

```bash
npm --prefix web ci
npm --prefix web run build

cargo fmt --all -- --check
cargo clippy --workspace --all-targets -- -D warnings
cargo test --workspace
cargo build -p rditto
```

The desktop binary is produced by the `rditto` package as `RDitto` (`target/<target>/debug/RDitto.exe` on Windows).

Installers (MSI/NSIS, dmg, AppImage/deb) are produced with the Tauri CLI:

```bash
cargo install tauri-cli --locked
cargo tauri build
```

## Release

Push a semantic version tag (`vX.Y.Z`) to trigger `.github/workflows/build-and-release.yml`, which builds the desktop bundles on Windows, macOS and Linux and creates a draft GitHub Release. Continuous integration for every push/PR runs `.github/workflows/rust.yml` (fmt, clippy, tests, web build and a three-platform link check).

## Documentation

- Requirements analysis: [docs/跨平台改造需求分析-Rust-Vue.md](docs/跨平台改造需求分析-Rust-Vue.md)
- Architecture decisions: [docs/adr/](docs/adr/)
- C++ retirement plan and spec: [.scratch/cpp-retirement/spec.md](.scratch/cpp-retirement/spec.md)

## Windows Code-Signing Policy

Free code signing on Windows binaries provided by SignPath.io, certificate by SignPath Foundation.

## License

GPL-3.0 — see [LICENSE](LICENSE).
