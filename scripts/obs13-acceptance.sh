#!/bin/bash
# OBS-13's machine half: what this machine's node advertises is what the
# output's wire carries, and a setting changed while sending does what its
# field says — through a real OBS, a real Bench node and this branch's
# plugin, on loopback.
#
#   scripts/obs13-acceptance.sh [--codec-dir DIR]
#
# One OBS launch, under the project's 45 s cap. Settings are changed in the
# running OBS the way the panel changes them, through the plugin's test
# hook (LUNALUX_OBS_TEST_SETTINGS — the panel is a private source that
# obs-websocket cannot reach); after each change the plugin logs what the
# panel says, and this reads it.
#
#   A. Sending uncompressed: the node's video flow is video/raw and its
#      transport file is the running one.
#   B. A next-start field (Destination) changed while sending: nothing
#      restarts, the node still advertises the running destination, and
#      the panel has one pending line naming the new one.
#   C. The 2026-09-26 bench repro: Picture changed to PyroWave while
#      sending. The stream restarts; the node goes to video/pyrowave only
#      as the wire does — sampled at 20 Hz through the change, the node
#      never names one picture while the wire carries another for longer
#      than the node's own propagation (1 s). The pending destination went
#      with the restart, and the panel says so.
#   D. A next-start rate (bits per pixel): pending, no restart.
#   E. The name, which is live: the node renames the sender, nothing
#      restarts, the transport file is untouched.
#   F. Audio switched off in the panel restarts the stream like the
#      Picture does: the sound leaves the wire and its sender the node.
#   G. A transmission a controller started survives a panel edit (the Send
#      box reads unticked through it), and a restart keeps it the
#      controller's.
#
# The owner's OBS configuration and installed plugin are held and put back
# exactly (scripts/lib/owner-obs-config.sh). Evidence goes to
# docs/evidence/obs-13-acceptance-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
CODEC_DIR="${LUNALUX_CODEC_DIR:-$REPO/../lunalux-codec-pyrowave/build}"
while [ $# -gt 0 ]; do
    case "$1" in
        --codec-dir) CODEC_DIR="$2"; shift 2 ;;
        *) echo "obs13: unknown argument $1" >&2; exit 2 ;;
    esac
done
CODEC_DIR="$(cd "$CODEC_DIR" && pwd)" || { echo "obs13: no codec directory" >&2; exit 2; }
export LUNALUX_CODEC_DIR="$CODEC_DIR"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
NAME="LunaLuxObs13"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux OBS-13 Program"
RENAMED="LunaLux OBS-13 Renamed"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs13-acceptance"
EVIDENCE="$REPO/docs/evidence/obs-13-acceptance-$STAMP"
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

# Another OBS would be fought over: one obs-websocket port, one plugin
# install, one config.
if pgrep -xq OBS; then
    echo "obs13: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs13: build the plugin first (scripts/build.sh)" >&2; exit 2; }
[ -f "$CODEC_DIR/lunalux-codec-pyrowave.dylib" ] ||
    { echo "obs13: no PyroWave plugin in $CODEC_DIR" >&2; exit 2; }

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

# ------------------------------------------------------------------------
# What the node and the wire say

# The node's id for the sender labelled $1.
sender_id() {
    curl -s --max-time 5 "$NODE/x-nmos/node/v1.3/senders" | python3 -c '
import json, sys
for sender in json.load(sys.stdin):
    if sender.get("label") == sys.argv[1]:
        print(sender["id"]); break
' "$1" 2>/dev/null
}

# The media type of the flow behind sender $1.
flow_type() {
    python3 - "$NODE" "$1" <<'PY'
import json, sys, urllib.request
node, sender_id = sys.argv[1:3]
get = lambda path: json.load(urllib.request.urlopen(node + path, timeout=5))
try:
    sender = next(s for s in get("/x-nmos/node/v1.3/senders") if s["id"] == sender_id)
    flow = next(f for f in get("/x-nmos/node/v1.3/flows") if f["id"] == sender["flow_id"])
    print(flow.get("media_type", "none"))
except Exception:
    print("none")
PY
}

