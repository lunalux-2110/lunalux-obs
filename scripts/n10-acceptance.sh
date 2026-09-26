#!/bin/bash
# N-10's machine half: an OBS source's sound is routed over NMOS and plays
# in step with its picture — no SDP pasted anywhere.
#
#   scripts/n10-acceptance.sh
#
# Unattended, on loopback, about two minutes; the one measurement (OBS's
# own recording) is 12 s, well under the project's 45 s cap.
#
# A stand-in for a converter: `pattern sync-test` in the converter's 16 ch /
# 125 us audio shape, its description split in two — `SDI 1` and
# `SDI 1/Audio`, one transport file each, exactly how a converter publishes
# its picture and its sound. Then:
#
#   1. A fresh source (no settings) is on the node as two receivers,
#      `<name>` (video) and `<name>/Audio` (IS-04 format audio), on one
#      device.
#   2. A controller routes SDI 1 to the picture and SDI 1/Audio to the sound
#      over IS-05, each with its own sender's transport file, and IS-05 says
#      each receiver is on its own group.
#   3. The source hears it, aligned by measurement, and in OBS's own
#      recording the sync-test's beeps sit on their flashes: median within
#      one frame, worst within two — OBS-09's bound, now through the split.
#   4. The sound is unrouted and routed on its own; the picture is never
#      reopened.
#   5. N-07: Bench restarts; both receivers come back routed and the source
#      is never told it was unrouted.
#   6. N-08: OBS quits and opens again; both come back routed with no
#      controller action, and the sound starts measured again.
#   7. The operator deletes the source: both receivers go, both routes are
#      forgotten.
#
# Routed over IS-05 directly, as n08-acceptance.sh does, not through
# Bench's Connections page: that page finds nodes by DNS-SD, which finds
# nothing on a loopback-only run — not even this machine's own node. Its
# half (the sound following the picture, paired by name) is Bench's unit
# test `an_obs_sources_sound_follows_its_own_picture_on_a_shared_device`,
# and the page itself is the owner's bench step.
#
# The owner's OBS configuration is held and put back exactly
# (scripts/lib/owner-obs-config.sh).
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
NAME="LunaLuxN10Acceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
KIND="lunalux_2110_source"
SOURCE="Camera N10"
SOUND="Camera N10/Audio"

WORK="$REPO/build/n10-acceptance"
rm -rf "$WORK"
mkdir -p "$WORK/recordings"

PORT=$((42000 + (RANDOM % 1000) * 2))
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))
WIDTH=1280
HEIGHT=720
RATE=60

export LUNALUX_CONFIG="$WORK/config.toml"

PATTERN_PID=""
BENCH_PID=""
OBS_PID=""
FAILURES=0

note() { echo; echo "=== $* ==="; }
check() {
    if [ "$1" -eq 0 ]; then echo "PASS: $2"; else echo "FAIL: $2"; FAILURES=$((FAILURES + 1)); fi
}

stop_obs() {
    [ -n "$OBS_PID" ] || return 0
    kill "$OBS_PID" 2>/dev/null
    for _ in $(seq 1 30); do
        kill -0 "$OBS_PID" 2>/dev/null || break
        sleep 0.5
    done
    kill -9 "$OBS_PID" 2>/dev/null
    OBS_PID=""
}

stop_bench() {
    [ -n "$BENCH_PID" ] || return 0
    kill "$BENCH_PID" 2>/dev/null
    wait "$BENCH_PID" 2>/dev/null
    BENCH_PID=""
}

