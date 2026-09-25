#!/bin/bash
# OBS-09's machine half: a LunaLux source hears its stream's audio, and what
# OBS *records* has the sound unbroken and in step with the picture.
#
#   scripts/obs09-acceptance.sh
#
# One OBS launch, under the project's 45 s cap, in two phases:
#
#   A. `pattern bars --with-tone --tone-embed` — a 1 kHz tone in the
#      converter's native 16 ch / 125 µs shape. OBS's audio mixer must show
#      the source's level (obs-websocket's meters, the numbers the mixer
#      draws), and eight seconds of OBS's own recording must hold the tone
#      with no gap and no splice.
#   B. `pattern sync-test`, same 16 ch / 125 µs shape: a circle lights on the
#      frame its beep starts. In OBS's recording the MEDIAN beep must be
#      within ONE FRAME of its flash (16.7 ms at 60 fps), and the WORST within
#      TWO. A frame is the unit OBS presents video in, so no recording can
#      place a flash more finely than that; and OBS's render tick shows a
#      stream frame one tick late whenever the stream's frames land near the
#      tick's own phase (newest-wins counts them), which moves some flashes a
#      whole frame while the audio, laid down contiguously after its first
#      block, does not move. The first run measured −8.9 ms (sound early),
#      worst −25.5 — inside EBU R37's broadcast tolerance (sound at most
#      40 ms early) and under ITU-R BT.1359's 45 ms detectability.
#
# The recording is QuickTime with 24-bit PCM audio, set in this run's own
# profile: AAC's priming delay and ringing would blur the millisecond this
# is looking for. `obs09_analyze.swift` reads it with AVFoundation.
#
# Everything is loopback, and the owner's OBS configuration is held and put
# back exactly (scripts/lib/owner-obs-config.sh). The source runs in SDP
# mode, so nothing is registered on this machine's NMOS node.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
IFACE=lo0

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
NAME="LunaLuxObs09"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
SOURCE_NAME="LunaLux Audio"

WORK="$REPO/build/obs09-acceptance"
rm -rf "$WORK"
mkdir -p "$WORK/recordings"

WIDTH=1280
HEIGHT=720
RATE=60
PORT_A=$((42000 + (RANDOM % 1000) * 2))
PORT_B=$((PORT_A + 8))

export LUNALUX_CONFIG=/tmp/lunalux-acceptance-deliberately-absent.toml

PATTERN_PID=""
OBS_PID=""
FAILURES=0

note() { echo; echo "=== $* ==="; }
check() {
    if [ "$1" -eq 0 ]; then echo "PASS: $2"; else echo "FAIL: $2"; FAILURES=$((FAILURES + 1)); fi
}

