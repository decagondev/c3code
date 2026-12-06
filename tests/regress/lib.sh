#!/bin/bash
# Shared helpers for the regression tests: Wine + Xvfb, the fake agents, seeding state, assertions.
# Tests drive the real c3code.exe through the keyboard/mouse (xdotool) and check what it saved.
set -u
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
export WINEPREFIX=${WINEPREFIX:-$HOME/.wine} WINEDEBUG=-all DISPLAY=${DISPLAY_NUM:-:98} LANG=C.UTF-8   # UTF-8 so Wine maps non-ASCII file names
W="$WINEPREFIX/drive_c"
APP="$W/users/$(whoami)/AppData/Roaming/c3code"
BIN="$W/c3"
SHOTS=${SHOTS:-/tmp/c3regress}
mkdir -p "$SHOTS" "$BIN" "$W/proj"
mkdir -p "/run/user/$(id -u)" 2>/dev/null && chmod 700 "/run/user/$(id -u)" 2>/dev/null   # Wine 9 aborts at start without it

build_fakes() {   # the stand-in agents (and gh), built once per run
    local CC=x86_64-w64-mingw32-gcc
    $CC -O2 -o "$BIN/claude.exe" "$ROOT/tests/fake_claude.c" || return 1
    $CC -O2 -o "$BIN/codex.exe" "$ROOT/tests/fake_codex.c" || return 1
    for a in grok opencode cursor-agent gemini qwen goose copilot; do $CC -O2 -o "$BIN/$a.exe" "$ROOT/tests/fake_acp.c" || return 1; done
    $CC -O2 -o "$BIN/gh.exe" "$ROOT/tests/fake_gh.c" || return 1
    $CC -O2 -o "$BIN/msedge.exe" "$ROOT/tests/fake_msedge.c" || return 1
    $CC -O2 -municode -o "$BIN/acc_probe.exe" "$ROOT/tests/acc_probe.c" -loleacc -lole32 -loleaut32 -luuid || return 1   # what a screen reader reads (t90)
    $CC -O2 -municode -o "$BIN/uia_probe.exe" "$ROOT/tests/uia_probe.c" -lole32 -loleaut32 -luuid || return 1   # the terminal, through UI Automation (t93)
    $CC -O2 -std=c11 -municode -I"$ROOT/src" -I"$ROOT/vendor" -o "$BIN/uia_text_test.exe" "$ROOT/tests/uia_text_test.c" "$ROOT/src/ui/uia_text.c" "$ROOT/src/ui/uia_vt.c" "$ROOT/src/text/vt.c" "$ROOT/src/text/wcwidth.c" -lole32 -loleaut32 -luuid || return 1   # its text, in-process (t93)
    $CC -O2 -municode -o "$BIN/sr_check.exe" "$ROOT/tests/sr_check.c" || return 1   # the check run on Windows (t94)
    cp "$ROOT/build/c3code.exe" "$BIN/c3code.exe"
}

fresh() {   # an empty data folder, then the index given on stdin
    rm -rf "$APP"; mkdir -p "$APP/threads"; rm -f "$W/proj/.c3code/language.json"   # (no plain-language level left over from another test)
    cat > "$APP/index.json"
}
now() { date +%s; }

own_xvfb() {   # $XPID is still the Xvfb we started: one that exited at once (its display taken) leaves a number that the
    # system soon gives to another process (pid_max 32768), and a kill would stop that one (another check's server, say)
    [ -n "${XPID:-}" ] && [ "$(cat /proc/$XPID/comm 2>/dev/null)" = Xvfb ]
}
launch() {   # launch [ENV=VAL ...]: start Xvfb and c3code in C:\proj
    Xvfb "$DISPLAY" -screen 0 1700x950x24 >/dev/null 2>&1 & XPID=$!
    sleep 1.5
    (cd "$W/proj" && env FAKE_STREAM_MS=60 FAKE_STEPS=3 C3CODE_MONO_FONT="DejaVu Sans Mono" "$@" wine 'C:\c3\c3code.exe' ${C3ARGS:-} </dev/null >/tmp/c3regress_wine.log 2>&1 &)
    for i in $(seq 1 40); do WID=$(xdotool search --name "c3code" 2>/dev/null | head -1); [ -n "$WID" ] && break; sleep 0.5; done
    sleep 3
}
finish() {   # close c3code properly (so it saves), then stop everything
    local wid; wid=$(xdotool search --name "c3code" 2>/dev/null | head -1)
    [ -n "$wid" ] && xdotool key --window "$wid" alt+F4 && sleep 2
    wineserver -k >/dev/null 2>&1; own_xvfb && kill $XPID 2>/dev/null; sleep 0.5
}
key() { xdotool key --clearmodifiers "$@" 2>/dev/null; sleep 0.4; }
typ() { xdotool type --delay 15 "$1" 2>/dev/null; sleep 0.3; }
click() { xdotool mousemove "$1" "$2" click 1 2>/dev/null; sleep 0.6; }
shot() { import -window root "$SHOTS/$1.png"; }
palette() { key ctrl+k; sleep 0.6; typ "$1"; sleep 0.4; key Return; }
composer() { click 700 760; typ "$1"; key Return; }

FAILS=0
check() {   # check "description" python-expression  (j = index.json, log(uid) = thread events, read(path))
    local desc=$1 expr=$2
    if APP="$APP" W="$W" python3 - "$expr" <<'PY'
import json, os, sys, time
APP, W = os.environ["APP"], os.environ["W"]
j = json.load(open(APP + "/index.json"))
def log(uid): return [json.loads(l) for l in open(APP + "/threads/" + uid + ".jsonl")] if os.path.exists(APP + "/threads/" + uid + ".jsonl") else []
def thread(pred): return next((t for t in j["threads"] if pred(t)), None)
def read(p): return open(p, errors="replace").read() if os.path.exists(p) else ""
sys.exit(0 if eval(sys.argv[1]) else 1)
PY
    then echo "  ok    $desc"; else echo "  FAIL  $desc"; FAILS=$((FAILS + 1)); fi
}
