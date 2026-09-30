#!/bin/bash
# OBS-18's measurement: Display Capture at 1080p60 for 45 s, standard
# packets against large — the output's CPU and its late packets, through a
# real OBS on loopback.
#
#   LUNALUX_ENGINE=../OBS-18-engine scripts/obs18-large-packets-cpu.sh
#
# Two 45 s runs of the same OBS, the same Display Capture, the same canvas:
# large_packets off, then on (a restart, the way an operator turns it on).
# For each: the OBS process's CPU over the window (ps cputime, which
# includes the capture itself — the same in both, so the difference is the
# output's), and the saved report's "Packets N, late N (worst N ns)".
# Needs Screen Recording permission for OBS. Evidence goes to
# docs/evidence/obs-18-large-packets-<stamp>/summary.md.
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
NAME="LunaLuxObs18"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux OBS-18 Program"
KIND="lunalux_2110_source"
PLAYING="LunaLux OBS-18 Playing"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs18-cpu"
EVIDENCE="$REPO/docs/evidence/obs-18-large-packets-$STAMP"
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
NODE="http://127.0.0.1:$NODE_PORT"

BENCH_PID=""
OBS_PID=""
FAILURES=0

note() { echo; echo "=== $* ==="; }
check() {
    if [ "$1" -eq 0 ]; then echo "PASS: $2"; else echo "FAIL: $2"; FAILURES=$((FAILURES + 1)); fi
}

if pgrep -xq OBS; then
    echo "obs18: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs18: build the plugin first (scripts/build.sh)" >&2; exit 2; }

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
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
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

# Apply JSON $2 as a panel edit (the test hook); if it asks for a report,
# wait for it and keep it as report-$1.txt; if it asks for a tree, keep the
# newest one as tree-$1.txt.
apply() {
    local reports trees path
    reports=$(grep -c "TEST: the report is at" "$OBS_LOG")
    trees=$(grep -c "\[end of panel tree\]" "$OBS_LOG")
    printf '%s' "$2" > "$WORK/apply.tmp" && mv "$WORK/apply.tmp" "$TEST_SETTINGS"
    for _ in $(seq 1 40); do
        if { ! echo "$2" | grep -q test_save_report ||
             [ "$(grep -c "TEST: the report is at" "$OBS_LOG")" -gt "$reports" ]; } &&
           { ! echo "$2" | grep -q test_dump ||
             [ "$(grep -c "\[end of panel tree\]" "$OBS_LOG")" -gt "$trees" ]; }; then
            break
        fi
        sleep 0.25
    done
    if echo "$2" | grep -q test_save_report; then
        path=$(grep "TEST: the report is at" "$OBS_LOG" | tail -1 | sed 's/.*TEST: the report is at //')
        if [ -f "$path" ]; then
            echo "$path" >> "$WORK/reports.list"
            cp "$path" "$WORK/report-$1.txt"
            echo "  $1: Status says"
            sed -n '/^== Panel ==$/,/^$/p' "$WORK/report-$1.txt" | sed '1d;/^$/d;s/^/    | /'
        else
            : > "$WORK/report-$1.txt"
        fi
    fi
    if echo "$2" | grep -q test_dump; then
        python3 - "$OBS_LOG" "$WORK/tree-$1.txt" <<'PY'
import re, sys
log, out = sys.argv[1:3]
text = open(log, errors="replace").read()
trees = re.findall(r"panel is drawn as:\n(.*?)\[end of panel tree\]", text, re.S)
# OBS prefixes every log line with a time; the tree's own indentation is
# after it.
lines = [re.sub(r"^\d\d:\d\d:\d\d\.\d{3}: ", "", l) for l in (trees[-1] if trees else "").splitlines()]
open(out, "w").write("\n".join(lines) + "\n")
PY
    fi
}

# Whether the report's Status block (first lines of its panel) has line $2.
status_has() {
    sed -n '/^== Panel ==$/,/^$/p' "$WORK/report-$1.txt" | grep -qx -- "$2"
}

# Packets to UDP port $1 on lo0 in two seconds; the capture kept as
# tcpdump-$2.txt.
packets_to() {
    tcpdump -i lo0 -nn -q "udp and dst port $1" > "$WORK/tcpdump-$2.txt" 2>/dev/null &
    local pid=$!
    sleep 2
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    # Packets only: tcpdump ends a capture it is stopped in with a blank
    # line.
    grep -c ' UDP, ' "$WORK/tcpdump-$2.txt"
}

sender_id() {
    curl -s --max-time 5 "$NODE/x-nmos/node/v1.3/senders" | python3 -c '
import json, sys
for sender in json.load(sys.stdin):
    if sender.get("label") == sys.argv[1]:
        print(sender["id"]); break
' "$1" 2>/dev/null
}

