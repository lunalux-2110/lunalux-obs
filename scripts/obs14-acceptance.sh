#!/bin/bash
# OBS-14's machine half: the output panel's Status group, as `Save report…`
# writes them, and a LunaLux source that has a size before its stream
# arrives — through a real OBS, a real node and this branch's plugin, on
# loopback.
#
#   scripts/obs14-acceptance.sh
#
# One OBS launch, under the project's 45 s cap. The report is saved through
# the plugin's test hook (LUNALUX_OBS_TEST_SETTINGS with
# "test_save_report": true — the panel is a private source that
# obs-websocket cannot reach); the sources are made and measured over
# obs-websocket, the way the "+" button makes one.
#
#   A. Sending: the report exists, and its panel opens with the Status
#      group — Output status (sending, since when), Output format, Output
#      interface, Pending, Versions (OBS-17's labels) — then Details;
#      it carries the versions, the description on the wire and the
#      plugin's own log lines.
#   B. A next-start change while sending: the Pending line names it.
#   C. A fresh source, nothing routed, is the canvas's size — not 0×0 —
#      so it can be placed in a scene. A source playing the output's own
#      stream is the stream's size.
#   D. Stopped: the Status line says since when, nothing is pending, and
#      the report says there is no description. The source whose stream
#      went keeps its size.
#   E. The canvas changes: the fresh source follows it; the one that
#      received keeps the size its stream gave it — remembered per source,
#      and written into the scene collection when OBS quits.
#
# The owner's OBS configuration and installed plugin are held and put back
# exactly (scripts/lib/owner-obs-config.sh). Evidence goes to
# docs/evidence/obs-14-acceptance-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
NAME="LunaLuxObs14"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux OBS-14 Program"
KIND="lunalux_2110_source"
FRESH="LunaLux OBS-14 Fresh"
PLAYING="LunaLux OBS-14 Playing"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs14-acceptance"
EVIDENCE="$REPO/docs/evidence/obs-14-acceptance-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
TEST_SETTINGS="$WORK/apply.json"
OBS_LOG="$WORK/obs.log"

WIDTH=1280
HEIGHT=720
RATE=60
BASE=$((44000 + (RANDOM % 500) * 8))
OUT_PORT=$BASE
NEW_PORT=$((BASE + 4))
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
    echo "obs14: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs14: build the plugin first (scripts/build.sh)" >&2; exit 2; }

rm -rf "$WORK"
mkdir -p "$WORK" "$EVIDENCE"
export LUNALUX_CONFIG="$WORK/config.toml"

# A clean quit: SIGTERM, which OBS answers by closing its main window —
# the same path as Cmd-Q, and the one that saves the scene collection.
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
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    # Only the reports this run wrote: any others are the owner's.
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

obs() {
    python3 "$REPO/scripts/obs_request.py" "$@"
}

# Apply JSON $2 as a panel edit that also presses Save report…; wait for the
# plugin to say where the report is, and keep it as report-$1.txt.
report() {
    local before path
    before=$(grep -c "TEST: the report is at" "$OBS_LOG")
    printf '%s' "$2" > "$WORK/apply.tmp" && mv "$WORK/apply.tmp" "$TEST_SETTINGS"
    for _ in $(seq 1 40); do
        [ "$(grep -c "TEST: the report is at" "$OBS_LOG")" -gt "$before" ] && break
        sleep 0.25
    done
    path=$(grep "TEST: the report is at" "$OBS_LOG" | tail -1 | sed 's/.*TEST: the report is at //')
    if [ -f "$path" ]; then
        echo "$path" >> "$WORK/reports.list"
        cp "$path" "$WORK/report-$1.txt"
        echo "  $2 -> $(basename "$path"); its Status group:"
        sed -n '/^== Panel ==$/,/^$/p' "$WORK/report-$1.txt" | grep -E "^(Output status|Output format|Output interface|Pending|Versions) — " |
            sed 's/^/    | /'
    else
        : > "$WORK/report-$1.txt"
        echo "  $2 -> no report"
    fi
}

# The Status group, in order, as the first lines of the report's panel.
four_lines() {
    python3 - "$WORK/report-$1.txt" <<'PY'
import sys
text = open(sys.argv[1]).read()
start = text.find("== Panel ==\n")
if start < 0:
    sys.exit(1)
lines = text[start + len("== Panel ==\n"):].splitlines()
labels = [l.split(" — ", 1)[0] for l in lines[:4]]
ok = labels == ["Output status", "Output format", "Output interface", "Pending"]
sys.exit(0 if ok and lines[4].startswith("Versions — Plugin ") else 1)
PY
}