# The transport file the node hands a controller for sender $1.
transport_file() {
    curl -s --max-time 5 "$NODE/x-nmos/connection/v1.1/single/senders/$1/transportfile"
}

# Whether the node believes sender $1 is on the wire.
sender_active() {
    curl -s --max-time 5 "$NODE/x-nmos/connection/v1.1/single/senders/$1/active" |
        python3 -c 'import json,sys; print("yes" if json.load(sys.stdin).get("master_enable") else "no")' \
        2>/dev/null || echo unknown
}

# A controller's IS-05 PATCH on sender $1: $2 true or false.
patch_sender() {
    local body="{\"master_enable\":$2,\"activation\":{\"mode\":\"activate_immediate\"}}"
    local status
    status=$(curl -s -o /dev/null -w '%{http_code}' --max-time 5 -X PATCH \
        -H 'Content-Type: application/json' -d "$body" \
        "$NODE/x-nmos/connection/v1.1/single/senders/$1/staged")
    echo "  IS-05 PATCH master_enable=$2 -> $status"
    case "$status" in 2*) return 0;; *) return 1;; esac
}

# The panel as the plugin last logged it (the test hook logs it after
# every change), timestamps stripped.
panel() {
    python3 - "$OBS_LOG" <<'PY'
import re, sys
text = open(sys.argv[1], errors="replace").read()
start = text.rfind("TEST: the panel says:")
end = text.find("[end of panel]", start)
if start < 0 or end < 0:
    sys.exit(1)
body = text[start + len("TEST: the panel says:"):end]
for line in body.strip("\n").splitlines():
    print(re.sub(r"^\d\d:\d\d:\d\d\.\d{3}: ", "", line))
PY
}

# Apply JSON $2 as a panel edit, wait for the plugin to log the panel, and
# keep it as panel-$1.txt.
apply() {
    local before
    before=$(grep -c "end of panel" "$OBS_LOG")
    printf '%s' "$2" > "$WORK/apply.tmp" && mv "$WORK/apply.tmp" "$TEST_SETTINGS"
    for _ in $(seq 1 40); do
        [ "$(grep -c "end of panel" "$OBS_LOG")" -gt "$before" ] && break
        sleep 0.25
    done
    panel > "$WORK/panel-$1.txt"
    echo "  applied $2; the panel's first lines:"
    head -4 "$WORK/panel-$1.txt" | sed 's/^/    | /'
    grep "Restarted\|went with it" "$WORK/panel-$1.txt" | sed 's/^/    | /'
}

restarts() { grep -c "restarting the transmission" "$OBS_LOG"; }
endings() { grep -c "\[lunalux\] transmission ended" "$OBS_LOG"; }

