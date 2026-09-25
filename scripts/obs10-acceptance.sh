#!/bin/bash
# OBS-10's machine half: PyroWave out of the OBS output and into the OBS
# source, what it costs, what it does to the picture, and how late it is.
#
#   scripts/obs10-acceptance.sh [--codec-dir DIR]
#
# Seven OBS launches, each under the project's 45 s cap, all on loopback:
#
#   A. OUT. A still test picture on the canvas and a tone in the mix; the
#      output set to PyroWave. The description it writes is video/pyrowave
#      (ST 2110-22) with the L24 sound beside it on one clock; this
#      machine's node advertises the video flow as video/pyrowave (so a
#      converter's video/raw-only receiver is not offered it — Bench's
#      Connections refuses on exactly that, see the engine's
#      ui-render-check); a LunaLux source here advertises it can take
#      video/pyrowave; `lunalux-probe` receives the stream with no loss;
#      and OBS's log carries the encode cost — the 1080p60-on-this-Mac
#      figure the brief asks for.
#   B. OUT, uncompressed: the same picture, the output raw. The reference
#      for A's picture, so what is compared is the codec and not OBS.
#   C. IN. A LunaLux source receiving the test pattern raw, then the same
#      pattern PyroWave'd by `lunalux-pattern --codec` with its sound beside
#      it: the source says it is decoding, OBS's mixer hears the tone, and
#      what OBS sends out is compared against the raw case.
#   D. LATENCY, raw: LAT-01's `latency` pattern into an OBS source, OBS's
#      output raw into LAT-01's `latency-pair` wall beside the pattern
#      itself; the wall's snapshot read by machine. That is OBS's own delay.
#   E. LATENCY, PyroWave: the same with the output PyroWave. E minus D is
#      what PyroWave costs through OBS; LAT-01 measured the pattern tool's
#      own at 1 frame.
#   G. PAIRED: a hidden LunaLux source in the same OBS receives what the
#      output is sending — PyroWave with its sound as a second session —
#      and must align the two *by measurement*, which is what the output
#      stamping both from one clock is for.
#   F. The REFUSAL: PyroWave held to a 0.05 ms frame budget
#      (LUNALUX_OBS_ENCODE_BUDGET_MS) so it cannot keep up — the output
#      must stop itself within seconds, say why, and untick Send.
#
# What the owner reads at the bench is in the brief: the latency pair by
# eye (D and E are the machine's reading of one instant each).
#
# The owner's OBS configuration is held and put back exactly
# (scripts/lib/owner-obs-config.sh). Evidence goes to
# docs/evidence/obs-10-acceptance-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
# The `latency` pattern and the `latency-pair` wall are LAT-01's. Until
# LAT-01 is merged they live on its branch; point this at that checkout.
LAT_ENGINE="${LUNALUX_LAT_ENGINE:-$ENGINE}"
CODEC_DIR="${LUNALUX_CODEC_DIR:-$REPO/../lunalux-codec-pyrowave/build}"
while [ $# -gt 0 ]; do
    case "$1" in
        --codec-dir) CODEC_DIR="$2"; shift 2 ;;
        *) echo "obs10: unknown argument $1" >&2; exit 2 ;;
    esac
done
CODEC_DIR="$(cd "$CODEC_DIR" && pwd)" || { echo "obs10: no codec directory" >&2; exit 2; }
export LUNALUX_CODEC_DIR="$CODEC_DIR"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
NAME="LunaLuxObs10"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux OBS-10 Program"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs10-acceptance"
EVIDENCE="$REPO/docs/evidence/obs-10-acceptance-$STAMP"
rm -rf "$WORK"
mkdir -p "$WORK" "$EVIDENCE"

# The brief's own raster: what a 1080p60 encode costs on this Mac.
WIDTH=1920
HEIGHT=1080
RATE=60
BASE=$((43000 + (RANDOM % 500) * 8))
OUT_PORT=$BASE                   # the OBS output, unicast to 127.0.0.1
PATTERN_PORT=$((BASE + 4))       # the pattern, raw
CODED_PORT=$((BASE + 8))         # the pattern, PyroWave (run C)
LATENCY_GROUP="239.21.10.77"     # the latency pattern, to OBS and the wall at once
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))

export LUNALUX_CONFIG="$WORK/config.toml"

BENCH_PID=""
OBS_PID=""
PATTERN_PID=""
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
    if kill -0 "$OBS_PID" 2>/dev/null; then
        kill -9 "$OBS_PID" 2>/dev/null
        echo "  (OBS did not quit when asked; killed)"
    fi
    OBS_PID=""
}