cleanup() {
    status=$?
    note "cleaning up"
    stop_obs
    stop_bench
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    owner_config_restore
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the run's scene collection and profile"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

obs() { python3 "$REPO/scripts/obs_request.py" "$@"; }

# The node's IS-04 receiver labelled $1, as one line of JSON (empty if none).
receiver_json() {
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/receivers" | python3 -c '
import json, sys
try:
    for receiver in json.load(sys.stdin):
        if receiver.get("label") == sys.argv[1]:
            print(json.dumps(receiver))
            break
except Exception:
    pass
' "$1"
}
receiver_id() { receiver_json "$1" | python3 -c 'import json,sys; t=sys.stdin.read(); print(json.loads(t)["id"] if t.strip() else "")'; }

wait_for_receiver() {
    # $1 seconds, $2 label, $3 "gone" to wait for it to go.
    local patience="$1" label="$2" gone="${3:-}"
    for _ in $(seq 1 $((patience * 2))); do
        local id
        id=$(receiver_id "$label")
        if [ -n "$gone" ]; then [ -z "$id" ] && return 0; else [ -n "$id" ] && return 0; fi
        sleep 0.5
    done
    return 1
}

# What IS-05 says receiver $1 is doing: "on <port>" or "off".
active_of() {
    curl -s --max-time 5 \
        "http://127.0.0.1:$NODE_PORT/x-nmos/connection/v1.1/single/receivers/$1/active" |
        python3 -c '
import json, sys
try:
    active = json.load(sys.stdin)
except Exception:
    print("unreadable"); sys.exit()
leg = (active.get("transport_params") or [{}])[0]
print("on %s" % leg.get("destination_port") if active.get("master_enable") else "off")
'
}
wait_for_active() {
    # $1 seconds, $2 id, $3 the state wanted ("on <port>" or "off").
    for _ in $(seq 1 $(($1 * 2))); do
        [ "$(active_of "$2")" = "$3" ] && return 0
        sleep 0.5
    done
    return 1
}

since_launch() {
    awk '/^--- OBS launch/ { buf = "" } { buf = buf $0 "\n" } END { printf "%s", buf }' "$WORK/obs.log"
}
wait_for_log() {
    # $1 seconds, $2 text, in what OBS logged since its last launch.
    for _ in $(seq 1 $(($1 * 2))); do
        since_launch | grep -qF -- "$2" && return 0
        sleep 0.5
    done
    return 1
}
count_log() { since_launch | grep -cF -- "$1"; }
# From here on, `since_launch` starts at this line (OBS appends to the same
# file, so a line written here lands in order).
mark() { echo "--- OBS launch (mark: $1) ---" >> "$WORK/obs.log"; }
# How many times the source took a route to its picture (not its sound).
picture_routes() {
    echo $(( $(count_log "'$SOURCE': a controller routed ") - $(count_log "'$SOURCE': a controller routed sound") ))
}

# Whether the node still remembers a route for the receiver with IS-04 id $1.
remembered() {
    python3 - "$WORK" "$1" <<'PY'
import json, pathlib, sys
work, receiver_id = pathlib.Path(sys.argv[1]), sys.argv[2]
key = None
for line in (work / "nmos-node-state.txt").read_text().splitlines():
    name, _, value = line.partition("=")
    if value.strip() == receiver_id and name.strip().startswith("receiver:"):
        key = name.strip()[len("receiver:"):]
try:
    memory = json.loads((work / "nmos-node-state.active.json").read_text())
except FileNotFoundError:
    memory = {"receivers": {}}
sys.exit(0 if key in memory.get("receivers", {}) else 1)
PY
}

# A controller's IS-05 activation: `route <receiver id> <sdp file>` routes,
# `route <receiver id> off` unroutes.
route() {
    python3 - "$NODE_PORT" "$1" "$2" <<'PY'
import json, sys, urllib.request
port, receiver_id, what = sys.argv[1:4]
body = {"activation": {"mode": "activate_immediate"}}
if what == "off":
    body["master_enable"] = False
else:
    body.update(master_enable=True,
                transport_file={"type": "application/sdp", "data": open(what).read()})
url = f"http://127.0.0.1:{port}/x-nmos/connection/v1.1/single/receivers/{receiver_id}/staged"
request = urllib.request.Request(url, data=json.dumps(body).encode(), method="PATCH",
                                 headers={"Content-Type": "application/json"})
with urllib.request.urlopen(request, timeout=5) as answer:
    print(f"  IS-05 PATCH {what if what == 'off' else 'on'} -> {answer.status}")
PY
}

start_bench() {
    "$BENCH" --config "$LUNALUX_CONFIG" >> "$WORK/bench.log" 2>&1 &
    BENCH_PID=$!
    for _ in $(seq 1 40); do
        nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null && return 0
        sleep 0.25
    done
    echo "error: this machine's node never came up" >&2
    tail -20 "$WORK/bench.log" >&2
    return 1
}

launch_obs() {
    rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
    echo "--- OBS launch $(date +%T) ---" >> "$WORK/obs.log"
    /Applications/OBS.app/Contents/MacOS/OBS \
        --collection "$NAME" --profile "$NAME" --scene "Program" \
        --disable-updater --disable-shutdown-check >> "$WORK/obs.log" 2>&1 &
    OBS_PID=$!
    for _ in $(seq 1 60); do
        nc -z 127.0.0.1 4455 2>/dev/null && break
        sleep 0.5
    done
    nc -z 127.0.0.1 4455 2>/dev/null || { echo "error: obs-websocket never came up" >&2; return 1; }
    sleep 2
}

record() {
    # $1: seconds. Prints the recording's path. Waits for the muxer to
    # finish (OBS-09: an OBS quit mid-finalise asks, and hangs unattended).
    obs StartRecord > /dev/null || return 1
    sleep "$1"
    local path
    path=$(obs StopRecord | python3 -c 'import json,sys; print(json.load(sys.stdin)["outputPath"])') || return 1
    for _ in $(seq 1 50); do
        obs GetRecordStatus |
            python3 -c 'import json,sys; sys.exit(1 if json.load(sys.stdin)["outputActive"] else 0)' && break
        sleep 0.1
    done
    echo "$path"
}

note "the plugin, Bench and the pattern"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/dev-install.sh first." >&2
    exit 1
fi
if pgrep -x OBS > /dev/null; then
    echo "error: OBS is already running. Quit it first; this run needs its own." >&2
    trap - EXIT
    exit 1
fi
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench -p lunalux-pattern) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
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
text = in_section(text, "network", "interface", '"lo0"')
text = in_section(text, "bench", "port", bench_port)
text = in_section(text, "bench", "results", f'"{results}"')
text = in_section(text, "node", "port", node_port)
text = in_section(text, "node", "interface", '"lo0"')
open(path, "w").write(text)
PY

