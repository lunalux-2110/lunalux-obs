#!/bin/bash
# OBS-17's machine half: the panels in sections, Send video and Send audio,
# and a source that keeps its box through a change of raster — through a
# real OBS, a real node and this branch's plugin, on loopback.
#
#   LUNALUX_ENGINE=../OBS-17-engine scripts/obs17-acceptance.sh
#
# The engine must carry `LlSenderConfig::audio_only` (engine branch
# task/OBS-17-sections). One OBS launch, inside the project's 45 s cap. The
# panel is read through the plugin's test hook (LUNALUX_OBS_TEST_SETTINGS):
# `test_dump_panel` logs the property tree as the window draws it — every
# group, label and value, and what is hidden — `test_save_report` the
# Status group as text, and `test_restart` presses Restart now.
#
#   A. Sending: Start and Stop on top, then Status, Video, Audio, Stream
#      destination, Debug; no Send box; Status reads output status,
#      format, interface, nothing pending (and no Pending line drawn), the
#      versions in one line.
#   B. A next-start change: Pending is drawn with Restart now under it;
#      pressing it sends the change and says so in Status.
#   C. A restarting change (channels): the restart note is in Status.
#   D. Send video off: the sound alone — the video port silent, the audio
#      port carrying, the description with no picture, the video sender on
#      the node and not active.
#   E. A controller enables the video sender: the picture is back.
#   F. Both off: not started, and the Status says why.
#   H. OBS-18: Large packets. Off by default; on restarts the output to a
#      stream declaring MAXUDP=8020 with large datagrams on the wire, and
#      Status and Details say which size; greyed with the reason at 1500.
#   G. A source's scene item keeps its box when the stream's raster
#      changes; the source's panel is in the same sections.
#
# Screenshots need Screen Recording permission, which an unattended run
# does not have; the property trees in the evidence are what the window
# draws, line for line. The owner's OBS configuration and installed plugin
# are held and put back exactly (scripts/lib/owner-obs-config.sh). Evidence
# goes to docs/evidence/obs-17-acceptance-<stamp>/.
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
NAME="LunaLuxObs17"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux OBS-17 Program"
KIND="lunalux_2110_source"
PLAYING="LunaLux OBS-17 Playing"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs17-acceptance"
EVIDENCE="$REPO/docs/evidence/obs-17-acceptance-$STAMP"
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
    echo "obs17: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs17: build the plugin first (scripts/build.sh)" >&2; exit 2; }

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
    echo "obs17: $ENGINE has no LlSenderConfig::audio_only; point LUNALUX_ENGINE at the engine's OBS-17 branch" >&2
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

# ------------------------------------------------------------------ A
note "A. sending: the sections, and the Status group"
for _ in $(seq 1 40); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
[ -s "$PROGRAM_SDP" ]
check $? "the output started and wrote its description"
sleep 1.5
apply A '{"test_save_report": true, "test_dump_panel": true}'
T="$WORK/tree-A.txt"
python3 - "$T" <<'PY'
import sys
lines = open(sys.argv[1]).read().splitlines()
top = [l for l in lines if not l.startswith(" ")]
want = ["button Start (disabled)", "button Stop", "group Status", "group Video", "group Audio",
        "group Stream destination", "group Debug"]
ok = top == want
if not ok:
    print("  top level:", top)
sys.exit(0 if ok else 1)
PY
check $? "Start and Stop on top, then Status, Video, Audio, Stream destination, Debug"
! grep -q "checkbox Send this machine" "$T" && grep -q "^  checkbox Send video" "$T" &&
    grep -q "^  checkbox Send audio" "$T"
check $? "no Send box; Send video in Video, Send audio in Audio"
grep -q "^  line Output status: " "$T" && grep -q "^  line Output format: " "$T" &&
    grep -q "^  line Output interface: " "$T" && grep -q "^  line Versions: Plugin " "$T" &&
    ! grep -q "^  line Pending" "$T" && ! grep -q "Restart now" "$T"
