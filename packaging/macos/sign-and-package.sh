#!/usr/bin/env bash
# Package the macOS app bundle as a zip, optionally codesigning and notarizing
# when the expected secrets are present in the environment.
# Usage: sign-and-package.sh <stage-dir> <version> <arch> <output-dir>
set -euo pipefail

STAGE_DIR="${1:?stage dir required}"
VERSION="${2:?version required}"
ARCH="${3:?arch required}"
OUT_DIR="${4:?output dir required}"

APP="$STAGE_DIR/Ditto.app"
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
ZIP="$OUT_DIR/Ditto-${VERSION}-macos-${ARCH}.zip"
ditto -c -k --sequesterRsrc --keepParent "$APP" "$ZIP"

if [ -n "${MACOS_NOTARY_APPLE_ID:-}" ] && [ -n "${MACOS_NOTARY_TEAM_ID:-}" ] && \
   [ -n "${MACOS_NOTARY_PASSWORD:-}" ]; then
    xcrun notarytool submit "$ZIP" \
        --apple-id "$MACOS_NOTARY_APPLE_ID" \
        --team-id "$MACOS_NOTARY_TEAM_ID" \
        --password "$MACOS_NOTARY_PASSWORD" \
        --wait
fi

echo "Packaged $ZIP"