note "a stand-in converter: sync-test, 16 ch at 125 us, to 127.0.0.1:$PORT, as two files"
"$ENGINE/target/release/lunalux-pattern" sync-test --channels 16 --ptime-us 125 \
    --size "${WIDTH}x${HEIGHT}" --rate "$RATE" --dest "127.0.0.1:$PORT" \
    --overlay off --sdp-out "$WORK/both.sdp" > "$WORK/pattern.log" 2>&1 &
PATTERN_PID=$!
for _ in $(seq 1 40); do [ -s "$WORK/both.sdp" ] && break; sleep 0.25; done
[ -s "$WORK/both.sdp" ] || { echo "error: lunalux-pattern produced no SDP" >&2; exit 1; }
# Split as a converter publishes them: the session lines and one section
# each, the connection line moved into the section.
python3 - "$WORK" <<'PY'
import pathlib, sys
work = pathlib.Path(sys.argv[1])
lines = [l for l in (work / "both.sdp").read_text().replace("\r\n", "\n").split("\n") if l.strip()]
session, sections = [], []
for line in lines:
    if line.startswith("m="):
        sections.append([line])
    elif sections:
        sections[-1].append(line)
    else:
        session.append(line)
connection = [l for l in session if l.startswith("c=")]
session = [l for l in session if not l.startswith("c=")]
for kind, name in (("m=video", "video"), ("m=audio", "audio")):
    section = next(s for s in sections if s[0].startswith(kind))
    if not any(l.startswith("c=") for l in section):
        section = [section[0]] + connection + section[1:]
    (work / f"{name}.sdp").write_text("\r\n".join(session + section) + "\r\n")