check $? "Status: output status, format, interface, versions — and no Pending line while nothing is pending"
python3 - "$T" <<'PY'
import sys
lines = open(sys.argv[1]).read().splitlines()
start = lines.index("group Debug")
inside = [l for l in lines[start + 1:] if l.startswith("  ")]
ok = inside and all(l.endswith("(hidden)") for l in inside) \
     and "  button Save report… (hidden)" in inside
sys.exit(0 if ok else 1)
PY
check $? "Debug is collapsed — everything in it hidden, Save report… included"
grep -q '^  line Output interface: lo0 · ' "$T"
check $? "the interface is named as the system spells it (lo0, not Lo0)"
status_has A "Output format — ${WIDTH}×${HEIGHT} @ $RATE · uncompressed (ST 2110-20) · audio 2 ch" &&
    status_has A "Output interface — lo0 · \"$LABEL\" on NMOS" &&
    status_has A "Pending — nothing." &&
    sed -n '/^== Panel ==$/,/^$/p' "$WORK/report-A.txt" | grep -Eq "^Output status — Sending since [0-9:]{8}\.$" &&
    sed -n '/^== Panel ==$/,/^$/p' "$WORK/report-A.txt" | grep -q "^Versions — Plugin .* · built with LunaLux .* · LunaLux here "
check $? "the Status text: sending since when, format, interface, nothing pending, versions"

# ------------------------------------------------------------------ B
note "B. a next-start change: Pending, and Restart now"
apply B "{\"destination\": \"127.0.0.1:$NEW_PORT\", \"test_save_report\": true, \"test_dump_panel\": true}"
status_has B "Pending — restart the output to send destination 127.0.0.1:$NEW_PORT and audio destination 127.0.0.1:$((NEW_PORT + 2))." &&
    grep -q "^  line Pending: " "$WORK/tree-B.txt" && grep -q "^  button Restart now$" "$WORK/tree-B.txt"
check $? "Pending is drawn, with Restart now under it"
apply B2 '{"test_restart": true, "test_save_report": true}'
sleep 1
status_has B2 "Note — Restarted to send what was pending." && status_has B2 "Pending — nothing." &&
    grep -q "m=video $NEW_PORT " "$PROGRAM_SDP"
check $? "Restart now sent the change, and Status says it restarted"

# ------------------------------------------------------------------ C
note "C. a change that restarts: its note is in Status"
apply C '{"audio_channels": 1, "test_save_report": true}'
sleep 1
apply C2 '{"test_save_report": true}'
status_has C2 "Note — Restarted for the Audio channels change." &&
    status_has C2 "Output format — ${WIDTH}×${HEIGHT} @ $RATE · uncompressed (ST 2110-20) · audio 1 ch"
check $? "the restart note is under the status, where the bench looked for it"

# ------------------------------------------------------------------ D
note "D. Send video off: the sound alone"
apply D '{"video": false, "test_save_report": true}'
sleep 1.5
apply D2 '{"test_save_report": true}'
VIDEO_PACKETS=$(packets_to "$NEW_PORT" D-video)
AUDIO_PACKETS=$(packets_to "$((NEW_PORT + 2))" D-audio)
echo "  two seconds on lo0: video port $VIDEO_PACKETS packets, audio port $AUDIO_PACKETS"
[ "$VIDEO_PACKETS" -eq 0 ] && [ "$AUDIO_PACKETS" -gt 500 ]
check $? "nothing to the video port; the sound to the audio port"
! grep -q "^m=video" "$PROGRAM_SDP" && grep -q "^m=audio" "$PROGRAM_SDP" &&
    status_has D2 "Output format — no picture · audio 1 ch" &&
    sed -n '/^== Panel ==$/,/^$/p' "$WORK/report-D2.txt" | grep -Eq "^Output status — Sending since "
check $? "the description has no picture, and Status says: sending, no picture"
VIDEO_ID=$(sender_id "$LABEL — video")
AUDIO_ID=$(sender_id "$LABEL — audio")
echo "  video sender ${VIDEO_ID:-none}: active $(sender_active "${VIDEO_ID:-x}"); audio ${AUDIO_ID:-none}: active $(sender_active "${AUDIO_ID:-x}")"
[ -n "$VIDEO_ID" ] && [ "$(sender_active "$VIDEO_ID")" = "no" ] && [ "$(sender_active "$AUDIO_ID")" = "yes" ]
check $? "the video sender stays on the node, not active; the audio sender is active"

