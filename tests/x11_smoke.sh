#!/usr/bin/env bash
# Real X11 integration smoke test.
# Usage: tests/x11_smoke.sh <ditto-binary> <resources-dir> [work-dir]
set -euo pipefail

BIN="${1:?ditto binary required}"
RESOURCES="${2:?resources dir required}"
WORK_DIR="${3:-$(mktemp -d)}"

PYTHON="${PYTHON:-python3}"
for tool in Xvfb xclip xdotool "$PYTHON"; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "SKIP: missing required tool $tool" >&2
        exit 0
    fi
done

mkdir -p "$WORK_DIR"
WORK_DIR="$WORK_DIR/run-$$"
mkdir -p "$WORK_DIR"
DISPLAY_FILE="$WORK_DIR/display"
XVFB_PID=""
APP_PID=""
TARGET_PID=""

cleanup() {
    [ -n "$APP_PID" ] && kill "$APP_PID" 2>/dev/null || true
    [ -n "$TARGET_PID" ] && kill "$TARGET_PID" 2>/dev/null || true
    [ -n "$XVFB_PID" ] && kill "$XVFB_PID" 2>/dev/null || true
}
trap cleanup EXIT

Xvfb -displayfd 3 -screen 0 1280x800x24 -nolisten tcp 3>"$DISPLAY_FILE" >"$WORK_DIR/xvfb.log" 2>&1 &
XVFB_PID=$!
for _ in $(seq 1 50); do
    [ -s "$DISPLAY_FILE" ] && break
    sleep 0.1
done
if [ ! -s "$DISPLAY_FILE" ]; then
    echo "FAIL: Xvfb did not start" >&2
    cat "$WORK_DIR/xvfb.log" >&2 || true
    exit 1
fi
export DISPLAY=":$(cat "$DISPLAY_FILE")"

cat >"$WORK_DIR/paste_target.c" <<'C'
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    Display* d = XOpenDisplay(NULL);
    if (!d) return 1;
    Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 500, 300, 0, 0, 0xffffff);
    XSelectInput(d, w, KeyPressMask | ExposureMask | StructureNotifyMask);
    XStoreName(d, w, "DittoPasteTarget");
    XMapWindow(d, w);
    XSetInputFocus(d, w, RevertToParent, CurrentTime);
    XFlush(d);
    FILE* f = fopen(getenv("DITTO_TARGET_LOG"), "w");
    if (!f) return 2;
    setvbuf(f, NULL, _IONBF, 0);
    for (;;) {
        XEvent e;
        XNextEvent(d, &e);
        if (e.type == KeyPress) {
            char buf[32];
            KeySym ks = NoSymbol;
            int n = XLookupString(&e.xkey, buf, sizeof buf, &ks, NULL);
            const char* name = XKeysymToString(ks);
            int control = (e.xkey.state & ControlMask) ? 1 : 0;
            fprintf(f, "KEY %s ctrl=%d n=%d\n", name ? name : "?", control, n);
        }
    }
}
C
${CC:-cc} ${CPPFLAGS:-} "$WORK_DIR/paste_target.c" -o "$WORK_DIR/paste_target" ${LDFLAGS:-} -lX11

export HOME="$WORK_DIR/home"
export XDG_DATA_HOME="$HOME/.local/share"
export XDG_CONFIG_HOME="$HOME/.config"
export XDG_CACHE_HOME="$HOME/.cache"
export DITTO_TARGET_LOG="$WORK_DIR/target-keys.txt"
mkdir -p "$HOME"

export DITTO_PLATFORM=x11
export DITTO_RESOURCE_DIR="$RESOURCES"
export QT_QPA_PLATFORM=xcb
"$BIN" >"$WORK_DIR/app.log" 2>&1 &
APP_PID=$!
sleep 1.5
if ! kill -0 "$APP_PID" 2>/dev/null; then
    echo "FAIL: Ditto exited on startup" >&2
    cat "$WORK_DIR/app.log" >&2 || true
    exit 1
fi

DB="$XDG_DATA_HOME/Ditto/Ditto.db"

