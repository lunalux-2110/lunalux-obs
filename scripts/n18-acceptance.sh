#!/bin/bash
# N-18's machine half: the engine hears which plugin build is attached —
# through a real OBS, a real engine and this branch's plugin, on loopback.
#
#   LUNALUX_ENGINE=../worktrees/N-18 scripts/n18-acceptance.sh
#
# Build the plugin against the same engine first (scripts/build.sh
# -DLUNALUX_ENGINE=...). One OBS launch, under the project's 45 s cap.
#
#   A. The engine's /api/v1/engine lists OBS under `attached`, with
#      `version` this repo's git describe (the plugin's own build) and
#      `library` the engine's own version (the plugin linked the same
#      engine, so Machines shows it plain, not red).
#   B. OBS quits: the attachment is gone from `attached`.
#
# The owner's OBS configuration and installed plugin are held and put back
# exactly (scripts/lib/owner-obs-config.sh). The output is left off: nothing
# is sent. Evidence goes to docs/evidence/n-18-acceptance-<stamp>/.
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
NAME="LunaLuxN18"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/n18-acceptance"
EVIDENCE="$REPO/docs/evidence/n-18-acceptance-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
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
    echo "n18: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "n18: build the plugin first (scripts/build.sh)" >&2; exit 2; }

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
    rm -rf "$PROFILE_DIR"
    echo "removed the run's scene collection and profile"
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

# The engine's `attached` entries for OBS, one JSON object per line.
attached_obs() {
    curl -s "http://127.0.0.1:$BENCH_PORT/api/v1/engine" | python3 -c '
import json, sys
for a in json.load(sys.stdin).get("attached", []):
    if a.get("app") == "lunalux-obs":
        print(json.dumps(a))'
}

# ------------------------------------------------------------------------

note "0. what is under test"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
PLUGIN_BUILD="$(git -C "$REPO" describe --tags --always --dirty)"
echo "  plugin: $BRANCH_PLUGIN ($PLUGIN_BUILD)"
echo "  engine: $ENGINE ($(git -C "$ENGINE" describe --tags --always --dirty))"

note "1. the engine on loopback"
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
ENGINE_VERSION=$(curl -s "http://127.0.0.1:$BENCH_PORT/api/v1/engine" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["version"])' 2>/dev/null)
[ -n "$ENGINE_VERSION" ] || { echo "error: the engine never answered /api/v1/engine" >&2; exit 1; }
echo "  /api/v1/engine says version $ENGINE_VERSION, on port $BENCH_PORT"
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
/Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$OBS_LOG" 2>&1 &
OBS_PID=$!

# ------------------------------------------------------------------ A
note "A. OBS attached: the engine says which plugin build"
for _ in $(seq 1 60); do grep -q "\[lunalux\] loaded version" "$OBS_LOG" && break; sleep 0.25; done
# Attaching is the node client's own business, in the background.
for _ in $(seq 1 40); do [ -n "$(attached_obs)" ] && break; sleep 0.25; done
curl -s "http://127.0.0.1:$BENCH_PORT/api/v1/engine" > "$WORK/engine-A.json"
ENTRY=$(attached_obs | head -1)
echo "  attached: $ENTRY"
field() { printf '%s' "$ENTRY" | python3 -c "import json,sys; print(json.load(sys.stdin).get('$1') or '')"; }
[ -n "$ENTRY" ]
check $? "OBS is listed under attached"
[ "$(field version)" = "$PLUGIN_BUILD" ]
check $? "version is this plugin's build ($PLUGIN_BUILD)"
[ "$(field library)" = "$ENGINE_VERSION" ]
check $? "library is the engine it linked, the same as this engine's version ($ENGINE_VERSION)"

# ------------------------------------------------------------------ B
note "B. OBS quits: the attachment goes"
stop_obs
for _ in $(seq 1 20); do [ -z "$(attached_obs)" ] && break; sleep 0.25; done
curl -s "http://127.0.0.1:$BENCH_PORT/api/v1/engine" > "$WORK/engine-B.json"
[ -z "$(attached_obs)" ]
check $? "OBS is no longer listed under attached"

cp "$WORK"/engine-*.json "$EVIDENCE/" 2>/dev/null
grep "\[lunalux\]" "$OBS_LOG" > "$EVIDENCE/obs-lunalux.log" 2>/dev/null
note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "N-18 acceptance: all checks passed. Evidence: $EVIDENCE"
else
    echo "N-18 acceptance: $FAILURES check(s) failed. Evidence: $EVIDENCE"
fi
[ "$FAILURES" -eq 0 ]