stop_pattern() {
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    PATTERN_PID=""
}

cleanup() {
    status=$?
    note "cleaning up"
    stop_obs
    stop_pattern
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
    owner_config_restore
    # OBS writes output.json.bak beside the settings it saves; the owner
    # helper restores output.json but knows nothing of the .bak, which
    # would otherwise keep this run's settings.
    rm -f "$PROGRAM_SDP" "$PLUGIN_CONFIG_DIR/output.json.bak" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the run's scene collection and profile"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

# The plugin's own settings file, merged over whatever is there — every
# field this run depends on pinned, so an owner's last choices cannot
# change what it checks.
write_output_settings() {
    # $1 codec, $2 send
    mkdir -p "$PLUGIN_CONFIG_DIR"
    python3 - "$OUTPUT_CONFIG" "127.0.0.1:$OUT_PORT" "$LABEL" "$1" "$2" <<'PY'
import json, os, sys
path, destination, label, codec, send = sys.argv[1:6]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": destination, "interface": "lo0", "label": label,
    "send": send == "true", "audio": True, "audio_destination": "",
    "audio_channels": 2, "audio_shape": "2110", "codec": codec, "bpp": 4.0,
})
json.dump(settings, open(path, "w"), indent=4)
print(f"  output: {codec} to {destination} on lo0, send={send}")
PY
}

scene() {
    # Arguments go straight to make_scene.py.
    python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
        --size "${WIDTH}x${HEIGHT}" --scene-name "Program" "$@" > /dev/null || exit 1
}

launch_obs() {
    # $1: a name for this launch's log. Extra environment comes from the
    # caller's own `VAR=value launch_obs`.
    rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
    rm -f "$PROGRAM_SDP"
    /Applications/OBS.app/Contents/MacOS/OBS \
        --collection "$NAME" --profile "$NAME" --scene "Program" \
        --disable-updater --disable-shutdown-check > "$WORK/obs-$1.log" 2>&1 &
    OBS_PID=$!
    for _ in $(seq 1 60); do
        nc -z 127.0.0.1 4455 2>/dev/null && break
        sleep 0.5
    done
    nc -z 127.0.0.1 4455 2>/dev/null || { echo "error: obs-websocket never came up" >&2; exit 1; }
}

wait_for_program_sdp() {
    for _ in $(seq 1 40); do
        [ -s "$PROGRAM_SDP" ] && return 0
        sleep 0.25
    done
    return 1
}

