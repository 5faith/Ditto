#!/usr/bin/env bash
# Package the macOS app bundle as a zip, optionally codesigning and notarizing
# when the expected secrets are present in the environment.
# Usage: sign-and-package.sh <stage-dir> <version> <arch> <output-dir>
set -euo pipefail

STAGE_DIR="${1:?stage dir required}"
VERSION="${2:?version required}"
ARCH="${3:?arch required}"
OUT_DIR="${4:?output dir required}"

APP="$STAGE_DIR/RDitto.app"
if [ ! -d "$APP" ]; then
    echo "App bundle not found at $APP" >&2
    exit 1
fi

# Bundle resources inside the .app so the installed app is self-contained.
mkdir -p "$APP/Contents/Resources/share/ditto"
cp -a "$STAGE_DIR/share/ditto/." "$APP/Contents/Resources/share/ditto/"

if [ -n "${MACOS_CERTIFICATE:-}" ] && [ -n "${MACOS_CERTIFICATE_PASSWORD:-}" ]; then
    KEYCHAIN="$RUNNER_TEMP/ditto-signing.keychain-db"
    KEYCHAIN_PASSWORD="$(openssl rand -hex 16)"
    echo "$MACOS_CERTIFICATE" | base64 --decode > "$RUNNER_TEMP/cert.p12"
    security create-keychain -p "$KEYCHAIN_PASSWORD" "$KEYCHAIN"
    security set-keychain-settings -lut 21600 "$KEYCHAIN"
    security unlock-keychain -p "$KEYCHAIN_PASSWORD" "$KEYCHAIN"
    security import "$RUNNER_TEMP/cert.p12" -P "$MACOS_CERTIFICATE_PASSWORD" \
        -A -t cert -f pkcs12 -k "$KEYCHAIN"
    security list-keychains -d user -s "$KEYCHAIN" $(security list-keychains -d user | tr -d '"')
    security set-key-partition-list -S apple-tool:,apple: -k "$KEYCHAIN_PASSWORD" "$KEYCHAIN"

    IDENTITY="${MACOS_SIGN_IDENTITY:-Developer ID Application}"
    codesign --force --deep --options runtime --timestamp \
        --sign "$IDENTITY" "$APP"
fi

mkdir -p "$OUT_DIR"
case "$ARCH" in
    arm64|aarch64) ARCH_LABEL="aarch64" ;;
    x86_64|x64|amd64) ARCH_LABEL="x64" ;;
    *) ARCH_LABEL="$ARCH" ;;
esac

APP_TAR="$OUT_DIR/RDitto_${VERSION}_${ARCH_LABEL}.app.tar.gz"
DMG="$OUT_DIR/RDitto_${VERSION}_${ARCH_LABEL}.dmg"
tar -czf "$APP_TAR" -C "$STAGE_DIR" RDitto.app
rm -f "$DMG"
hdiutil create -volname "RDitto" -srcfolder "$APP" -ov -format UDZO "$DMG"

if [ -n "${MACOS_NOTARY_APPLE_ID:-}" ] && [ -n "${MACOS_NOTARY_TEAM_ID:-}" ] && \
   [ -n "${MACOS_NOTARY_PASSWORD:-}" ]; then
    xcrun notarytool submit "$DMG" \
        --apple-id "$MACOS_NOTARY_APPLE_ID" \
        --team-id "$MACOS_NOTARY_TEAM_ID" \
        --password "$MACOS_NOTARY_PASSWORD" \
        --wait
    xcrun stapler staple "$DMG" || true
fi

echo "Packaged $APP_TAR and $DMG"
