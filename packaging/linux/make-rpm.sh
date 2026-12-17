#!/usr/bin/env bash
# Build an RPM package from a portable Linux app directory.
# Usage: make-rpm.sh <portable-dir> <version> <output-dir>
set -euo pipefail

APP_DIR="${1:?portable app dir required}"
VERSION="${2:?version required}"
OUT_DIR="${3:?output dir required}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARCH="x86_64"

if ! command -v rpmbuild >/dev/null 2>&1; then
    echo "rpmbuild is required (Ubuntu: sudo apt-get install rpm)" >&2
    exit 1
fi
if [ ! -x "$APP_DIR/ditto" ] || [ ! -d "$APP_DIR/share/ditto" ]; then
    echo "invalid portable app dir: $APP_DIR" >&2
    exit 1
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT
TOP_DIR="$WORK_DIR/rpmbuild"
SPEC="$WORK_DIR/ditto.spec"
WRAPPER="$WORK_DIR/ditto-wrapper"
mkdir -p "$TOP_DIR"/{BUILD,RPMS,SOURCES,SPECS,SRPMS}

cat >"$WRAPPER" <<'SH'
#!/usr/bin/env bash
set -e
export LD_LIBRARY_PATH="/usr/lib/ditto/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="/usr/lib/ditto/plugins"
export DITTO_RESOURCE_DIR="/usr/share/ditto"
if [ -z "${DITTO_PLATFORM:-}" ] && [ -n "${DISPLAY:-}" ]; then
    export DITTO_PLATFORM=x11
fi
exec /usr/lib/ditto/ditto "$@"
SH
chmod 0755 "$WRAPPER"

cat >"$SPEC" <<EOF
%define __os_install_post %{nil}
%define debug_package %{nil}
Name:           ditto
Version:        ${VERSION}
Release:        1
Summary:        RDitto cross-platform clipboard manager
License:        GPL-3.0
BuildArch:      ${ARCH}
AutoReqProv:    no

%description
RDitto is a local-first clipboard manager that saves text, images, HTML, RTF,
file lists and custom formats. It supports search, quick paste via global
hotkey, copy buffers, themes, language packs, encryption and optional LAN sync.

%install
rm -rf %{buildroot}
mkdir -p %{buildroot}/usr/bin
mkdir -p %{buildroot}/usr/lib/ditto
mkdir -p %{buildroot}/usr/share/ditto
mkdir -p %{buildroot}/usr/share/applications
mkdir -p %{buildroot}/usr/share/icons/hicolor/256x256/apps
mkdir -p %{buildroot}/usr/share/doc/ditto
install -m 0755 "${APP_DIR}/ditto" %{buildroot}/usr/lib/ditto/ditto
cp -a "${APP_DIR}/share/ditto/." %{buildroot}/usr/share/ditto/
if [ -d "${APP_DIR}/lib" ]; then cp -a "${APP_DIR}/lib" %{buildroot}/usr/lib/ditto/lib; fi
if [ -d "${APP_DIR}/plugins" ]; then cp -a "${APP_DIR}/plugins" %{buildroot}/usr/lib/ditto/plugins; fi
install -m 0755 "${ROOT_DIR}/packaging/linux/ditto.desktop" %{buildroot}/usr/share/applications/ditto.desktop
if [ -f "${ROOT_DIR}/resources/ditto.png" ]; then install -m 0644 "${ROOT_DIR}/resources/ditto.png" %{buildroot}/usr/share/icons/hicolor/256x256/apps/ditto.png; fi
if [ -f "${ROOT_DIR}/LICENSE" ]; then install -m 0644 "${ROOT_DIR}/LICENSE" %{buildroot}/usr/share/doc/ditto/copyright; fi
if [ -f "${ROOT_DIR}/ReadMe.md" ]; then install -m 0644 "${ROOT_DIR}/ReadMe.md" %{buildroot}/usr/share/doc/ditto/README.md; fi
install -m 0755 "${WRAPPER}" %{buildroot}/usr/bin/ditto

%files
%defattr(-,root,root,-)
/usr/bin/ditto
/usr/lib/ditto
/usr/share/ditto
/usr/share/applications/ditto.desktop
/usr/share/icons/hicolor/256x256/apps/ditto.png
/usr/share/doc/ditto
EOF

rpmbuild --define "_topdir $TOP_DIR" -bb "$SPEC" >/dev/null
RPM_BUILT=$(find "$TOP_DIR/RPMS" -name "ditto-${VERSION}-1*.rpm" | head -1)
if [ -z "$RPM_BUILT" ]; then
    echo "rpmbuild did not produce an RPM" >&2
    exit 1
fi
mkdir -p "$OUT_DIR"
OUT_FILE="$OUT_DIR/RDitto-${VERSION}-1.${ARCH}.rpm"
cp "$RPM_BUILT" "$OUT_FILE"
echo "$OUT_FILE"