# The size OBS gives scene item $1 in Program: "<width>x<height>".
size_of() {
    obs GetSceneItemTransform "{\"sceneName\": \"Program\", \"sceneItemId\": $1}" |
        python3 -c 'import json,sys; t=json.load(sys.stdin)["sceneItemTransform"]; print("%dx%d" % (t["sourceWidth"], t["sourceHeight"]))' \
        2>/dev/null || echo "?"
}

# ------------------------------------------------------------------------

note "0. what is under test"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
echo "  plugin: $BRANCH_PLUGIN ($(git -C "$REPO" rev-parse --short HEAD))"
echo "  engine: $ENGINE ($(git -C "$ENGINE" rev-parse --short HEAD))"
echo "  machine: $(hostname -s), $(sw_vers -productVersion); canvas ${WIDTH}x${HEIGHT} @ $RATE"

note "1. a node on loopback, and a picture with sound"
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
for _ in $(seq 1 40); do nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null && break; sleep 0.25; done
nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null || { echo "error: the node never came up" >&2; exit 1; }
python3 "$REPO/scripts/wire_probe.py" --make-bars "$WORK/bars.png" --size "${WIDTH}x${HEIGHT}" || exit 1
python3 "$REPO/scripts/wire_probe.py" --make-tone "$WORK/tone.wav" --seconds 60 || exit 1

note "2. OBS configuration and plugin (both put back on exit)"
owner_config_save || exit 1
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
config = json.load(open(path))
config.update(server_enabled=True, auth_required=False, server_port=4455)
json.dump(config, open(path, "w"), indent=2)
PY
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
BaseCX=$WIDTH
BaseCY=$HEIGHT
OutputCX=$WIDTH
OutputCY=$HEIGHT
FPSType=0
FPSCommon=$RATE

[Audio]
SampleRate=48000
ChannelSetup=Stereo
EOF
python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
    --size "${WIDTH}x${HEIGHT}" --scene-name "Program" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --source-name "Bars" > /dev/null || exit 1
mkdir -p "$PLUGIN_CONFIG_DIR"
python3 - "$OUTPUT_CONFIG" "127.0.0.1:$OUT_PORT" "$LABEL" <<'PY'
import json, os, sys
path, destination, label = sys.argv[1:4]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": destination, "interface": "lo0", "label": label,
    "send": True, "audio": True, "audio_destination": "",
    "audio_channels": 2, "audio_shape": "2110", "codec": "raw", "bpp": 4.0,
})
json.dump(settings, open(path, "w"), indent=4)
print(f"  output: raw to {destination} on lo0, sending")
PY

rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
rm -f "$PROGRAM_SDP"
LUNALUX_OBS_TEST_SETTINGS="$TEST_SETTINGS" /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$OBS_LOG" 2>&1 &
OBS_PID=$!

# ------------------------------------------------------------------ A
note "A. sending: Save report… and its Status group"
for _ in $(seq 1 40); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
[ -s "$PROGRAM_SDP" ]
check $? "the output started and wrote its description"
# The node needs a moment to take the output's registration.
sleep 1.5
report A '{"test_save_report": true}'
R="$WORK/report-A.txt"
[ -s "$R" ] && grep -q "^== Versions ==$" "$R" && grep -q "^Plugin " "$R" && grep -q "^OBS: " "$R"
check $? "Save report… wrote a file, with the versions"
four_lines A
check $? "the panel opens with Status — output status, format, interface, pending, versions — then Details"
grep -Eqx "Output status — Sending since [0-9]{2}:[0-9]{2}:[0-9]{2}\." "$R" &&
    grep -qx "Output format — ${WIDTH}×${HEIGHT} @ $RATE · uncompressed (ST 2110-20) · audio 2 ch" "$R" &&
    grep -qx "Output interface — lo0 · \"$LABEL\" on NMOS" "$R" &&
    grep -qx "Pending — nothing." "$R"
check $? "sending since when; format; interface, with its NMOS name; nothing pending"
grep -q "^Frames sent [0-9]*, dropped for want of a buffer" "$R" && grep -q "^Sending ${WIDTH}x${HEIGHT}" "$R"
check $? "Details keeps the words: the transmission in full and its counters"
python3 - "$R" "$OUT_PORT" <<'PY'
import sys
text, port = open(sys.argv[1]).read(), sys.argv[2]
sdp = text.split("== Stream description ==\n", 1)[1].split("\n== ", 1)[0]
log = text.split("== Plugin log, last lines ==\n", 1)[1]
ok = f"m=video {port} " in sdp and "[lunalux] sending" in log and "[lunalux] loaded version" in log
sys.exit(0 if ok else 1)
PY
check $? "the report carries the description on the wire and the plugin's own log lines"