cleanup() {
    status=$?
    note "cleaning up"
    if [ -n "$OBS_PID" ]; then
        kill "$OBS_PID" 2>/dev/null
        for _ in $(seq 1 20); do
            kill -0 "$OBS_PID" 2>/dev/null || break
            sleep 0.5
        done
        kill -9 "$OBS_PID" 2>/dev/null
    fi
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    owner_config_restore
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the run's scene collection and profile"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

start_pattern() {
    # $1: log/SDP name, $2: port, rest: the pattern's own arguments.
    local name=$1 port=$2
    shift 2
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    "$ENGINE/target/release/lunalux-pattern" "$@" \
        --size "${WIDTH}x${HEIGHT}" --rate "$RATE" --dest "127.0.0.1:$port" \
        --overlay off --sdp-out "$WORK/$name.sdp" > "$WORK/$name-pattern.log" 2>&1 &
    PATTERN_PID=$!
    for _ in $(seq 1 40); do
        [ -s "$WORK/$name.sdp" ] && return 0
        sleep 0.25
    done
    echo "error: lunalux-pattern produced no SDP for $name" >&2
    tail -20 "$WORK/$name-pattern.log" >&2
    exit 1
}

record() {
    # $1: seconds. Prints the recording's path.
    python3 "$REPO/scripts/obs_request.py" StartRecord > /dev/null || return 1
    sleep "$1"
    local path
    path=$(python3 "$REPO/scripts/obs_request.py" StopRecord |
        python3 -c 'import json,sys; print(json.load(sys.stdin)["outputPath"])') || return 1
    # StopRecord answers while the muxer is still finishing the file, and an
    # OBS told to quit with an output still active stops to ask whether it
    # should — a modal nobody is there to answer (this script's first run
    # left OBS hanging on it). So wait until OBS says the recording is over.
    for _ in $(seq 1 50); do
        python3 "$REPO/scripts/obs_request.py" GetRecordStatus |
            python3 -c 'import json,sys; sys.exit(1 if json.load(sys.stdin)["outputActive"] else 0)' &&
            break
        sleep 0.1
    done
    echo "$path"
}

set_sdp() {
    # $1: the SDP file the source should play now — what an operator does by
    # pasting a new description. Built in Python, not on a shell line: a
    # dict literal's braces on a bash command line are brace-expanded (the
    # first run of this script sent OBS nothing because of it).
    python3 - "$SOURCE_NAME" "$1" <<'PY'
import os, sys
sys.path.insert(0, os.path.join(os.getcwd(), "scripts"))
from obs_probe import Obs
obs = Obs("127.0.0.1", 4455)
obs.request("SetInputSettings", {"inputName": sys.argv[1],
                                 "inputSettings": {"sdp": open(sys.argv[2]).read()}})
obs.close()
PY
}

note "1. the plugin and the pattern"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/dev-install.sh first." >&2
    exit 1
fi
(cd "$ENGINE" && cargo build --release -q -p lunalux-pattern) || exit 1

note "2. phase A's stream: a tone, 16 ch at 125 us, to 127.0.0.1:$PORT_A"
start_pattern tone "$PORT_A" bars --with-tone --tone-embed
grep -E "^m=|ptime|rtpmap" "$WORK/tone.sdp" | sed 's/^/  /'

note "3. OBS configuration (backed up, restored on exit)"
owner_config_save || exit 1
owner_output_hold_off
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
with open(path) as handle:
    config = json.load(handle)
config.update(server_enabled=True, auth_required=False, server_port=4455)
with open(path, "w") as handle:
    json.dump(config, handle, indent=2)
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
python3 "$REPO/scripts/make_scene.py" \
    --out "$SCENE_FILE" --collection "$NAME" --scene-name "Audio" \
    --sdp-file "$WORK/tone.sdp" --interface "$IFACE" --hear \
    --size "${WIDTH}x${HEIGHT}" --source-name "$SOURCE_NAME" || exit 1

note "4. OBS"
# A run killed with -9 leaves OBS's crash sentinel behind, and the next launch
# then stops at a safe-mode question nobody is here to answer — this run
# included. n08-acceptance.sh clears them the same way.
rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
/Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Audio" \
    --disable-updater --disable-shutdown-check > "$WORK/obs.log" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 60); do
    nc -z 127.0.0.1 4455 2>/dev/null && break
    sleep 0.5
done
nc -z 127.0.0.1 4455 2>/dev/null || { echo "error: obs-websocket never came up" >&2; exit 1; }
# The join, the pairing's first measurement (at most two seconds — the
# source holds its first audio for it) and OBS's own buffering.
sleep 4

note "5. phase A — OBS's mixer shows the source's level"
python3 - "$SOURCE_NAME" <<'PY'
import os, sys, time
sys.path.insert(0, os.path.join(os.getcwd(), "scripts"))
from obs_probe import WebSocket

name = sys.argv[1]
ws = WebSocket("127.0.0.1", 4455)
ws.receive()  # Hello
# InputVolumeMeters is a high-volume event: asked for by its bit (1 << 16).
ws.send({"op": 1, "d": {"rpcVersion": 1, "eventSubscriptions": 1 << 16}})
ws.receive()  # Identified
best = 0.0
deadline = time.time() + 2.0
while time.time() < deadline:
    message = ws.receive()
    data = message.get("d", {})
    if data.get("eventType") != "InputVolumeMeters":
        continue
    for source in data["eventData"]["inputs"]:
        if source["inputName"] == name:
            for channel in source.get("inputLevelsMul", []):
                best = max(best, channel[1])  # peak
ws.close()
db = 20 * __import__("math").log10(best) if best > 0 else float("-inf")
print(f"  the mixer's peak for '{name}': {best:.3f} ({db:.1f} dBFS)")
sys.exit(0 if best > 0.05 else 1)
PY
check $? "OBS's audio mixer shows the tone on the LunaLux source"

note "6. phase A — the tone in OBS's own recording"
TONE_FILE=$(record 8)
echo "  recording: $TONE_FILE"

note "7. phase B's stream: sync-test, 16 ch at 125 us, to 127.0.0.1:$PORT_B"
start_pattern sync "$PORT_B" sync-test --channels 16 --ptime-us 125
set_sdp "$WORK/sync.sdp" || { echo "error: OBS refused the new SDP" >&2; exit 1; }
sleep 4
SYNC_FILE=$(record 12)
echo "  recording: $SYNC_FILE"

note "8. OBS closes; its log"
kill "$OBS_PID" 2>/dev/null
for _ in $(seq 1 30); do
    kill -0 "$OBS_PID" 2>/dev/null || break
    sleep 0.5
done
if kill -0 "$OBS_PID" 2>/dev/null; then
    # Never leave it running: an OBS that quits later writes its settings
    # over the owner's, which cleanup has already put back.
    kill -9 "$OBS_PID" 2>/dev/null
    check 1 "OBS quit when asked (it did not; killed, so no session summary)"
fi
OBS_PID=""
grep -i "\[lunalux\]" "$WORK/obs.log" | sed 's/^/  /'

grep -q "audio starts, aligned to the picture by measurement" "$WORK/obs.log"
check $? "the source started its audio on a measured alignment"
python3 - "$WORK/obs.log" <<'PY'
import re, sys
lines = [l for l in open(sys.argv[1], errors="replace") if "audio session ended" in l]
if not lines:
    print("  no audio session summary"); sys.exit(1)
bad = []
for line in lines:
    filled = int(re.search(r"(\d+) frames of silence filled in", line).group(1))
    lost = int(re.search(r"lost (\d+) in", line).group(1))
    out = int(re.search(r": (\d+) frames to OBS", line).group(1))
    if out == 0: bad.append("no audio reached OBS")
    if filled or lost: bad.append(f"{lost} packets lost, {filled} frames filled on loopback")
for b in bad: print(f"  - {b}")
sys.exit(1 if bad else 0)
PY
check $? "every audio session reached OBS with nothing lost or filled"

note "9. the recordings, read back"
swift -suppress-warnings "$REPO/scripts/obs09_analyze.swift" tone "$TONE_FILE" | tee "$WORK/tone.txt"
python3 - "$WORK/tone.txt" <<'PY'
import json, sys
result = json.loads([l for l in open(sys.argv[1]) if l.startswith("{")][-1])
ok = result["peak"] > 0.1 and result["splices"] == 0 and result["gaps"] == 0
print(f"  splices {result['splices']}, gaps {result['gaps']}, peak {result['peak']:.3f}")
sys.exit(0 if ok else 1)
PY
check $? "the tone is in OBS's recording, unbroken"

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
check $? "the beeps sit on their flashes in OBS's recording: median within one frame, worst two"

note "result"
if [ $FAILURES -eq 0 ]; then
    echo "OBS-09 ACCEPTANCE PASSED — artifacts in $WORK"
else
    echo "OBS-09 ACCEPTANCE FAILED ($FAILURES) — artifacts in $WORK"
fi
exit $FAILURES
