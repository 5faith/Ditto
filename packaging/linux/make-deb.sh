#!/usr/bin/env bash
# Build a Debian package from a portable Linux app directory.
# Usage: make-deb.sh <portable-dir> <version> <output-dir>
#
# <portable-dir> is expected to contain:
#   ditto                 (main executable)
#   share/ditto/          (resources)
#   lib/                  (optional bundled shared libraries)
#   plugins/              (optional bundled Qt plugins)
set -euo pipefail

APP_DIR="${1:?portable app dir required}"
VERSION="${2:?version required}"
OUT_DIR="${3:?output dir required}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARCH="${DEB_ARCH:-$(dpkg --print-architecture)}"

if [ ! -x "$APP_DIR/ditto" ]; then
    echo "missing executable: $APP_DIR/ditto" >&2
    exit 1
fi
if [ ! -d "$APP_DIR/share/ditto" ]; then
    echo "missing resources: $APP_DIR/share/ditto" >&2
    exit 1
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT
DEB_ROOT="$WORK_DIR/ditto_${VERSION}_${ARCH}"
mkdir -p "$DEB_ROOT/DEBIAN" \
         "$DEB_ROOT/usr/bin" \
         "$DEB_ROOT/usr/lib/ditto" \
         "$DEB_ROOT/usr/share/ditto" \
         "$DEB_ROOT/usr/share/applications" \
         "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps" \
         "$DEB_ROOT/usr/share/doc/ditto"

install -m 0755 "$APP_DIR/ditto" "$DEB_ROOT/usr/lib/ditto/ditto"
cp -a "$APP_DIR/share/ditto/." "$DEB_ROOT/usr/share/ditto/"
if [ -d "$APP_DIR/lib" ]; then
    cp -a "$APP_DIR/lib" "$DEB_ROOT/usr/lib/ditto/lib"
fi
if [ -d "$APP_DIR/plugins" ]; then
    cp -a "$APP_DIR/plugins" "$DEB_ROOT/usr/lib/ditto/plugins"
fi

install -m 0755 "$ROOT_DIR/packaging/linux/ditto.desktop" \
    "$DEB_ROOT/usr/share/applications/ditto.desktop"
if [ -f "$ROOT_DIR/resources/ditto.png" ]; then
    install -m 0644 "$ROOT_DIR/resources/ditto.png" \
        "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps/ditto.png"
fi
if [ -f "$ROOT_DIR/LICENSE" ]; then
    install -m 0644 "$ROOT_DIR/LICENSE" "$DEB_ROOT/usr/share/doc/ditto/copyright"
fi
if [ -f "$ROOT_DIR/ReadMe.md" ]; then
    install -m 0644 "$ROOT_DIR/ReadMe.md" "$DEB_ROOT/usr/share/doc/ditto/README.md"
fi

cat >"$DEB_ROOT/usr/bin/ditto" <<'WRAPPER'
#!/usr/bin/env bash
set -e
export LD_LIBRARY_PATH="/usr/lib/ditto/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="/usr/lib/ditto/plugins"
export DITTO_RESOURCE_DIR="/usr/share/ditto"
if [ -z "${DITTO_PLATFORM:-}" ] && [ -n "${DISPLAY:-}" ]; then
    export DITTO_PLATFORM=x11
fi
exec /usr/lib/ditto/ditto "$@"
WRAPPER
chmod 0755 "$DEB_ROOT/usr/bin/ditto"

INSTALLED_KB=$(du -sk "$DEB_ROOT/usr" | awk '{print $1}')
cat >"$DEB_ROOT/DEBIAN/control" <<EOF
Package: ditto
Version: ${VERSION}
Section: utils
Priority: optional
Architecture: ${ARCH}
Maintainer: 5faith <supzachi@foxmail.com>
Installed-Size: ${INSTALLED_KB}
Depends: libc6 (>= 2.34)
Description: RDitto cross-platform clipboard manager
 RDitto is a local-first clipboard manager that saves text, images,
 HTML, RTF, file lists and custom formats. It supports search,
 quick paste via global hotkey, copy buffers, themes, language packs,
 encryption and optional LAN sync.
EOF

mkdir -p "$OUT_DIR"
OUT_FILE="$OUT_DIR/RDitto_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$DEB_ROOT" "$OUT_FILE" >/dev/null
echo "$OUT_FILE"
