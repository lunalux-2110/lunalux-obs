#!/bin/bash
# OBS-11's machine half: the compressed output hands its codec planar 4:4:4
# instead of packed 4:2:2 — measured before and after on one build, with the
# uncompressed output's bytes proven unchanged.
#
#   scripts/obs11-acceptance.sh [--codec-dir DIR] [--main-plugin BUNDLE]
#
# Every OBS launch is under the project's 45 s cap, all on loopback:
#
#   R. RAW BYTES. The uncompressed output of a still picture, captured off
#      lo0 and reassembled (`obs11_frame_hash.py`) — across frames, because
#      BPF drops a few packets of every 3 Gb/s frame: every byte of the
#      picture must be covered, and every segment seen twice must match
#      itself, or the comparison means nothing. With --main-plugin (a build
#      of main), the same capture through that build first: the two
#      pictures must hash the same.
#   B. BEFORE. PyroWave at 4 bpp with LUNALUX_OBS_CODEC_PGROUPS=1 — OBS-10's
#      path: I210 from OBS, packed to pgroups, unpacked by the engine,
#      converted again by the codec. Encode, unpack, this output's own pass
#      over the pixels, and OBS's CPU.
#   A. AFTER. The same with OBS-11's path: 4:4:4 from OBS written straight
#      into the codec's IOSurfaces. Unpack must be zero and the surface path
#      must be taken; the picture must be within the floor of the raw one.
#   C. AFTER, on a 4:4:4 canvas: OBS's Color Format set to I444, so libobs
#      has no conversion of its own to do for this output either.
#   L. LATENCY: LAT-01's pattern into an OBS source, OBS's output into the
#      latency-pair wall beside the pattern — raw, before and after.
#
# The owner's OBS configuration is held and put back exactly
# (scripts/lib/owner-obs-config.sh), and so is the plugin that was
# installed: this run installs its own build, and the one that was there
# goes back at exit. Evidence goes to docs/evidence/obs-11-acceptance-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
CODEC_DIR="${LUNALUX_CODEC_DIR:-$REPO/../lunalux-codec-pyrowave/build}"
MAIN_PLUGIN=""
while [ $# -gt 0 ]; do
    case "$1" in
        --codec-dir) CODEC_DIR="$2"; shift 2 ;;
        --main-plugin) MAIN_PLUGIN="$2"; shift 2 ;;
        *) echo "obs11: unknown argument $1" >&2; exit 2 ;;
    esac
done
CODEC_DIR="$(cd "$CODEC_DIR" && pwd)" || { echo "obs11: no codec directory" >&2; exit 2; }
export LUNALUX_CODEC_DIR="$CODEC_DIR"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
NAME="LunaLuxObs11"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux OBS-11 Program"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs11-acceptance"
EVIDENCE="$REPO/docs/evidence/obs-11-acceptance-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"

WIDTH=1920
HEIGHT=1080
RATE=60
BASE=$((44000 + (RANDOM % 500) * 8))
OUT_PORT=$BASE
PATTERN_PORT=$((BASE + 4))
LATENCY_GROUP="239.21.10.78"
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))

BENCH_PID=""
OBS_PID=""
PATTERN_PID=""
FAILURES=0

note() { echo; echo "=== $* ==="; }
check() {
    if [ "$1" -eq 0 ]; then echo "PASS: $2"; else echo "FAIL: $2"; FAILURES=$((FAILURES + 1)); fi
}

# Another OBS — the owner's, or another session's acceptance — would be
# fought over: one obs-websocket port, one plugin install, one config.
if pgrep -xq OBS; then
    echo "obs11: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs11: build the plugin first (scripts/build.sh)" >&2; exit 2; }
[ -z "$MAIN_PLUGIN" ] || [ -d "$MAIN_PLUGIN" ] ||
    { echo "obs11: no plugin bundle at $MAIN_PLUGIN" >&2; exit 2; }
[ -f "$CODEC_DIR/lunalux-codec-pyrowave.dylib" ] ||
    { echo "obs11: no PyroWave plugin in $CODEC_DIR" >&2; exit 2; }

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

stop_pattern() {
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    PATTERN_PID=""
}