# ------------------------------------------------------------------ B
note "B. a next-start change while sending: the Pending line"
report B "{\"destination\": \"127.0.0.1:$NEW_PORT\", \"test_save_report\": true}"
grep -qx "Pending — restart the output to send destination 127.0.0.1:$NEW_PORT and audio destination 127.0.0.1:$((NEW_PORT + 2))." \
    "$WORK/report-B.txt" && grep -Eqx "Output status — Sending since [0-9:]{8}\." "$WORK/report-B.txt"
check $? "still sending, and Pending names the new destination"

# ------------------------------------------------------------------ C
note "C. a source has a size before its stream arrives"
ITEM_FRESH=$(obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$FRESH\", \"inputKind\": \"$KIND\", \"inputSettings\": {}}" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["sceneItemId"])')
SDP_TEXT=$(python3 -c 'import json,sys; print(json.dumps(open(sys.argv[1]).read()))' "$PROGRAM_SDP")
ITEM_PLAYING=$(obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$PLAYING\", \"inputKind\": \"$KIND\", \"inputSettings\": {\"mode\": \"sdp\", \"sdp\": $SDP_TEXT, \"interface\": \"lo0\"}}" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["sceneItemId"])')
sleep 1.5
FRESH_SIZE=$(size_of "$ITEM_FRESH")
PLAYING_SIZE=$(size_of "$ITEM_PLAYING")
echo "  fresh source: $FRESH_SIZE; source playing the output's stream: $PLAYING_SIZE"
[ "$FRESH_SIZE" = "${WIDTH}x${HEIGHT}" ]
check $? "a fresh source with nothing routed is the canvas's size, so it can be placed"
[ "$PLAYING_SIZE" = "${WIDTH}x${HEIGHT}" ] &&
    grep -q "'$PLAYING': receiving ${WIDTH}x${HEIGHT}" "$OBS_LOG"
check $? "a source playing a stream is the stream's size"

# ------------------------------------------------------------------ D
note "D. stopped: since when, nothing pending, and the source keeps its size"
report D "{\"send\": false, \"destination\": \"127.0.0.1:$OUT_PORT\", \"test_save_report\": true}"
R="$WORK/report-D.txt"
grep -Eqx "Output status — Not sending since [0-9]{2}:[0-9]{2}:[0-9]{2}\." "$R" && grep -qx "Pending — nothing." "$R" &&
    grep -qx "Output interface — lo0 · \"$LABEL\" on NMOS" "$R" &&
    grep -qx "(none — nothing is being sent or received)" "$R" && [ ! -f "$PROGRAM_SDP" ]
check $? "not sending since when; the interface the next start sends on; no description"
sleep 3
grep -q "'$PLAYING': no frames for" "$OBS_LOG" && [ "$(size_of "$ITEM_PLAYING")" = "${WIDTH}x${HEIGHT}" ]
check $? "the source whose stream went is blank, and keeps its size rather than going to 0×0"

# ------------------------------------------------------------------ E
note "E. a new canvas: the fresh source follows it, the other remembers its stream"
obs SetVideoSettings '{"baseWidth": 960, "baseHeight": 540, "outputWidth": 960,
    "outputHeight": 540, "fpsNumerator": 60, "fpsDenominator": 1}' > /dev/null
sleep 1
FRESH_SIZE=$(size_of "$ITEM_FRESH")
PLAYING_SIZE=$(size_of "$ITEM_PLAYING")
echo "  canvas 960x540 — fresh source: $FRESH_SIZE; the one that received: $PLAYING_SIZE"
[ "$FRESH_SIZE" = "960x540" ] && [ "$PLAYING_SIZE" = "${WIDTH}x${HEIGHT}" ]
check $? "the fresh source is the new canvas's size; the one that received keeps its stream's"

stop_obs
python3 - "$SCENE_FILE" "$PLAYING" "$FRESH" "$WIDTH" "$HEIGHT" <<'PY'
import json, sys
path, playing, fresh, width, height = sys.argv[1:6]
sources = {s["name"]: s.get("settings", {}) for s in json.load(open(path))["sources"]}
p, f = sources.get(playing, {}), sources.get(fresh, {})
print(f"  saved: {playing} {p.get('last_width')}x{p.get('last_height')}, "
      f"{fresh} {f.get('last_width')}x{f.get('last_height')}")
sys.exit(0 if p.get("last_width") == int(width) and p.get("last_height") == int(height)
         and "last_width" not in f else 1)
PY
check $? "the size a stream gave a source is written into the scene collection; a fresh one has none"

cp "$OBS_LOG" "$WORK"/report-*.txt "$EVIDENCE/" 2>/dev/null

note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "OBS-14 acceptance: all checks passed. Evidence: $EVIDENCE"
else
    echo "OBS-14 acceptance: $FAILURES check(s) FAILED. Evidence: $EVIDENCE"
fi
exit $((FAILURES > 0))