wait_for_program_sdp() {
    for _ in $(seq 1 40); do
        [ -s "$PROGRAM_SDP" ] && return 0
        sleep 0.25
    done
    return 1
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
note "A. sending uncompressed"
wait_for_program_sdp
check $? "the output started and wrote its description"
for _ in $(seq 1 20); do
    VIDEO_ID=$(sender_id "$LABEL — video")
    [ -n "$VIDEO_ID" ] && break
    sleep 0.25
done
AUDIO_ID=$(sender_id "$LABEL — audio")
sleep 1
echo "  video sender $VIDEO_ID, audio sender $AUDIO_ID"
[ "$(flow_type "$VIDEO_ID")" = "video/raw" ] && transport_file "$VIDEO_ID" | grep -q "raw/90000" &&
    transport_file "$VIDEO_ID" | grep -q "m=video $OUT_PORT "
check $? "the node advertises the running picture: video/raw, to port $OUT_PORT"

# ------------------------------------------------------------------ B
note "B. a next-start field while sending: Destination"
R0=$(restarts)
apply B "{\"destination\": \"127.0.0.1:$NEW_PORT\"}"
sleep 1.5
[ "$(restarts)" -eq "$R0" ]
check $? "a Destination change does not restart the stream"
grep -q "m=video $OUT_PORT " "$PROGRAM_SDP" && transport_file "$VIDEO_ID" | grep -q "m=video $OUT_PORT "
check $? "the wire and the node both still carry port $OUT_PORT"
grep -qx "Pending — restart the output to send destination 127.0.0.1:$NEW_PORT and audio destination 127.0.0.1:$((NEW_PORT + 2))." \
    "$WORK/panel-B.txt"
check $? "the panel has one pending line naming the new destination"

# ------------------------------------------------------------------ C
note "C. the bench repro: Picture to PyroWave while sending"
# Sampled at 20 Hz from before the change to after it: what program.sdp
# (the wire) says, and what the node's video flow says.
python3 - "$NODE" "$VIDEO_ID" "$PROGRAM_SDP" 6 > "$WORK/samples.txt" <<'PY' &
import json, os, sys, time, urllib.request
node, sender_id, sdp_path, seconds = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
get = lambda path: json.load(urllib.request.urlopen(node + path, timeout=2))
def wire():
    try:
        text = open(sdp_path).read()
    except OSError:
        return "stopped"
    return "pyrowave" if "pyrowave/90000" in text else "raw" if "raw/90000" in text else "?"
end = time.time() + seconds
while time.time() < end:
    before = wire()
    try:
        sender = next(s for s in get("/x-nmos/node/v1.3/senders") if s["id"] == sender_id)
        flow = next(f for f in get("/x-nmos/node/v1.3/flows") if f["id"] == sender["flow_id"])
        advertised = flow.get("media_type", "?").split("/")[-1]
    except Exception:
        advertised = "?"
    after = wire()
    print(f"{time.time():.3f} {before} {advertised} {after}", flush=True)
    time.sleep(0.05)
PY
SAMPLER=$!
sleep 1
R0=$(restarts)
apply C '{"codec": "pyrowave"}'
wait $SAMPLER
[ "$(restarts)" -eq $((R0 + 1)) ] && grep -q "restarting the transmission to send the new Picture" "$OBS_LOG"
check $? "a Picture change restarts the stream, once, and the log says why"
grep -q "pyrowave/90000" "$PROGRAM_SDP" && grep -q "m=video $NEW_PORT " "$PROGRAM_SDP"
check $? "the wire carries PyroWave, to the destination that was pending"
sleep 1
[ "$(flow_type "$VIDEO_ID")" = "video/pyrowave" ] && transport_file "$VIDEO_ID" | grep -q "pyrowave/90000" &&
    transport_file "$VIDEO_ID" | grep -q "m=video $NEW_PORT "
check $? "the node advertises what the wire carries: video/pyrowave, to port $NEW_PORT"
python3 - "$WORK/samples.txt" <<'PY'
import sys
rows = [l.split() for l in open(sys.argv[1]) if l.strip()]
worst, since = 0.0, None
for t, before, advertised, after in rows:
    t = float(t)
    # A disagreement only counts while the wire held still across the read.
    wrong = before == after and before in ("raw", "pyrowave") and advertised != before
    if wrong and since is None:
        since = t
    if not wrong and since is not None:
        worst, since = max(worst, t - since), None
if since is not None:
    worst = max(worst, float(rows[-1][0]) - since)
seen = sorted({(r[1], r[2]) for r in rows})
print(f"  {len(rows)} samples (wire, node): {seen}")
print(f"  longest the node named a picture the wire was not carrying: {worst:.2f} s")
sys.exit(0 if rows and worst < 1.0 and any(r[1] == "raw" for r in rows)
         and any(r[1] == "pyrowave" for r in rows) else 1)
PY
check $? "through the change, the node never named a picture the wire was not carrying (beyond 1 s of propagation)"
grep -q "Picture: pyrowave" "$WORK/panel-C.txt" &&
    grep -qx "Restarted for the Picture change." "$WORK/panel-C.txt" &&
    grep -qx "Destination and Audio destination went with it." "$WORK/panel-C.txt" &&
    grep -qx "Pending — nothing." "$WORK/panel-C.txt"
check $? "the panel says what the wire carries now, why it restarted, and nothing is pending"

# ------------------------------------------------------------------ D
note "D. a next-start rate: bits per pixel"
R0=$(restarts)
apply D '{"bpp": 2.0}'
[ "$(restarts)" -eq "$R0" ] &&
    grep -qx "Pending — restart the output to send 2.0 bits per pixel." "$WORK/panel-D.txt"
check $? "a rate change does not restart the stream, and is pending"

# ------------------------------------------------------------------ E
note "E. the name, which is live"
R0=$(restarts)
BEFORE=$(transport_file "$VIDEO_ID")
apply E "{\"label\": \"$RENAMED\"}"
sleep 1.5
[ "$(restarts)" -eq "$R0" ] && [ "$(sender_id "$RENAMED — video")" = "$VIDEO_ID" ] &&
    [ "$(transport_file "$VIDEO_ID")" = "$BEFORE" ]
check $? "renaming renames the same sender at once, with nothing restarted"

# ------------------------------------------------------------------ F
note "F. Audio off in the panel restarts the stream, like the Picture"
R0=$(restarts)
apply F '{"audio": false}'
sleep 1.5
# OBS-16: the audio sender stays on the node, not active, so a controller
# can switch the sound on again (this check still expected O-04's removal).
AUDIO_ID=$(sender_id "$RENAMED — audio")
[ "$(restarts)" -eq $((R0 + 1)) ] && ! grep -q "m=audio" "$PROGRAM_SDP" &&
    [ -n "$AUDIO_ID" ] && [ "$(sender_active "$AUDIO_ID")" = "no" ] &&
    grep -q "Audio: off" "$WORK/panel-F.txt"
check $? "the sound leaves the wire in one restart; its sender stays on the node, not active"

# ------------------------------------------------------------------ G
note "G. a controller's transmission survives a panel edit"
apply G1 '{"send": false}'
sleep 1
[ ! -f "$PROGRAM_SDP" ] && [ "$(sender_active "$VIDEO_ID")" = "no" ]
check $? "unticking Send stops the output"
E0=$(endings)
patch_sender "$VIDEO_ID" true
wait_for_program_sdp
check $? "a controller starts it"
apply G2 "{\"destination\": \"127.0.0.1:$OUT_PORT\"}"
sleep 1
[ "$(endings)" -eq "$E0" ] && [ -f "$PROGRAM_SDP" ] &&
    grep -q "^Pending — restart the output" "$WORK/panel-G2.txt"
check $? "a panel edit with Send unticked leaves the controller's transmission running, pending"
apply G3 '{"codec": "raw"}'
sleep 1.5
grep -q "raw/90000" "$PROGRAM_SDP" && grep -q "m=video $OUT_PORT " "$PROGRAM_SDP" &&
    grep -q "Started by a controller." "$WORK/panel-G3.txt" && [ "$(sender_active "$VIDEO_ID")" = "yes" ]
check $? "a restart keeps it the controller's, and sends what was pending"

stop_obs
cp "$OBS_LOG" "$WORK"/panel-*.txt "$WORK/samples.txt" "$EVIDENCE/" 2>/dev/null
grep "\[lunalux\]" "$OBS_LOG" | grep -E "restarting|TEST: applying|a controller" | sed 's/^/  /'

note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "OBS-13 acceptance: all checks passed. Evidence: $EVIDENCE"
else
    echo "OBS-13 acceptance: $FAILURES check(s) FAILED. Evidence: $EVIDENCE"
fi
exit $((FAILURES > 0))
