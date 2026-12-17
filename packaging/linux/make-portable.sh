#!/usr/bin/env bash
# Assemble a self-contained portable Linux app directory from a CMake install stage.
# Usage: make-portable.sh <stage-dir> <version> <output-parent-dir> <qt-lib-dir> <qt-plugin-dir>
# Output: <output-parent-dir>/Ditto-<version>-linux-x64/
set -euo pipefail

STAGE_DIR="${1:?stage dir required}"
VERSION="${2:?version required}"
OUT_PARENT="${3:?output parent dir required}"
QT_LIB_DIR="${4:?qt lib dir required}"
QT_PLUGIN_DIR="${5:?qt plugin dir required}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

if [ ! -x "$STAGE_DIR/ditto" ]; then
    echo "missing executable: $STAGE_DIR/ditto" >&2
    exit 1
fi
if [ ! -d "$STAGE_DIR/share/ditto" ]; then
    echo "missing resources: $STAGE_DIR/share/ditto" >&2
    exit 1
fi
if [ ! -d "$QT_LIB_DIR" ] || [ ! -d "$QT_PLUGIN_DIR" ]; then
    echo "missing Qt directories: lib=$QT_LIB_DIR plugins=$QT_PLUGIN_DIR" >&2
    exit 1
fi

APP_DIR="$OUT_PARENT/RDitto-${VERSION}-linux-x64"
rm -rf "$APP_DIR"
mkdir -p "$APP_DIR/share/ditto" "$APP_DIR/lib"
install -m 0755 "$STAGE_DIR/ditto" "$APP_DIR/ditto"
cp -a "$STAGE_DIR/share/ditto/." "$APP_DIR/share/ditto/"
cp -a "$QT_PLUGIN_DIR" "$APP_DIR/plugins"

python3 - "$APP_DIR" "$QT_LIB_DIR" <<'PY'
import glob, os, re, shutil, subprocess, sys

app_dir, qt_lib_dir = sys.argv[1], sys.argv[2]
env = os.environ.copy()
env['LD_LIBRARY_PATH'] = qt_lib_dir + (':' + env['LD_LIBRARY_PATH'] if env.get('LD_LIBRARY_PATH') else '')
exclude = {'linux-vdso.so.1', 'ld-linux-x86-64.so.2'}
skip = re.compile(r'^(libc|libm|libdl|libpthread|librt|libresolv|libnsl|libutil|libanl|libBrokenLocale|libmvec|libthread_db|libnss_.*)\.so')

queue = [os.path.join(app_dir, 'ditto')] + glob.glob(os.path.join(app_dir, 'plugins', '**', '*.so*'), recursive=True)
libs = {}
while queue:
    current = queue.pop()
    try:
        out = subprocess.check_output(['ldd', current], env=env, stderr=subprocess.DEVNULL, text=True)
    except Exception:
        continue
    for line in out.splitlines():
        match = re.search(r'=>\s+(\S+)\s+\(', line)
        if not match:
            continue
        path = match.group(1)
        if not path.startswith('/'):
            continue
        name = os.path.basename(path)
        if name in exclude or skip.match(name) or name in libs:
            continue
        libs[name] = path
        queue.append(path)

for name, path in sorted(libs.items()):
    shutil.copy2(path, os.path.join(app_dir, 'lib', name), follow_symlinks=True)
print(f'Bundled {len(libs)} shared libraries')
PY

cat >"$APP_DIR/RDitto.sh" <<'SH'
#!/usr/bin/env bash
set -e
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export LD_LIBRARY_PATH="$DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$DIR/plugins"
export DITTO_RESOURCE_DIR="$DIR/share/ditto"
if [ -z "${DITTO_PLATFORM:-}" ] && [ -n "${DISPLAY:-}" ]; then
    export DITTO_PLATFORM=x11
fi
exec "$DIR/ditto" "$@"
SH
chmod 0755 "$APP_DIR/RDitto.sh"

[ -f "$ROOT_DIR/LICENSE" ] && cp "$ROOT_DIR/LICENSE" "$APP_DIR/"
[ -f "$ROOT_DIR/ReadMe.md" ] && cp "$ROOT_DIR/ReadMe.md" "$APP_DIR/"

echo "$APP_DIR"
