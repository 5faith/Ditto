# RDitto - Cross-Platform Clipboard Manager

RDitto is a local-first clipboard manager. It saves everything placed on the clipboard — text, images, HTML, RTF, file lists and custom formats — and lets you search and re-paste any previous item later.

Now built with a shared C++17 core, a platform abstraction layer and a Qt 6 Widgets UI, supporting:

- Windows 10/11 x64
- macOS 12+ (Apple Silicon `arm64` and Intel `x86_64`)
- Linux x64 (Ubuntu 22.04+, X11 session; Wayland support is limited and detected at runtime)

## Features

- Clipboard history with plain, wildcard and regex search
- Groups, pinning, de-duplication, size/count limits and XML import/export
- Global hotkey quick-paste window (default `Ctrl+\``)
- Paste to the previous application, with permission guidance on macOS
- Multiple copy buffers
- Local encryption compatible with the existing Ditto encryption format
- Themes and language packs from the existing XML format
- Tray icon / menu bar item and login autostart
- ChaiScript "on copy" hooks
- Optional LAN sync socket layer (off by default)
- Local first: no login, no cloud, no telemetry

## Build

Requirements: CMake 3.24+, a C++17 compiler, and Qt 6.4+ (Widgets) for the desktop UI.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDITTO_BUILD_UI=ON -DDITTO_BUILD_TESTS=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

On Linux, install the X11/Xfixes/Xtst development packages and Qt base development packages first (see `.github/workflows/build.yml` for the exact package list). To build and test only the core/platform layers without Qt:

```bash
cmake -S . -B build -DDITTO_BUILD_UI=OFF -DDITTO_BUILD_TESTS=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

## Release

Push a semantic version tag (`vX.Y.Z`) to trigger the cross-platform release workflow:
`.github/workflows/build-and-release.yml` builds Windows, macOS (`arm64`/`x86_64`) and Linux artifacts and creates a draft GitHub Release with SHA256 checksums.

## Documentation

- Requirements analysis: [docs/跨平台改造需求分析.md](docs/跨平台改造需求分析.md)
- Architecture decisions: [docs/adr/](docs/adr/)
- Spec and work tickets: [.scratch/cross-platform-transformation/](.scratch/cross-platform-transformation/)

## Windows Code-Signing Policy

Free code signing on Windows binaries provided by SignPath.io, certificate by SignPath Foundation.

## License

GPL-3.0 — see [LICENSE](LICENSE).