PY
grep -E "^m=|^c=|mediaclk|ts-refclk" "$WORK/video.sdp" "$WORK/audio.sdp" | sed 's/^/  /'

note "OBS configuration (backed up, restored on exit)"
owner_config_save || exit 1
owner_output_hold_off
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
config = json.load(open(path))
config.update(server_enabled=True, auth_required=False, server_port=4455)
json.dump(config, open(path, "w"), indent=2)
PY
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

[Output]
Mode=Advanced

[AdvOut]
RecType=Standard
RecFilePath=$WORK/recordings
RecFormat2=mov
RecEncoder=obs_x264
RecAudioEncoder=ffmpeg_pcm_s24le
RecTracks=1
EOF
python3 - "$SCENE_FILE" "$NAME" <<'PY'
import json, sys
path, name = sys.argv[1:3]
json.dump({
    "name": name,
    "current_scene": "Program",
    "current_program_scene": "Program",
    "scene_order": [{"name": "Program"}],
    "sources": [{
        "id": "scene", "versioned_id": "scene", "name": "Program",
        "settings": {"items": [], "id_counter": 0}, "mixers": 0,
    }],
}, open(path, "w"))
PY

start_bench || exit 1

note "1. a fresh source is on the node as two receivers"
launch_obs || exit 1
obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$SOURCE\", \"inputKind\": \"$KIND\", \"inputSettings\": {}}" > /dev/null
wait_for_receiver 10 "$SOURCE" && wait_for_receiver 10 "$SOUND"
check $? "the source is on the node as '$SOURCE' and '$SOUND'"
VIDEO_ID=$(receiver_id "$SOURCE")
AUDIO_ID=$(receiver_id "$SOUND")
python3 - "$(receiver_json "$SOURCE")" "$(receiver_json "$SOUND")" <<'PY'
import json, sys
video, audio = (json.loads(a) for a in sys.argv[1:3])
print(f"  video: {video['format']} {video['caps']['media_types']}")
print(f"  audio: {audio['format']} {audio['caps']['media_types']}")
ok = (video["format"] == "urn:x-nmos:format:video"
      and audio["format"] == "urn:x-nmos:format:audio"
      and audio["caps"]["media_types"] == ["audio/L24", "audio/L16"]
      and video["device_id"] == audio["device_id"])
sys.exit(0 if ok else 1)
PY
check $? "the sound says it is audio in IS-04, takes L24 and L16, and is on the picture's device"
note "2. a controller routes SDI 1 to the picture and SDI 1/Audio to the sound"
route "$VIDEO_ID" "$WORK/video.sdp" && route "$AUDIO_ID" "$WORK/audio.sdp"
check $? "IS-05 accepted both routes"
VIDEO_PORT=$(grep -m1 "^m=video" "$WORK/video.sdp" | awk '{print $2}')
AUDIO_PORT=$(grep -m1 "^m=audio" "$WORK/audio.sdp" | awk '{print $2}')
wait_for_active 5 "$VIDEO_ID" "on $VIDEO_PORT" && wait_for_active 5 "$AUDIO_ID" "on $AUDIO_PORT"
check $? "IS-05: the picture is on port $VIDEO_PORT, the sound on its own port $AUDIO_PORT"

note "3. the source hears it, in step, in OBS's own recording"
wait_for_log 10 "'$SOURCE': a controller routed sound"
check $? "the source took the sound's route"
wait_for_log 10 "'$SOURCE': audio starts, aligned to the picture by measurement"
check $? "and started it aligned to the picture by measurement"
sleep 2
SYNC_FILE=$(record 12)
echo "  recording: $SYNC_FILE"
swift -suppress-warnings "$REPO/scripts/obs09_analyze.swift" sync "$SYNC_FILE" | tee "$WORK/sync.txt"
python3 - "$WORK/sync.txt" "$RATE" <<'PY'
import json, sys
result = json.loads([l for l in open(sys.argv[1]) if l.startswith("{")][-1])
frame_ms = 1000 / int(sys.argv[2])
ok = (result["paired"] >= 8 and abs(result["median_ms"]) <= frame_ms
      and result["worst_ms"] <= 2 * frame_ms)
