#!/usr/bin/env bash
# Build an AppImage from a CMake install staging directory.
# Usage: make-appimage.sh <stage-dir> <version> <output-dir>
set -euo pipefail

STAGE_DIR="${1:?stage dir required}"
VERSION="${2:?version required}"
OUT_DIR="${3:?output dir required}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

WORK_DIR="$(mktemp -d)"
APPDIR="$WORK_DIR/Ditto.AppDir"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/ditto" \
         "$APPDIR/usr/share/applications" "$APPDIR/usr/share/icons/hicolor/256x256/apps"

cp "$STAGE_DIR/ditto" "$APPDIR/usr/bin/ditto"
cp -a "$STAGE_DIR/share/ditto/." "$APPDIR/usr/share/ditto/"
cp "$ROOT_DIR/packaging/linux/ditto.desktop" "$APPDIR/usr/share/applications/ditto.desktop"
cp "$ROOT_DIR/packaging/linux/AppRun" "$APPDIR/AppRun"
chmod +x "$APPDIR/AppRun" "$APPDIR/usr/bin/ditto"
if [ -f "$ROOT_DIR/resources/ditto.png" ]; then
    cp "$ROOT_DIR/resources/ditto.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/ditto.png"
    cp "$ROOT_DIR/resources/ditto.png" "$APPDIR/ditto.png"
fi

LINUXDEPLOY="${LINUXDEPLOY:-linuxdeploy-x86_64.AppImage}"
if ! command -v "$LINUXDEPLOY" >/dev/null 2>&1 && [ ! -x "$LINUXDEPLOY" ]; then
    echo "linuxdeploy not available; skipping AppImage build" >&2
    exit 2
fi

mkdir -p "$OUT_DIR"
cd "$WORK_DIR"
"$LINUXDEPLOY" --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/ditto.desktop" \
    --icon-file "$APPDIR/ditto.png" \
    --output appimage
mv Ditto*.AppImage "$OUT_DIR/Ditto-${VERSION}-linux-x64.AppImage"