wait_for_clip_count() {
    local expected="$1"
    for _ in $(seq 1 40); do
        if [ -f "$DB" ] && "$PYTHON" - "$DB" "$expected" <<'PY'
import sqlite3, sys
con = sqlite3.connect(sys.argv[1])
count = con.execute("select count(*) from Main where bIsGroup=0").fetchone()[0]
sys.exit(0 if count >= int(sys.argv[2]) else 1)
PY
        then
            return 0
        fi
        sleep 0.1
    done
    return 1
}

printf 'smoke first' | xclip -selection clipboard -i
wait_for_clip_count 1
printf 'smoke latest' | xclip -selection clipboard -i
wait_for_clip_count 2

# Multi-format capture.
printf '<b>smoke html</b>' | xclip -selection clipboard -t text/html -i
wait_for_clip_count 3
printf '\x89PNG\r\n\x1a\nSMOKEPNG' | xclip -selection clipboard -t image/png -i
wait_for_clip_count 4
printf 'file:///tmp/smoke-a.txt\r\n' | xclip -selection clipboard -t text/uri-list -i
wait_for_clip_count 5

"$PYTHON" - "$DB" <<'PY'
import sqlite3, sys
con = sqlite3.connect(sys.argv[1])
formats = {}
for parent, name in con.execute("select lParentID, strClipBoardFormat from Data"):
    formats.setdefault(parent, set()).add(name)
rows = con.execute("select lID, mText from Main where bIsGroup=0 order by lID").fetchall()
assert len(rows) == 5, rows
html_id = rows[2][0]
png_id = rows[3][0]
uri_id = rows[4][0]
assert "HTML Format" in formats[html_id] and "CF_UNICODETEXT" not in formats[html_id], formats[html_id]
assert "PNG" in formats[png_id] and "CF_UNICODETEXT" not in formats[png_id], formats[png_id]
assert "CF_HDROP" in formats[uri_id] and "CF_UNICODETEXT" not in formats[uri_id], formats[uri_id]
print("X11 multi-format capture OK")
PY

# Return to a text clip so quick paste selects it.
printf 'smoke paste target' | xclip -selection clipboard -i
wait_for_clip_count 6

"$WORK_DIR/paste_target" >"$WORK_DIR/target.log" 2>&1 &
TARGET_PID=$!
sleep 0.4
TARGET_WINDOW=$(xdotool search --onlyvisible --name "DittoPasteTarget" | head -1)
if [ -z "$TARGET_WINDOW" ]; then
    echo "FAIL: paste target window not found" >&2
    exit 1
fi
xdotool windowfocus --sync "$TARGET_WINDOW" 2>/dev/null || true
sleep 0.2
xdotool key --clearmodifiers ctrl+grave
QUICK_WINDOW=""
for _ in $(seq 1 30); do
    QUICK_WINDOW=$(xdotool search --onlyvisible --name "Quick Paste" 2>/dev/null | head -1 || true)
    [ -n "$QUICK_WINDOW" ] && break
    sleep 0.1
done
if [ -z "$QUICK_WINDOW" ]; then
    echo "FAIL: quick paste window did not open from global hotkey" >&2
    cat "$WORK_DIR/app.log" >&2 || true
    exit 1
fi

xdotool windowactivate --sync "$QUICK_WINDOW" 2>/dev/null || true
sleep 0.2
xdotool key Return
sleep 1.0

CLIPBOARD_AFTER=$(xclip -selection clipboard -o 2>/dev/null || true)
if [ "$CLIPBOARD_AFTER" != "smoke paste target" ]; then
    echo "FAIL: clipboard write-back mismatch: [$CLIPBOARD_AFTER]" >&2
    exit 1
fi
if ! grep -q "KEY v" "$DITTO_TARGET_LOG"; then
    echo "FAIL: auto-paste Ctrl+V did not reach target window" >&2
    cat "$DITTO_TARGET_LOG" >&2 || true
    exit 1
fi
if ! grep -q "KEY Control_L" "$DITTO_TARGET_LOG"; then
    echo "FAIL: auto-paste Ctrl modifier did not reach target window" >&2
    exit 1
fi

echo "X11 smoke test PASS"