install_plugin() {
    rm -rf "$INSTALLED"
    mkdir -p "$(dirname "$INSTALLED")"
    cp -R "$1" "$INSTALLED"
}

cleanup() {
    status=$?
    note "cleaning up"
    stop_obs
    stop_pattern
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$PLUGIN_CONFIG_DIR/output.json.bak" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the run's scene collection and profile"
    # The plugin that was installed before this run, exactly.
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

write_profile() {
    # $1: OBS's Color Format for the canvas.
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
ColorFormat=$1
ColorSpace=709
ColorRange=Partial

[Audio]
SampleRate=48000
ChannelSetup=Stereo
EOF
    echo "  canvas: ${WIDTH}x${HEIGHT} @ $RATE, Color Format $1"
}

scene() {
    python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
        --size "${WIDTH}x${HEIGHT}" --scene-name "Program" "$@" > /dev/null || exit 1
}

launch_obs() {
    # $1: a name for this launch's log. Extra environment from the caller.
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

wait_file() {
    for _ in $(seq 1 60); do
        [ -s "$1" ] && return 0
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
    local rc=$?
    local last
    last=$(ls "$dir"/*.png 2>/dev/null | sort | tail -1)
    [ -n "$last" ] && cp "$last" "$2"
    return $rc
}

cpu_of_obs() {
    # $1 seconds. OBS's mean CPU (percent of one core) over that many
    # one-second samples — libobs's own conversion for this output runs on
    # its video thread, so a cheaper format shows up here and nowhere else.
    local total=0 n=0 v
    for _ in $(seq 1 "$1"); do
        v=$(ps -o %cpu= -p "$OBS_PID" 2>/dev/null | tr -d ' ')
        [ -n "$v" ] && { total=$(echo "$total + $v" | bc); n=$((n + 1)); }
        sleep 1
    done
    [ "$n" -gt 0 ] && echo "scale=1; $total / $n" | bc || echo "?"
}

capture_video() {
    # $1 out pcap. Enough packets for a few whole 1080p frames.
    tcpdump -i lo0 -B 131072 -s 1600 -w "$1" -c 16000 "udp and dst port $OUT_PORT" \
        2>/dev/null &
    local pid=$!
    for _ in $(seq 1 40); do
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.25
    done
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
}

start_pattern() {
    local name=$1
    shift
    stop_pattern
    "$ENGINE/target/release/lunalux-pattern" "$@" \
        --size "${WIDTH}x${HEIGHT}" --rate "$RATE" --overlay off \
        > "$WORK/pattern-$name.log" 2>&1 &
    PATTERN_PID=$!
}

# The figures one compressed run's log carries, as `key=value` lines.
figures_of() {
    python3 - "$1" "$2" <<'PY'
import re, sys
log, cpu = open(sys.argv[1], errors="replace").read(), sys.argv[2]
def grab(pattern, default="?"):
    found = re.findall(pattern, log)
    return found[-1] if found else default
encode = grab(r"pyrowave: encode ([\d.]+) ms a frame \(worst ([\d.]+)\), unpack ([\d.]+) ms", ("?", "?", "?"))
pixels = grab(r"\[pixels=(\S+) from=(\S+) pixel_ms=([\d.]+) surface=(\d)\]", ("?", "?", "?", "?"))
ended = grab(r"slots skipped (\d+) \| packets (\d+), late (\d+)", ("?", "?", "?"))
lag = grab(r"skipped frames due to encoding lag: (\d+)/(\d+)", ("0", "?"))
print(f"encode_ms={encode[0]}\nencode_worst_ms={encode[1]}\nunpack_ms={encode[2]}")
print(f"pixels={pixels[0]}\nfrom={pixels[1]}\npixel_ms={pixels[2]}\nsurface={pixels[3]}")
print(f"slots_skipped={ended[0]}\npackets_late={ended[2]}\nobs_lag_skipped={lag[0]}")
print(f"obs_cpu={cpu}")
PY
}

value() { grep "^$2=" "$1" 2>/dev/null | cut -d= -f2; }

# ------------------------------------------------------------------------

note "0. what is under test"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench -p lunalux-probe \
    -p lunalux-pattern -p lunalux-multiview) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
PROBE="$ENGINE/target/release/lunalux-probe"
WALL="$ENGINE/target/release/lunalux-multiview"
READ_WALL="$ENGINE/scripts/lat01-read-wall.py"
echo "  plugin under test: $BRANCH_PLUGIN ($(git -C "$REPO" rev-parse --short HEAD))"
[ -n "$MAIN_PLUGIN" ] && echo "  main's plugin, for the raw bytes: $MAIN_PLUGIN"
echo "  machine: $(hostname -s), $(sysctl -n machdep.cpu.brand_string), $(sw_vers -productVersion)"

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
write_profile NV12

# ------------------------------------------------------------------ R
raw_bytes_run() {
    # $1 name, $2 plugin bundle
    install_plugin "$2"
    scene --image "$WORK/bars.png" --source-name "Bars"
    write_output_settings raw true
    launch_obs "raw-$1"
    wait_for_program_sdp || { echo "error: the output did not start" >&2; return 1; }
    sleep 3
    capture_video "$WORK/raw-$1.pcap"
    stop_obs
    python3 "$REPO/scripts/obs11_frame_hash.py" "$WORK/raw-$1.pcap" \
        --width "$WIDTH" --height "$HEIGHT" | tee "$WORK/raw-$1.txt"
    cp "$WORK/raw-$1.txt" "$EVIDENCE/"
}

note "R. RAW BYTES — the uncompressed output, reassembled off the wire"
if [ -n "$MAIN_PLUGIN" ]; then
    raw_bytes_run main "$MAIN_PLUGIN"
fi
raw_bytes_run branch "$BRANCH_PLUGIN"
grep -q "covered=1" "$WORK/raw-branch.txt" && grep -q "conflicts=0" "$WORK/raw-branch.txt" &&
    grep -q "^hash=" "$WORK/raw-branch.txt"
check $? "the raw output's picture is covered whole, the same bytes in every frame (the check can bite)"
if [ -n "$MAIN_PLUGIN" ]; then
    MAIN_HASH=$(value "$WORK/raw-main.txt" hash)
    BRANCH_HASH=$(value "$WORK/raw-branch.txt" hash)
    [ -n "$MAIN_HASH" ] && [ "$MAIN_HASH" = "$BRANCH_HASH" ]
    check $? "the raw output's frames are byte-for-byte main's"
fi
install_plugin "$BRANCH_PLUGIN"

# A still picture with a tone, the one every compressed run sends.
scene --image "$WORK/bars.png" --audio "$WORK/tone.wav" --source-name "Bars"

# ------------------------------------------------------------------ B, A, C
compressed_run() {
    # $1 name; the caller's environment decides the path.
    write_output_settings pyrowave true
    launch_obs "$1"
    wait_for_program_sdp || { echo "error: the output did not start" >&2; return 1; }
    cp "$PROGRAM_SDP" "$WORK/program-$1.sdp"
    sleep 4
    local cpu
    cpu=$(cpu_of_obs 8)
    probe_png "$WORK/program-$1.sdp" "$WORK/out-$1.png" 5
    local probed=$?
    stop_obs
    cp "$WORK/obs-$1.log" "$EVIDENCE/"
    grep "\[lunalux\]" "$WORK/obs-$1.log" | grep -E "TEST|codec:|encode|frames from OBS|\[lunalux\] transmission ended" |
        sed 's/.*\[lunalux\] /  /'
    grep "encoding lag" "$WORK/obs-$1.log" | sed 's/^.*Video/  OBS: Video/'
    figures_of "$WORK/obs-$1.log" "$cpu" > "$WORK/figures-$1.txt"
    cp "$WORK/figures-$1.txt" "$EVIDENCE/"
    return $probed
}

note "B. BEFORE — PyroWave handed pgroups, as OBS-10 did"
LUNALUX_OBS_CODEC_PGROUPS=1 compressed_run before
check $? "BEFORE: lunalux-probe receives the PyroWave stream whole"
[ "$(value "$WORK/figures-before.txt" pixels)" = "pgroups" ]
check $? "BEFORE: the codec was handed pgroups (the test switch took)"

note "A. AFTER — PyroWave handed planar 4:4:4, straight into its surfaces"
compressed_run after
check $? "AFTER: lunalux-probe receives the PyroWave stream whole"
[ "$(value "$WORK/figures-after.txt" pixels)" = "planar444" ] &&
    [ "$(value "$WORK/figures-after.txt" from)" = "I444" ]
check $? "AFTER: an NV12 canvas is asked for I444 and written as planar 4:4:4"
[ "$(value "$WORK/figures-after.txt" surface)" = "1" ]
check $? "AFTER: the frames the codec reads are IOSurfaces (the surface path, asserted)"
[ "$(value "$WORK/figures-after.txt" unpack_ms)" = "0.00" ]
check $? "AFTER: nothing is unpacked"

note "C. AFTER, on a 4:4:4 canvas — no conversion in libobs either"
write_profile I444
compressed_run after-i444
check $? "AFTER (I444 canvas): lunalux-probe receives the PyroWave stream whole"
[ "$(value "$WORK/figures-after-i444.txt" surface)" = "1" ] &&
    [ "$(value "$WORK/figures-after-i444.txt" unpack_ms)" = "0.00" ]
check $? "AFTER (I444 canvas): the surface path, nothing unpacked"
write_profile NV12

note "QUALITY — each PyroWave picture against the same picture uncompressed"
write_output_settings raw true
launch_obs raw-reference
wait_for_program_sdp
sleep 2
probe_png "$PROGRAM_SDP" "$WORK/out-raw.png" 4
stop_obs
for run in before after; do
    python3 "$REPO/scripts/obs10_compare.py" "$WORK/out-raw.png" "$WORK/out-$run.png" \
        --floor-db 40 | tee "$WORK/compare-$run.txt"
    check "${PIPESTATUS[0]}" "$(echo "$run" | tr a-z A-Z): PyroWave at 4 bpp is within the 40 dB floor of the same picture raw"
done
cp "$WORK"/out-*.png "$WORK"/compare-*.txt "$EVIDENCE/"

# ------------------------------------------------------------------ L
latency_run() {
    # $1 name, $2 codec. The caller's environment decides the path.
    local name=$1 codec=$2
    start_pattern "latency-$name" latency --dest "$LATENCY_GROUP:$PATTERN_PORT" \
        --iface lo0 --multicast-loop --sdp-out "$WORK/latency.sdp"
    wait_file "$WORK/latency.sdp" || { echo "error: no latency SDP" >&2; exit 1; }
    scene --sdp-file "$WORK/latency.sdp" --interface lo0 --source-name "Latency"
    write_output_settings "$codec" true
    launch_obs "latency-$name"
    wait_for_program_sdp || { echo "error: the output did not start" >&2; return 1; }
    cp "$PROGRAM_SDP" "$WORK/latency-out-$name.sdp"
    sleep 3
    "$WALL" --layout latency-pair \
        --tile "raw=$WORK/latency.sdp" --tile "coded=$WORK/latency-out-$name.sdp" \
        --codec-dir "$CODEC_DIR" --no-nmos --iface lo0 \
        --snapshot "$WORK/wall-$name.png" --snapshot-after 8 --duration 11 \
        > "$WORK/wall-$name.log" 2>&1
    stop_obs
    stop_pattern
    cp "$WORK/obs-latency-$name.log" "$EVIDENCE/"
    grep "\[lunalux\] transmission ended" "$WORK/obs-latency-$name.log" | sed 's/.*\[lunalux\] /  /'
    if [ -s "$WORK/wall-$name.png" ]; then
        python3 "$READ_WALL" "$WORK/wall-$name.png" | tee "$WORK/latency-$name.txt"
        cp "$WORK/wall-$name.png" "$WORK/latency-$name.txt" "$EVIDENCE/"
    else
        echo "  no snapshot; see $WORK/wall-$name.log"
        tail -5 "$WORK/wall-$name.log"
    fi
}

note "L. LATENCY — the pattern, and the pattern through OBS"
latency_run raw raw
LUNALUX_OBS_CODEC_PGROUPS=1 latency_run before pyrowave
latency_run after pyrowave
for run in raw before after; do
    grep -q "^frames_behind=" "$WORK/latency-$run.txt" 2>/dev/null
    check $? "LATENCY ($run): the wall's snapshot was read"
done
RAW_BEHIND=$(value "$WORK/latency-raw.txt" frames_behind)
BEFORE_BEHIND=$(value "$WORK/latency-before.txt" frames_behind)
AFTER_BEHIND=$(value "$WORK/latency-after.txt" frames_behind)
echo "  uncompressed: ${RAW_BEHIND:-?} | PyroWave before: ${BEFORE_BEHIND:-?} | after: ${AFTER_BEHIND:-?} frame(s) behind the pattern"
[ -n "$AFTER_BEHIND" ] && [ -n "$BEFORE_BEHIND" ] && [ "$AFTER_BEHIND" -le "$BEFORE_BEHIND" ]
check $? "LATENCY: PyroWave through OBS is no later than it was"

# ------------------------------------------------------------------ the record
row() {
    # $1 key, $2 unit
    printf '| %s | %s | %s | %s |\n' "$1" \
        "$(value "$WORK/figures-before.txt" "$1")$2" \
        "$(value "$WORK/figures-after.txt" "$1")$2" \
        "$(value "$WORK/figures-after-i444.txt" "$1")$2"
}
{
    echo "# OBS-11 acceptance — $STAMP"
    echo
    echo "Machine: $(hostname -s), $(sysctl -n machdep.cpu.brand_string), macOS $(sw_vers -productVersion)."
    echo "OBS: $(defaults read /Applications/OBS.app/Contents/Info CFBundleShortVersionString 2>/dev/null)."
    echo "Plugin: $(git -C "$REPO" rev-parse --short HEAD). Canvas ${WIDTH}x${HEIGHT} @ $RATE,"
    echo "PyroWave at 4 bpp, a still picture with a tone, everything on loopback."
    echo
    echo "| | before (pgroups, NV12 canvas) | after (planar, NV12 canvas) | after (planar, I444 canvas) |"
    echo "|---|---|---|---|"
    row pixels ""
    row from ""
    row surface ""
    row pixel_ms " ms"
    row unpack_ms " ms"
    row encode_ms " ms"
    row encode_worst_ms " ms"
    row slots_skipped ""
    row packets_late ""
    row obs_lag_skipped ""
    row obs_cpu " %"
    echo
    echo "\`pixel_ms\` is this output's own pass over OBS's pixels on libobs's video"
    echo "thread (the pgroup pack, or the planar fill); \`unpack_ms\` and \`encode_ms\`"
    echo "are the sender's thread. \`obs_cpu\` is OBS's whole process, percent of one core."
    echo
    echo "| quality vs the same picture raw | |"
    echo "|---|---|"
    echo "| before | $(head -1 "$WORK/compare-before.txt" 2>/dev/null) |"
    echo "| after | $(head -1 "$WORK/compare-after.txt" 2>/dev/null) |"
    echo
    echo "| latency, frames behind the pattern | |"
    echo "|---|---|"
    echo "| uncompressed | ${RAW_BEHIND:-—} |"
    echo "| PyroWave before | ${BEFORE_BEHIND:-—} |"
    echo "| PyroWave after | ${AFTER_BEHIND:-—} |"
    echo
    echo "Raw bytes, the uncompressed output's picture reassembled off lo0:"
    echo "branch \`$(tr '\n' ' ' < "$WORK/raw-branch.txt" 2>/dev/null)\`"
    if [ -n "$MAIN_PLUGIN" ]; then
        echo "main \`$(tr '\n' ' ' < "$WORK/raw-main.txt" 2>/dev/null)\`"
    else
        echo "main not compared (no --main-plugin)."
    fi
    echo
    echo "Failures: $FAILURES."
} > "$EVIDENCE/README.md"
cat "$EVIDENCE/README.md"
note "evidence: $EVIDENCE"
if [ "$FAILURES" -eq 0 ]; then
    echo "ALL PASS"
else
    echo "$FAILURES FAILED"
    exit 1
fi