probe_png() {
    # $1 SDP, $2 out png, $3 seconds. The last snapshot of the run.
    local dir="$WORK/png-$(basename "$2" .png)"
    rm -rf "$dir"; mkdir -p "$dir"
    "$PROBE" live "$1" --iface lo0 --codec-dir "$CODEC_DIR" --duration "$3" \
        --png-every 60 --png-dir "$dir" --json > "$WORK/probe-$(basename "$2" .png).jsonl" 2>&1
    local last
    last=$(ls "$dir"/*.png 2>/dev/null | sort | tail -1)
    [ -n "$last" ] && cp "$last" "$2"
}

start_pattern() {
    # $1 log name, rest the pattern's own arguments.
    local name=$1
    shift
    stop_pattern
    "$LAT_ENGINE/target/release/lunalux-pattern" "$@" \
        --size "${WIDTH}x${HEIGHT}" --rate "$RATE" --overlay off \
        > "$WORK/pattern-$name.log" 2>&1 &
    PATTERN_PID=$!
}

wait_file() {
    for _ in $(seq 1 60); do
        [ -s "$1" ] && return 0
        sleep 0.25
    done
    return 1
}

# ------------------------------------------------------------------------

note "0. what is under test"
[ -d "$OBS_DIR/plugins/lunalux-obs.plugin" ] ||
    { echo "error: no plugin installed. Run scripts/dev-install.sh first." >&2; exit 1; }
[ -f "$CODEC_DIR/lunalux-codec-pyrowave.dylib" ] ||
    { echo "error: no PyroWave plugin in $CODEC_DIR" >&2; exit 1; }
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench -p lunalux-probe) || exit 1
(cd "$LAT_ENGINE" && cargo build --release -q -p lunalux-pattern -p lunalux-multiview) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
PROBE="$ENGINE/target/release/lunalux-probe"
WALL="$LAT_ENGINE/target/release/lunalux-multiview"
READ_WALL="$LAT_ENGINE/scripts/lat01-read-wall.py"
"$PROBE" codecs --codec-dir "$CODEC_DIR" | sed 's/^/  /'
echo "  machine: $(hostname -s), $(sysctl -n machdep.cpu.brand_string), $(sw_vers -productVersion)"
echo "  canvas: ${WIDTH}x${HEIGHT} @ $RATE"

note "1. a node on loopback, the picture and the sound"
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

note "2. OBS configuration (backed up, restored on exit)"
owner_config_save || exit 1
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
EOF

# ------------------------------------------------------------------ A
note "A. OUT — the output sends PyroWave"
scene --image "$WORK/bars.png" --audio "$WORK/tone.wav" --source-name "Bars" \
    --nmos-source "OBS-10 listener" --interface lo0
write_output_settings pyrowave true
launch_obs A
wait_for_program_sdp
check $? "the output started compressed and wrote its description"
cp "$PROGRAM_SDP" "$EVIDENCE/program-pyrowave.sdp" 2>/dev/null
sed 's/^/  /' "$PROGRAM_SDP" 2>/dev/null

python3 - "$PROGRAM_SDP" <<'PY'
import sys
text = open(sys.argv[1]).read()
sections = text.split("m=")[1:]
video = next((s for s in sections if s.startswith("video")), "")
audio = next((s for s in sections if s.startswith("audio")), "")
clocks = [l for l in text.splitlines() if l.startswith("a=ts-refclk:")]
problems = []
if "pyrowave/90000" not in video: problems.append("the video is not video/pyrowave")
if "ST2110-22" not in video: problems.append("the video does not declare ST 2110-22")
if "L24/48000/2" not in audio: problems.append("the L24 sound is not beside it")
if text.count("a=mediaclk:direct=0") != 2: problems.append("not both essences at mediaclk direct=0")
if len(clocks) != 2 or clocks[0] != clocks[1]: problems.append(f"two different clocks: {clocks}")
for p in problems: print(f"  - {p}")
sys.exit(1 if problems else 0)
PY
check $? "the description is video/pyrowave with its L24 sound beside it, on one clock"

sleep 3
curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/senders" > "$WORK/senders.json"
curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/flows" > "$WORK/flows.json"
curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/receivers" > "$WORK/receivers.json"
cp "$WORK/senders.json" "$WORK/flows.json" "$WORK/receivers.json" "$EVIDENCE/"
python3 - "$WORK/senders.json" "$WORK/flows.json" "$LABEL" <<'PY'
import json, sys
senders, flows, label = json.load(open(sys.argv[1])), json.load(open(sys.argv[2])), sys.argv[3]
by_id = {f["id"]: f for f in flows}
video = next((s for s in senders if s.get("label") == f"{label} — video"), None)
audio = next((s for s in senders if s.get("label") == f"{label} — audio"), None)
vt = by_id.get(video and video.get("flow_id"), {}).get("media_type")
at = by_id.get(audio and audio.get("flow_id"), {}).get("media_type")
print(f"  video sender's flow: {vt}; audio sender's flow: {at}")
print(f"  video sender's description: {video and video.get('description')}")
sys.exit(0 if vt == "video/pyrowave" and at == "audio/L24" else 1)
PY
check $? "the node advertises the output's picture as video/pyrowave, and its sound as audio/L24"
python3 - "$WORK/receivers.json" <<'PY'
import json, sys
receivers = json.load(open(sys.argv[1]))
mine = next((r for r in receivers if r.get("label") == "OBS-10 listener"), None)
caps = (mine or {}).get("caps", {}).get("media_types")
print(f"  the LunaLux source 'OBS-10 listener' advertises: {caps}")
sys.exit(0 if caps and "video/raw" in caps and "video/pyrowave" in caps else 1)
PY
check $? "a LunaLux source with a decoder advertises video/raw and video/pyrowave"

probe_png "$PROGRAM_SDP" "$WORK/out-pyrowave.png" 6
python3 - "$WORK/probe-out-pyrowave.jsonl" <<'PY'
import json, sys
lines = [json.loads(l) for l in open(sys.argv[1]) if l.startswith("{")]
if not lines: print("  no stats from the probe"); sys.exit(1)
def find(value, key):
    # The probe nests the compressed session's figures; find them wherever.
    if isinstance(value, dict):
        if key in value:
            return value[key]
        for inner in value.values():
            got = find(inner, key)
            if got is not None:
                return got
    return None
last = lines[-1]
frames = find(last, "frames_delivered") or find(last, "frames_completed") or 0
lost = find(last, "packets_lost") or 0
decode = find(last, "decode")
print(f"  probe: {frames} frames, {lost} packets lost; the probe's own decode: {decode}")
sys.exit(0 if frames and not lost else 1)
PY
check $? "lunalux-probe receives the PyroWave stream whole"
stop_obs
cp "$WORK/obs-A.log" "$EVIDENCE/obs-A.log"
grep "\[lunalux\]" "$WORK/obs-A.log" | grep -E "codec:|compressed|encode|transmission ended|OBS-10 listener" | sed 's/^/  /'
grep -q "pyrowave: encode" "$WORK/obs-A.log"
check $? "OBS's log carries the encode cost"

# ------------------------------------------------------------------ B
note "B. OUT, uncompressed — the same picture, the reference"
write_output_settings raw true
launch_obs B
wait_for_program_sdp
cp "$PROGRAM_SDP" "$EVIDENCE/program-raw.sdp" 2>/dev/null
sleep 2
probe_png "$PROGRAM_SDP" "$WORK/out-raw.png" 4
stop_obs
python3 "$REPO/scripts/obs10_compare.py" "$WORK/out-raw.png" "$WORK/out-pyrowave.png" \
    --floor-db 40 | tee "$WORK/compare-out.txt"
check "${PIPESTATUS[0]}" "OUT: PyroWave at 4 bpp is within the quality floor of the same picture uncompressed"
cp "$WORK/out-raw.png" "$WORK/out-pyrowave.png" "$WORK/compare-out.txt" "$EVIDENCE/"

# ------------------------------------------------------------------ C
note "C. IN — the source receives PyroWave, with its sound"
start_pattern bars bars --with-tone --dest "127.0.0.1:$PATTERN_PORT" \
    --codec pyrowave --codec-dir "$CODEC_DIR" --codec-bpp 4 \
    --codec-dest "127.0.0.1:$CODED_PORT" \
    --sdp-out "$WORK/pattern-raw.sdp" --codec-sdp-out "$WORK/pattern-coded.sdp"
wait_file "$WORK/pattern-raw.sdp" && wait_file "$WORK/pattern-coded.sdp" ||
    { echo "error: the pattern wrote no SDPs" >&2; tail "$WORK/pattern-bars.log" >&2; exit 1; }
python3 "$REPO/scripts/sdp_combine.py" "$WORK/pattern-coded.sdp" "$WORK/pattern-raw.sdp" \
    > "$WORK/pattern-coded-with-sound.sdp" || exit 1
cp "$WORK/pattern-coded-with-sound.sdp" "$EVIDENCE/"
scene --sdp-file "$WORK/pattern-raw.sdp" --interface lo0 --hear --source-name "LunaLux In"
write_output_settings raw true
launch_obs C
wait_for_program_sdp
sleep 3
probe_png "$PROGRAM_SDP" "$WORK/in-raw.png" 3
python3 - "LunaLux In" "$WORK/pattern-coded-with-sound.sdp" <<'PY'
import os, sys
sys.path.insert(0, os.path.join(os.getcwd(), "scripts"))
from obs_probe import Obs
obs = Obs("127.0.0.1", 4455)
obs.request("SetInputSettings", {"inputName": sys.argv[1],
                                 "inputSettings": {"sdp": open(sys.argv[2]).read()}})
obs.close()
PY
sleep 4
python3 - "LunaLux In" <<'PY'
import math, os, sys, time
sys.path.insert(0, os.path.join(os.getcwd(), "scripts"))
from obs_probe import WebSocket
name = sys.argv[1]
ws = WebSocket("127.0.0.1", 4455)
ws.receive()
ws.send({"op": 1, "d": {"rpcVersion": 1, "eventSubscriptions": 1 << 16}})
ws.receive()
best, deadline = 0.0, time.time() + 2.0
while time.time() < deadline:
    data = ws.receive().get("d", {})
    if data.get("eventType") != "InputVolumeMeters":
        continue
    for source in data["eventData"]["inputs"]:
        if source["inputName"] == name:
            for channel in source.get("inputLevelsMul", []):
                best = max(best, channel[1])
ws.close()
print(f"  the mixer's peak for '{name}' while decoding PyroWave: {best:.3f}")
sys.exit(0 if best > 0.05 else 1)
PY
check $? "IN: the sound arrives beside the compressed picture (OBS's mixer hears it)"
probe_png "$PROGRAM_SDP" "$WORK/in-pyrowave.png" 3
stop_obs
stop_pattern
cp "$WORK/obs-C.log" "$EVIDENCE/obs-C.log"
grep "\[lunalux\]" "$WORK/obs-C.log" | grep -E "receiving|decode|audio starts" | sed 's/^/  /'
grep -q "ST 2110-22, decoded by" "$WORK/obs-C.log"
check $? "IN: the source says it is receiving ST 2110-22 and what decodes it"
grep -q "decode .* ms a frame" "$WORK/obs-C.log"
check $? "IN: the source's log carries the decode cost"
python3 "$REPO/scripts/obs10_compare.py" "$WORK/in-raw.png" "$WORK/in-pyrowave.png" \
    --floor-db 40 | tee "$WORK/compare-in.txt"
check "${PIPESTATUS[0]}" "IN: the picture decoded from PyroWave is within the quality floor of the raw one"
cp "$WORK/in-raw.png" "$WORK/in-pyrowave.png" "$WORK/compare-in.txt" "$EVIDENCE/"

# ------------------------------------------------------------ D and E
latency_run() {
    # $1 codec. Prints nothing; leaves $WORK/wall-$1.png and reading.
    local codec=$1
    start_pattern "latency-$codec" latency --dest "$LATENCY_GROUP:$PATTERN_PORT" \
        --iface lo0 --multicast-loop --sdp-out "$WORK/latency.sdp"
    wait_file "$WORK/latency.sdp" || { echo "error: no latency SDP" >&2; exit 1; }
    scene --sdp-file "$WORK/latency.sdp" --interface lo0 --source-name "Latency"
    write_output_settings "$codec" true
    launch_obs "latency-$codec"
    wait_for_program_sdp || { echo "error: the output did not start" >&2; return 1; }
    cp "$PROGRAM_SDP" "$WORK/latency-out-$codec.sdp"
    sleep 3
    "$WALL" --layout latency-pair \
        --tile "raw=$WORK/latency.sdp" --tile "coded=$WORK/latency-out-$codec.sdp" \
        --codec-dir "$CODEC_DIR" --no-nmos --iface lo0 \
        --snapshot "$WORK/wall-$codec.png" --snapshot-after 8 --duration 11 \
        > "$WORK/wall-$codec.log" 2>&1
    stop_obs
    stop_pattern
    cp "$WORK/obs-latency-$codec.log" "$EVIDENCE/"
    if [ -s "$WORK/wall-$codec.png" ]; then
        python3 "$READ_WALL" "$WORK/wall-$codec.png" | tee "$WORK/latency-$codec.txt"
        cp "$WORK/wall-$codec.png" "$WORK/latency-$codec.txt" "$WORK/wall-$codec.log" "$EVIDENCE/"
    else
        echo "  no snapshot; see $WORK/wall-$codec.log"
        tail -5 "$WORK/wall-$codec.log"
    fi
}

note "D. LATENCY — the pattern, and the pattern through OBS uncompressed"
latency_run raw
grep -q "^frames_behind=" "$WORK/latency-raw.txt" 2>/dev/null
check $? "the wall's snapshot of the raw path through OBS was read"

note "E. LATENCY — the pattern, and the pattern through OBS as PyroWave"
latency_run pyrowave
grep -q "^frames_behind=" "$WORK/latency-pyrowave.txt" 2>/dev/null
check $? "the wall's snapshot of the PyroWave path through OBS was read"
RAW_BEHIND=$(grep '^frames_behind=' "$WORK/latency-raw.txt" 2>/dev/null | cut -d= -f2)
PW_BEHIND=$(grep '^frames_behind=' "$WORK/latency-pyrowave.txt" 2>/dev/null | cut -d= -f2)
echo "  OBS uncompressed: ${RAW_BEHIND:-?} frame(s) behind the pattern"
echo "  OBS PyroWave:     ${PW_BEHIND:-?} frame(s) behind the pattern"

# ------------------------------------------------------------------ G
note "G. PAIRED — a LunaLux source receives the output's own PyroWave and sound"
scene --image "$WORK/bars.png" --audio "$WORK/tone.wav" --source-name "Bars" \
    --monitor-source "Monitor" --interface lo0
write_output_settings pyrowave true
launch_obs paired
wait_for_program_sdp || { echo "error: the output did not start" >&2; exit 1; }
sleep 1
python3 - "Monitor" "$PROGRAM_SDP" <<'PY'
import os, sys
sys.path.insert(0, os.path.join(os.getcwd(), "scripts"))
from obs_probe import Obs
obs = Obs("127.0.0.1", 4455)
obs.request("SetInputSettings", {"inputName": sys.argv[1],
                                 "inputSettings": {"sdp": open(sys.argv[2]).read()}})
obs.close()
PY
PAIRED=1
for _ in $(seq 1 24); do
    grep -q "'Monitor': audio starts" "$WORK/obs-paired.log" && { PAIRED=0; break; }
    sleep 0.25
done
grep "'Monitor'" "$WORK/obs-paired.log" | grep -E "receiving|audio starts" | sed 's/.*\[lunalux\] /  /'
grep -q "'Monitor': audio starts, aligned to the picture by measurement" "$WORK/obs-paired.log"
check $? "the output's PyroWave picture and its sound are paired by measurement at the far end"
stop_obs
cp "$WORK/obs-paired.log" "$EVIDENCE/"

# ------------------------------------------------------------------ F
note "F. REFUSAL — a codec that cannot keep up is stopped, not left dropping"
scene --image "$WORK/bars.png" --source-name "Bars"
write_output_settings pyrowave true
LUNALUX_OBS_ENCODE_BUDGET_MS=0.05 launch_obs refusal
REFUSED=1
for _ in $(seq 1 40); do
    grep -q "refusing the transmission" "$WORK/obs-refusal.log" && { REFUSED=0; break; }
    sleep 0.5
done
check $REFUSED "the output refused a rate its encoder could not hold, within seconds"
grep "\[lunalux\]" "$WORK/obs-refusal.log" | grep -E "TEST|behind|refusing" | sed 's/^/  /'
python3 -c 'import json,sys; sys.exit(1 if json.load(open(sys.argv[1])).get("send") else 0)' \
    "$OUTPUT_CONFIG"
check $? "and unticked Send, so the next launch does not do it again"
stop_obs
cp "$WORK/obs-refusal.log" "$EVIDENCE/"

# ------------------------------------------------------------------ the record
ENCODE_LINE=$(grep "pyrowave: encode" "$WORK/obs-latency-pyrowave.log" 2>/dev/null | tail -1 |
    sed 's/.*\[lunalux\] //; s/|/\\|/g')
DECODE_LINE=$(grep "decode .* ms a frame" "$WORK/obs-C.log" 2>/dev/null | tail -1 |
    sed 's/.*\[lunalux\] //; s/|/\\|/g')
cat > "$EVIDENCE/README.md" <<EOF
# OBS-10 acceptance — $STAMP

Machine: $(hostname -s), $(sysctl -n machdep.cpu.brand_string), macOS $(sw_vers -productVersion).
OBS: $(defaults read /Applications/OBS.app/Contents/Info CFBundleShortVersionString 2>/dev/null).
Canvas ${WIDTH}x${HEIGHT} @ $RATE, PyroWave at 4 bpp, everything on loopback.
Codec: \`$CODEC_DIR\`.

| | |
|---|---|
| encode, 1080p60 in OBS (run E's session) | ${ENCODE_LINE:-—} |
| decode, 1080p60 in the OBS source (run C) | ${DECODE_LINE:-—} |
| OUT quality, PyroWave vs uncompressed | $(head -1 "$WORK/compare-out.txt" 2>/dev/null) |
| IN quality, PyroWave vs uncompressed | $(head -1 "$WORK/compare-in.txt" 2>/dev/null) |
| latency through OBS, uncompressed | ${RAW_BEHIND:-—} frame(s) behind the pattern |
| latency through OBS, PyroWave | ${PW_BEHIND:-—} frame(s) behind the pattern |
| failures | $FAILURES |

The latency figures are one machine-read instant each (LAT-01's
\`lat01-read-wall.py\`); the acceptance is the owner's eyes on the pair.

Everything here shares one Mac and one GPU: the pattern, OBS compositing
1080p60, PyroWave encoding in OBS, and the wall decoding and drawing both
tiles. Read the encode and latency figures with the sender's own counters
beside them (\`transmission ended\` in \`obs-latency-pyrowave.log\`: slots
skipped, packets late) — a run whose sender skipped slots was a machine out
of GPU, and its latency reading is the queue that built, not the path.
EOF
note "evidence: $EVIDENCE"
if [ "$FAILURES" -eq 0 ]; then
    echo "ALL PASS"
else
    echo "$FAILURES FAILED"
    exit 1
fi
