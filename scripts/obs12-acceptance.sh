#!/bin/bash
# OBS-12's machine half: the panel says which plugin, which engine and which
# Bench — through a real OBS, a real Bench and this branch's plugin, on
# loopback.
#
#   LUNALUX_ENGINE=../lunalux-engine-OBS-12 scripts/obs12-acceptance.sh
#
# Build the plugin against the same engine first (scripts/build.sh
# -DLUNALUX_ENGINE=...): the point is that the two agree. One OBS launch,
# under the project's 45 s cap. The versions are read from `Save report…`
# (the panel's own block, `versions_block` in panel.c, pressed through the
# test hook — the panel is a private source obs-websocket cannot reach).
#
#   A. Bench running: the report's Versions block is three lines — Plugin,
#      Engine, Bench at localhost:<port> — the engine and Bench the same
#      string, that string the one Bench's /api/v1/status reports, and no
#      "differ" line. The load line in OBS's log says the same plugin and
#      engine.
#   B. Bench stopped: the Bench line says "not attached".
#
# The owner's OBS configuration and installed plugin are held and put back
# exactly (scripts/lib/owner-obs-config.sh). The output is left off: nothing
# is sent. Evidence goes to docs/evidence/obs-12-acceptance-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
NAME="LunaLuxObs12"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs12-acceptance"
EVIDENCE="$REPO/docs/evidence/obs-12-acceptance-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
TEST_SETTINGS="$WORK/apply.json"
OBS_LOG="$WORK/obs.log"

BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))

BENCH_PID=""
OBS_PID=""
FAILURES=0

note() { echo; echo "=== $* ==="; }
check() {
    if [ "$1" -eq 0 ]; then echo "PASS: $2"; else echo "FAIL: $2"; FAILURES=$((FAILURES + 1)); fi
}

if pgrep -xq OBS; then
    echo "obs12: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs12: build the plugin first (scripts/build.sh)" >&2; exit 2; }

rm -rf "$WORK"
mkdir -p "$WORK" "$EVIDENCE"
export LUNALUX_CONFIG="$WORK/config.toml"

stop_obs() {
    [ -n "$OBS_PID" ] || return 0
    kill "$OBS_PID" 2>/dev/null
    for _ in $(seq 1 30); do
        kill -0 "$OBS_PID" 2>/dev/null || break
        sleep 0.5
    done
    if kill -0 "$OBS_PID" 2>/dev/null; then
        kill -9 "$OBS_PID" 2>/dev/null
        echo "  (OBS did not quit when asked; killed)"
    fi
    OBS_PID=""
}