# ------------------------------------------------------------------ E
note "E. a controller enables the video sender: the picture is back"
patch_sender "$VIDEO_ID" true
for _ in $(seq 1 20); do grep -q "^m=video" "$PROGRAM_SDP" 2>/dev/null && break; sleep 0.25; done
sleep 1
VIDEO_PACKETS=$(packets_to "$NEW_PORT" E-video)
echo "  two seconds on lo0: video port $VIDEO_PACKETS packets"
cp "$OUTPUT_CONFIG" "$WORK/output-E.json"
[ "$VIDEO_PACKETS" -gt 1000 ]
check $? "the picture is on the wire again"
python3 -c 'import json,sys; sys.exit(0 if json.load(open(sys.argv[1])).get("video") is True else 1)' \
    "$OUTPUT_CONFIG"
check $? "Send video is ticked in the saved settings"
[ "$(sender_active "$VIDEO_ID")" = "yes" ]
check $? "the video sender is active on the node (it says $(sender_active "$VIDEO_ID"))"

# ------------------------------------------------------------------ F
note "F. both off: nothing to send, and Status says so"
apply F '{"video": false, "audio": false, "test_save_report": true}'
sleep 1
apply F2 '{"test_save_report": true}'
sed -n '/^== Panel ==$/,/^$/p' "$WORK/report-F2.txt" | grep -q "^Output status — Not sending. Nothing to send: Send video and Send audio are both off."
check $? "not started, and the reason is the Status line"
apply F3 '{"video": true, "audio": true, "send": true}'
for _ in $(seq 1 20); do [ -s "$PROGRAM_SDP" ] && grep -q "^m=video" "$PROGRAM_SDP" && break; sleep 0.25; done

# ------------------------------------------------------------------ H
note "H. OBS-18: large packets — off by default, a restart, greyed at 1500"
python3 -c 'import json,sys; sys.exit(1 if json.load(open(sys.argv[1])).get("large_packets") else 0)' \
    "$OUTPUT_CONFIG" && ! grep -q "MAXUDP" "$PROGRAM_SDP"
check $? "off by default: standard packets, no MAXUDP in the description"
apply H '{"test_save_report": true, "test_dump_panel": true}'
grep -q "^  checkbox Large packets (LunaLux receivers only)" "$WORK/tree-H.txt" &&
    ! grep -q "^  checkbox Large packets.*(disabled)" "$WORK/tree-H.txt" &&
    grep -q "Packets: standard, 1208 bytes of payload." "$WORK/report-H.txt"
check $? "the box is in Stream destination and enabled (lo0 is not at 1500); the report says standard, 1208"
apply H2 '{"large_packets": true, "test_save_report": true}'
for _ in $(seq 1 30); do grep -q "MAXUDP" "$PROGRAM_SDP" 2>/dev/null && break; sleep 0.25; done
sleep 1
apply H3 '{"test_save_report": true}'
status_has H3 "Note — Restarted for the Large packets change." &&
    grep -q "a=fmtp:.*MAXUDP=8020" "$PROGRAM_SDP" &&
    grep -q "Packets: large, 8000 bytes of payload" "$WORK/report-H3.txt" &&
    status_has H3 "Output format — ${WIDTH}×${HEIGHT} @ $RATE · uncompressed (ST 2110-20), large packets · audio 1 ch"
check $? "turning it on restarted the output: a new stream declaring MAXUDP=8020, and Status and Details say large"
BIG=$(tcpdump -i lo0 -nn -q -c 400 "udp and dst port $NEW_PORT" 2>/dev/null | awk '{print $NF}' | sort -n | tail -1)
echo "  largest datagram seen on the video port: ${BIG:-none} bytes"
[ "${BIG:-0}" -gt 7000 ]
check $? "the wire carries the large datagrams"
apply H4 '{"large_packets": false, "test_save_report": true}'
for _ in $(seq 1 30); do grep -q "MAXUDP" "$PROGRAM_SDP" 2>/dev/null || break; sleep 0.25; done
sleep 1
! grep -q "MAXUDP" "$PROGRAM_SDP" &&
    grep -q "Packets: standard, 1208 bytes of payload." "$WORK/report-H4.txt"