sender_active() {
    curl -s --max-time 5 "$NODE/x-nmos/connection/v1.1/single/senders/$1/active" |
        python3 -c 'import json,sys; print("yes" if json.load(sys.stdin).get("master_enable") else "no")' \
        2>/dev/null || echo unknown
}

patch_sender() {
    local body="{\"master_enable\":$2,\"activation\":{\"mode\":\"activate_immediate\"}}"
    local status
    status=$(curl -s -o /dev/null -w '%{http_code}' --max-time 5 -X PATCH \
        -H 'Content-Type: application/json' -d "$body" \
        "$NODE/x-nmos/connection/v1.1/single/senders/$1/staged")
    echo "  IS-05 PATCH master_enable=$2 -> $status"
    case "$status" in 2*) return 0;; *) return 1;; esac
}

# Scene item $1 in Program: "<boundsType> <boundsW>x<boundsH> <sourceW>x<sourceH>".
transform_of() {
    obs GetSceneItemTransform "{\"sceneName\": \"Program\", \"sceneItemId\": $1}" |
        python3 -c 'import json,sys; t=json.load(sys.stdin)["sceneItemTransform"]; print("%s %dx%d %dx%d" % (t["boundsType"], t["boundsWidth"], t["boundsHeight"], t["sourceWidth"], t["sourceHeight"]))' \
        2>/dev/null || echo "?"
}

# ------------------------------------------------------------------------

note "0. what is under test"
grep -q 'audio_only' "$ENGINE/crates/lunalux-ffi/include/lunalux.h" || {
    echo "obs18: $ENGINE has no LlSenderConfig::audio_only; point LUNALUX_ENGINE at the engine's OBS-18 branch" >&2
    exit 2
}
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
    "send": True, "video": True, "audio": True, "audio_destination": "",
    "audio_channels": 2, "audio_shape": "2110", "codec": "raw", "bpp": 4.0,
})
json.dump(settings, open(path, "w"), indent=4)
print(f"  output: raw with audio to {destination} on lo0, sending")
PY

rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
rm -f "$PROGRAM_SDP"
LUNALUX_OBS_TEST_SETTINGS="$TEST_SETTINGS" /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$OBS_LOG" 2>&1 &
OBS_PID=$!

# ------------------------------------------------------------------
note "A. Display Capture in the scene"
for _ in $(seq 1 40); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
[ -s "$PROGRAM_SDP" ]
check $? "the output started"
ID=$(obs CreateInput '{"sceneName": "Program", "inputName": "Display", "inputKind": "screen_capture", "inputSettings": {"type": 0}}' 2>&1)
echo "  $ID"
echo "$ID" | grep -q sceneItemId
check $? "Display Capture was created"
sleep 3

cpu_seconds() {
    ps -o cputime= -p "$OBS_PID" | awk -F'[:.]' '{ if (NF==4) print $1*3600+$2*60+$3+$4/100; else print $1*60+$2+$3/100 }'
}

measure() {  # $1 label
    local before after
    sleep 3
    apply "$1-start" '{"test_save_report": true}'
    before=$(cpu_seconds)
    sleep 45
    after=$(cpu_seconds)
    apply "$1" '{"test_save_report": true}'
    local packets late cpu
    packets=$(grep -m1 -oE "^Packets [0-9]+, late [0-9]+ \(worst [0-9]+ ns\)" "$WORK/report-$1.txt")
    cpu=$(python3 -c "print('%.1f' % (($after - $before) / 45.0 * 100))")
    echo "  $1: OBS CPU over 45 s = ${cpu}% of one core; $packets"
    echo "$1|$cpu|$packets" >> "$WORK/results.txt"
}

: > "$WORK/results.txt"
note "B. standard packets, 45 s"
apply B0 '{"large_packets": false}'
sleep 2
measure standard
note "C. large packets, 45 s"
apply C0 '{"large_packets": true}'
sleep 2
grep -q "MAXUDP=8020" "$PROGRAM_SDP"
check $? "large packets are on the wire (MAXUDP=8020)"
measure large

stop_obs
mkdir -p "$EVIDENCE"
cp "$OBS_LOG" "$WORK"/report-*.txt "$EVIDENCE/" 2>/dev/null
{
    echo "# OBS-18 — Display Capture 1080p60, 45 s, standard against large"
    echo
    echo "Machine: $(hostname -s), $(sw_vers -productVersion). Canvas ${WIDTH}x${HEIGHT} @ $RATE, loopback (lo0)."
    echo
    echo "| packets | OBS CPU (% of one core) | sender's counters |"
    echo "|---|---|---|"
    while IFS='|' read -r label cpu packets; do echo "| $label | $cpu | $packets |"; done < "$WORK/results.txt"
} > "$EVIDENCE/summary.md"
cat "$EVIDENCE/summary.md"

note "result"
[ "$FAILURES" -eq 0 ] && echo "OBS-18 measurement: done. Evidence: $EVIDENCE" || echo "OBS-18 measurement: $FAILURES check(s) FAILED."
exit $((FAILURES > 0))