print(f"  {result['paired']} beeps; median {result['median_ms']:+.1f} ms (bound {frame_ms:.1f}), "
      f"worst {result['worst_ms']:.1f} ms (bound {2 * frame_ms:.1f})")
sys.exit(0 if ok else 1)
PY
check $? "the beeps sit on their flashes: median within one frame, worst two"

note "4. the sound unrouted and routed on its own; the picture untouched"
PICTURES=$(picture_routes)
route "$AUDIO_ID" off
wait_for_log 10 "'$SOURCE': a controller unrouted this source's sound"
check $? "unrouting '$SOUND' reaches the source"
wait_for_log 5 "'$SOURCE': audio session ended"
route "$AUDIO_ID" "$WORK/audio.sdp"
check $? "IS-05 routed the sound on its own"
sleep 3
[ "$(count_log "'$SOURCE': a controller routed sound")" -eq 2 ]
check $? "the source took the sound's route again"
[ "$(picture_routes)" -eq "$PICTURES" ] && ! since_launch | grep -qE "'$SOURCE': a controller unrouted this source$"
check $? "the picture was neither unrouted nor reopened"
[ "$(active_of "$VIDEO_ID")" = "on $VIDEO_PORT" ]
check $? "the picture stayed on"

note "5. N-07: Bench restarts"
mark "Bench restarts"
stop_bench
start_bench || exit 1
wait_for_active 15 "$VIDEO_ID" "on $VIDEO_PORT" && wait_for_active 15 "$AUDIO_ID" "on $AUDIO_PORT"
check $? "both receivers are back on the node, routed where they were"
sleep 3
! since_launch | grep -qE "'$SOURCE': a controller unrouted"
check $? "the source was never told either was unrouted"

note "6. N-08: OBS quits and opens again"
obs SaveSourceScreenshot "{\"sourceName\": \"$SOURCE\", \"imageFormat\": \"png\", \"imageFilePath\": \"$WORK/before-quit.png\"}" > /dev/null 2>&1
stop_obs
wait_for_receiver 10 "$SOURCE" gone && wait_for_receiver 10 "$SOUND" gone
check $? "quitting takes both receivers off the node"
remembered "$VIDEO_ID" && remembered "$AUDIO_ID"
check $? "and the node remembers both routes"
launch_obs || exit 1
wait_for_receiver 15 "$SOURCE" && wait_for_receiver 15 "$SOUND"
[ "$(receiver_id "$SOURCE")" = "$VIDEO_ID" ] && [ "$(receiver_id "$SOUND")" = "$AUDIO_ID" ]
check $? "both are back as the same receivers"
wait_for_active 10 "$VIDEO_ID" "on $VIDEO_PORT" && wait_for_active 10 "$AUDIO_ID" "on $AUDIO_PORT"
check $? "both routed where they were, with no controller action"
wait_for_log 10 "'$SOURCE': audio starts, aligned to the picture by measurement"
check $? "the sound starts again, aligned by measurement"
! since_launch | grep -qE "'$SOURCE': a controller unrouted"
check $? "the source was never told either was unrouted"

note "7. the operator deletes the source"
obs RemoveInput "{\"inputName\": \"$SOURCE\"}" > /dev/null
wait_for_receiver 10 "$SOURCE" gone && wait_for_receiver 10 "$SOUND" gone
check $? "deleting the source takes both receivers off the node"
! remembered "$VIDEO_ID" && ! remembered "$AUDIO_ID"
check $? "and the node has forgotten both routes"

note "what OBS logged"
grep -F "[lunalux] '$SOURCE'" "$WORK/obs.log" | sed 's/^/  /' | tail -40

stop_obs
note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "N-10 ACCEPTANCE PASSED — artifacts in $WORK"
else
    echo "N-10 ACCEPTANCE FAILED ($FAILURES) — artifacts in $WORK"
fi
exit $FAILURES