check $? "turning it off restarts to standard packets again"
# Greyed with the reason when the media interface is at 1500. The setting
# names the interface (a next-start field), so nothing restarts.
MTU1500=""
for candidate in en0 en1 en2 en3 en4 en5; do
    if ifconfig "$candidate" 2>/dev/null | head -1 | grep -q "mtu 1500"; then MTU1500="$candidate"; break; fi
done
if [ -n "$MTU1500" ]; then
    apply H5 "{\"interface\": \"$MTU1500\", \"test_dump_panel\": true}"
    grep -q "^  checkbox Large packets.*(disabled)" "$WORK/tree-H5.txt" &&
        grep -q "network card is set to 1500" "$WORK/tree-H5.txt"
    check $? "at MTU 1500 ($MTU1500) the box is greyed, with the reason"
    apply H6 '{"interface": "lo0"}'
else
    echo "SKIP: no interface at MTU 1500 on this machine to grey the box"
fi

# ------------------------------------------------------------------ G
note "G. a source keeps its box through a change of raster"
SDP_TEXT=$(python3 -c 'import json,sys; print(json.dumps(open(sys.argv[1]).read()))' "$PROGRAM_SDP")
ITEM=$(obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$PLAYING\", \"inputKind\": \"$KIND\", \"inputSettings\": {\"mode\": \"sdp\", \"sdp\": $SDP_TEXT, \"interface\": \"lo0\"}}" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["sceneItemId"])')
sleep 1.5
BEFORE=$(transform_of "$ITEM")
# The same stream at another raster: the output restarted on a smaller
# canvas, and the source handed its new description.
apply G '{"send": false}'
sleep 1
obs SetVideoSettings '{"baseWidth": 960, "baseHeight": 540, "outputWidth": 960,
    "outputHeight": 540, "fpsNumerator": 60, "fpsDenominator": 1}' > /dev/null
apply G2 '{"send": true}'
for _ in $(seq 1 20); do grep -q "width=960" "$PROGRAM_SDP" 2>/dev/null && break; sleep 0.25; done
SDP_TEXT=$(python3 -c 'import json,sys; print(json.dumps(open(sys.argv[1]).read()))' "$PROGRAM_SDP")
obs SetInputSettings "{\"inputName\": \"$PLAYING\", \"inputSettings\": {\"sdp\": $SDP_TEXT}}" > /dev/null
sleep 2
AFTER=$(transform_of "$ITEM")
echo "  item before: $BEFORE; after the raster change: $AFTER"
[ "$AFTER" = "OBS_BOUNDS_SCALE_INNER ${WIDTH}x${HEIGHT} 960x540" ]
check $? "the 960x540 stream scales into the ${WIDTH}x${HEIGHT} box the item was drawn at"
apply G3 "{\"test_dump_source\": \"$PLAYING\"}"
python3 - "$WORK/tree-G3.txt" <<'PY'
import sys
lines = open(sys.argv[1]).read().splitlines()
top = [l for l in lines if not l.startswith(" ")]
want = ["group Status", "group Stream", "group Audio", "group Debug"]
ok = top == want and any(l.startswith("  line Source status: ") for l in lines) \
     and any(l.startswith("  line Versions: Plugin ") for l in lines) \
     and any(l.startswith("  line A change of raster fills") for l in lines)
if not ok:
    print("  top level:", top)
sys.exit(0 if ok else 1)
PY
check $? "the source's panel: Status (with versions), Stream (with the box hint), Audio, Debug"

stop_obs
cp "$OBS_LOG" "$WORK"/report-*.txt "$WORK"/tree-*.txt "$EVIDENCE/" 2>/dev/null

note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "OBS-17 acceptance: all checks passed. Evidence: $EVIDENCE"
else
    echo "OBS-17 acceptance: $FAILURES check(s) FAILED. Evidence: $EVIDENCE"
fi
exit $((FAILURES > 0))