cleanup() {
    status=$?
    note "cleaning up"
    stop_obs
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
    owner_config_restore
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    [ -f "$WORK/reports.list" ] && while IFS= read -r made; do rm -f "$made"; done < "$WORK/reports.list"
    rm -rf "$PROFILE_DIR"
    echo "removed the run's scene collection, profile and reports"
    if [ -d "$PLUGIN_BACKUP" ]; then
        rm -rf "$INSTALLED"
        mv "$PLUGIN_BACKUP" "$INSTALLED"
        echo "put back the plugin that was installed"
    elif [ -n "${PLUGIN_SWAPPED:-}" ]; then
        rm -rf "$INSTALLED"
        echo "removed this run's plugin (none was installed before)"
    fi
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

# Press Save report… through the test hook; keep the file as report-$1.txt.
report() {
    local before path
    before=$(grep -c "TEST: the report is at" "$OBS_LOG")
    printf '%s' '{"test_save_report": true}' > "$WORK/apply.tmp" && mv "$WORK/apply.tmp" "$TEST_SETTINGS"
    for _ in $(seq 1 40); do
        [ "$(grep -c "TEST: the report is at" "$OBS_LOG")" -gt "$before" ] && break
        sleep 0.25
    done
    path=$(grep "TEST: the report is at" "$OBS_LOG" | tail -1 | sed 's/.*TEST: the report is at //')
    if [ -f "$path" ]; then
        echo "$path" >> "$WORK/reports.list"
        cp "$path" "$WORK/report-$1.txt"
        echo "  report $1, its Versions block:"
        sed -n '/^== Versions ==$/,/^$/p' "$WORK/report-$1.txt" | sed '1d;$d' | sed 's/^/    | /'
    else
        : > "$WORK/report-$1.txt"
        echo "  report $1: none"
    fi
}

# The value of "$2 " at the start of a line of report $1 — "Engine v0…".
line_of() {
    grep -m1 "^$2 " "$WORK/report-$1.txt" | sed "s/^$2 //"
}

# ------------------------------------------------------------------------

note "0. what is under test"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
echo "  plugin: $BRANCH_PLUGIN ($(git -C "$REPO" describe --tags --always --dirty))"
echo "  engine: $ENGINE ($(git -C "$ENGINE" describe --tags --always --dirty))"

note "1. Bench on loopback"
"$BENCH" --config "$LUNALUX_CONFIG" --check > /dev/null || exit 1
python3 - "$LUNALUX_CONFIG" "$BENCH_PORT" "$NODE_PORT" "$WORK/results" <<'PY'
import re, sys
path, bench_port, node_port, results = sys.argv[1:5]
text = open(path).read()
def in_section(text, section, key, value):
    start = text.index(f"[{section}]")
    end = text.find("\n[", start + 1)
    end = len(text) if end == -1 else end
    body = re.sub(rf"(?m)^{key} = .*$", f"{key} = {value}", text[start:end], count=1)
    return text[:start] + body + text[end:]
text = in_section(text, "bench", "port", bench_port)
text = in_section(text, "bench", "results", f'"{results}"')
text = in_section(text, "node", "port", node_port)
text = in_section(text, "node", "interface", '"lo0"')
open(path, "w").write(text)
PY
"$BENCH" --config "$LUNALUX_CONFIG" > "$WORK/bench.log" 2>&1 &
BENCH_PID=$!
for _ in $(seq 1 40); do nc -z 127.0.0.1 "$BENCH_PORT" 2>/dev/null && break; sleep 0.25; done
BENCH_STATUS=$(curl -s "http://127.0.0.1:$BENCH_PORT/api/v1/status" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["version"])' 2>/dev/null)
[ -n "$BENCH_STATUS" ] || { echo "error: LunaLux never answered /api/v1/status" >&2; exit 1; }
echo "  Bench /api/v1/status says $BENCH_STATUS, on port $BENCH_PORT"
python3 "$REPO/scripts/wire_probe.py" --make-bars "$WORK/bars.png" --size "1280x720" || exit 1

note "2. OBS configuration and plugin (both put back on exit)"
owner_config_save || exit 1
if [ -d "$INSTALLED" ]; then
    mv "$INSTALLED" "$PLUGIN_BACKUP"
    echo "  held the installed plugin aside"
fi
PLUGIN_SWAPPED=1
mkdir -p "$(dirname "$INSTALLED")"
cp -R "$BRANCH_PLUGIN" "$INSTALLED"
mkdir -p "$PROFILE_DIR"
cat > "$PROFILE_DIR/basic.ini" <<EOF
[General]
Name=$NAME

[Video]
BaseCX=1280
BaseCY=720
OutputCX=1280
OutputCY=720
FPSType=0
FPSCommon=60
EOF
python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
    --size "1280x720" --scene-name "Program" \
    --image "$WORK/bars.png" --source-name "Bars" > /dev/null || exit 1
mkdir -p "$PLUGIN_CONFIG_DIR"
python3 - "$OUTPUT_CONFIG" <<'PY'
import json, os, sys
path = sys.argv[1]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({"send": False, "interface": "lo0"})
json.dump(settings, open(path, "w"), indent=4)
print("  output: off (this run sends nothing)")
PY

rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
LUNALUX_OBS_TEST_SETTINGS="$TEST_SETTINGS" /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$OBS_LOG" 2>&1 &
OBS_PID=$!

# ------------------------------------------------------------------ A
note "A. Bench running: three versions, and the engine and Bench agree"
for _ in $(seq 1 60); do grep -q "\[lunalux\] loaded version" "$OBS_LOG" && break; sleep 0.25; done
# Attaching is the node client's own business, in the background.
sleep 1.5
report A
PLUGIN=$(line_of A Plugin)
ENGINE_V=$(line_of A Engine)
BENCH_LINE=$(line_of A Bench)
[ -n "$PLUGIN" ] && [ "$PLUGIN" = "$(git -C "$REPO" describe --tags --always --dirty)" ]
check $? "Plugin is this repo's git describe ($PLUGIN)"
[ -n "$ENGINE_V" ] && [ "$ENGINE_V" = "$BENCH_STATUS" ]
check $? "Engine is the string Bench's /api/v1/status reports ($ENGINE_V)"
[ "$BENCH_LINE" = "$BENCH_STATUS at localhost:$BENCH_PORT" ]
check $? "Bench is that same string, at localhost:$BENCH_PORT"
! grep -q "differ" "$WORK/report-A.txt"
check $? "no mismatch line when they agree"
LOADED=$(grep -m1 "\[lunalux\] loaded version" "$OBS_LOG")
echo "  $LOADED" | sed 's/^ *[0-9:.]* *//; s/^/  /'
case "$LOADED" in
    *"loaded version $PLUGIN, built for OBS "*", engine $ENGINE_V "*) true ;;
    *) false ;;
esac
check $? "the load line in OBS's log names the same plugin and engine"

# ------------------------------------------------------------------ B
note "B. Bench stopped: not attached"
kill "$BENCH_PID" 2>/dev/null
wait "$BENCH_PID" 2>/dev/null
BENCH_PID=""
# The client notices on its next request; its long poll breaks at once.
sleep 3
report B
[ "$(line_of B Bench)" = "not attached (looked at localhost:$BENCH_PORT)" ]
check $? "the Bench line says not attached"
[ "$(line_of B Engine)" = "$ENGINE_V" ]
check $? "the engine line is unchanged"

cp "$WORK"/report-*.txt "$EVIDENCE/" 2>/dev/null
grep "\[lunalux\]" "$OBS_LOG" > "$EVIDENCE/obs-lunalux.log" 2>/dev/null
note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "OBS-12 acceptance: all checks passed. Evidence: $EVIDENCE"
else
    echo "OBS-12 acceptance: $FAILURES check(s) failed. Evidence: $EVIDENCE"
fi
[ "$FAILURES" -eq 0 ]
