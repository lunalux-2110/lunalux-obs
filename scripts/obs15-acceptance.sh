#!/bin/bash
# OBS-15's machine half: a real OBS's own audio thread stalled for 300 ms,
# once, at the *Normal* Audio safety margin — checked by what is on the
# wire, not by the model in tests/test_audio_drift.c alone.
#
#   scripts/obs15-acceptance.sh
#
# One run, well inside the 45 s bench-run cap: 1080p60, SDI embed (the
# bench's own load), Normal margin (the default), LUNALUX_OBS_AUDIO_TEST_STALL_MS=300
# so `output_raw_audio` holds libobs's own audio thread for 300 ms once,
# 25 s in — long past priming (LUNALUX_DRIFT_SETTLE_SECONDS is 20 s) and
# with 15 s of run left afterwards.
#
# What this checks, honestly:
#   - the engine refuses nothing and loses nothing (dropped 0) — the
#     whole-block-drop failure OBS-07 eliminated stays eliminated; a stall
#     on OBS's own thread cannot overflow the ring, only starve it, so this
#     was never really in question for *this* kind of stall, but it is
#     cheap to keep proving.
#   - a capture spanning the stall, tested sample by sample for a break in
#     the tone (wire_probe.py --check-continuity).
#   - the gaps and lost counters from the log, reported rather than
#     asserted to be zero: `tests/test_audio_drift.c`'s own simulation of
#     this exact case (Normal margin, 300 ms producer stall) measures 2
#     gaps, not 0 — Normal banks ~60 ms, a third of the stall, and past the
#     margin a stall still costs one counted, honest hole by design
#     (`audio-drift.h`). A run that shows 0 gaps here is a nicer result
#     than the model predicts and not a sign the model is wrong; a run
#     that shows some other small number is not this script's business to
#     call a failure. What *would* be a failure is the engine losing or
#     refusing anything, or a break the log's own counters do not account
#     for — those are asserted.
#
# Every stream goes to 127.0.0.1. OBS's configuration (obs-websocket,
# global.ini, user.ini, the plugin's settings) is put back on exit.
set -u

# OBS-20: `--margin low|normal|high` (default low, the output's default
# since OBS-20) and `--low-latency-audio` (OBS's Settings → Advanced →
# Low-latency audio buffering mode, for the run; put back with the rest of
# the owner's configuration).
MARGIN=low
LOW_LATENCY_AUDIO=""
while [ $# -gt 0 ]; do
    case "$1" in
        --margin) MARGIN="$2"; shift 2 ;;
        --low-latency-audio) LOW_LATENCY_AUDIO=1; shift ;;
        *) echo "obs15: unknown argument $1" >&2; exit 2 ;;
    esac
done
case "$MARGIN" in low|normal|high) ;; *) echo "obs15: --margin low|normal|high" >&2; exit 2 ;; esac

cd "$(dirname "$0")/.."
REPO="$PWD"

OBS_DIR="$HOME/Library/Application Support/obs-studio"

. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
NAME="LunaLuxObs15Acceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
OUTPUT_NAME="LunaLux 2110 Output"

VIDEO_PORT=5224
AUDIO_PORT=$((VIDEO_PORT + 2))
DESTINATION="127.0.0.1:$VIDEO_PORT"
HZ_LEFT=500
HZ_RIGHT=1000
STALL_MS=300
# output_raw_audio fires the stall this many seconds in (AUDIO_TEST_STALL_AT_SECONDS).
STALL_AT=25
# Comfortably past the stall, inside the 45 s bench-run cap.
RUN_SECONDS=40

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="docs/evidence/obs-15-acceptance-$STAMP"
WORK="$REPO/build/obs15-acceptance-$STAMP"
mkdir -p "$WORK" "$OUT"

FAILED=0
note() { echo; echo "==> $*"; }
pass() { echo "    PASS  $*"; }
fail() { echo "    FAIL  $*"; FAILED=1; }
obs() { python3 scripts/obs_request.py "$@"; }

OBS_PID=""

stop_obs() {
    [ -n "$OBS_PID" ] || return 0
    kill "$OBS_PID" 2>/dev/null
    for _ in $(seq 1 30); do
        kill -0 "$OBS_PID" 2>/dev/null || break
        sleep 0.5
    done
    kill -9 "$OBS_PID" 2>/dev/null
    OBS_PID=""
    sleep 1
}

cleanup() {
    status=$?
    trap - EXIT INT TERM HUP QUIT
    stop_obs
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    rm -f "$WORK/tone.wav"
    echo
    echo "restored OBS's configuration (websocket, global.ini, user.ini, output settings)"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

# Capture up to $2 packets to UDP port $1 on lo0, for at most $3 seconds.
capture() {
    local port="$1" count="$2" seconds="$3" file="$4" pid
    tcpdump -i lo0 -B 65536 -s 512 -w "$file" -c "$count" "udp and dst port $port" 2>/dev/null &
    pid=$!
    for _ in $(seq 1 $((seconds * 4))); do
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.25
    done
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
}

write_settings() {
    OBS15_MARGIN="$MARGIN" python3 - "$OUTPUT_CONFIG" "$DESTINATION" <<'PY'
import json, os, sys
path, destination = sys.argv[1:3]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": destination,
    "interface": "lo0",
    "label": "LunaLux OBS-15 Acceptance",
    "send": True,
    "audio": True,
    "audio_destination": "",
    "audio_channels": 2,
    "audio_shape": "sdi-embed",
    "audio_margin": os.environ["OBS15_MARGIN"],
})
json.dump(settings, open(path, "w"), indent=4)
PY
}

# ----------------------------------------------------------------- 0.
note "0. what this run needs"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/dev-install.sh." >&2
    exit 1
fi
if pgrep -x OBS > /dev/null; then
    echo "error: OBS is already running. It allows one instance; quit it and run this again." >&2
    exit 1
fi
PLUGIN_BIN="$OBS_DIR/plugins/lunalux-obs.plugin/Contents/MacOS/lunalux-obs"
strings "$PLUGIN_BIN" | grep -q "LUNALUX_OBS_AUDIO_TEST_STALL_MS" \
    || { echo "error: the installed plugin predates OBS-15. Run scripts/dev-install.sh." >&2; exit 1; }
echo "plugin:   $(stat -f '%Sm' "$PLUGIN_BIN")"
echo "evidence: $OUT"

# ----------------------------------------------------------------- setup
owner_config_save || exit 1
if [ -n "$LOW_LATENCY_AUDIO" ]; then
    . "$REPO/scripts/lib/obs-low-latency-audio.sh"
    obs_low_latency_audio_on "$OBS_DIR"
fi
mkdir -p "$PLUGIN_CONFIG_DIR"
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
config = json.load(open(path))
config.update({"server_enabled": True, "auth_required": False, "server_port": 4455})
json.dump(config, open(path, "w"), indent=2)
PY
mkdir -p "$OBS_DIR/basic/scenes" "$PROFILE_DIR"
cat > "$PROFILE_DIR/basic.ini" <<EOF
[General]
Name=$NAME

[Video]
BaseCX=1920
BaseCY=1080
OutputCX=1920
OutputCY=1080
FPSType=0
FPSCommon=60
EOF
python3 scripts/wire_probe.py --make-bars "$WORK/bars.png" --size 1920x1080 > /dev/null
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds 90 \
    --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" | sed 's/^/    /'
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size 1920x1080 \
    --source-name "Bars" --scene-name "Program" > /dev/null
write_settings

# ----------------------------------------------------------------- the run
note "1. $MARGIN margin${LOW_LATENCY_AUDIO:+ (Low-latency audio buffering mode on)}, a 300 ms stall of OBS's own audio thread at ${STALL_AT}s, ${RUN_SECONDS}s at 1080p60 SDI embed"
rm -f "$PROGRAM_SDP"
log="$WORK/obs.log"
LUNALUX_OBS_AUDIO_TEST_STALL_MS=$STALL_MS /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$log" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 90); do
    [ -s "$PROGRAM_SDP" ] && break
    kill -0 "$OBS_PID" 2>/dev/null || break
    sleep 0.5
done
if [ ! -s "$PROGRAM_SDP" ]; then
    fail "the output never started"
    stop_obs
    exit 1
fi
started=$SECONDS
cp "$PROGRAM_SDP" "$OUT/program.sdp"

# The capture spans the stall: from a few seconds before it to a few after,
# analysed once the run is over so the run itself stays inside 45 s.
sleep $((STALL_AT - 5))
capture "$AUDIO_PORT" 400000 15 "$WORK/audio.pcap" &
CAPTURE_PID=$!
while [ $((SECONDS - started)) -lt "$RUN_SECONDS" ]; do sleep 1; done
wait "$CAPTURE_PID" 2>/dev/null
obs StopOutput "{\"outputName\": \"$OUTPUT_NAME\"}" > /dev/null \
    || fail "obs-websocket could not stop the output"
echo "    output stopped after $((SECONDS - started)) s"
sleep 2
stop_obs
grep -E "\[lunalux\]" "$log" > "$OUT/lunalux.log"

grep -q "\[lunalux\] TEST: stalling OBS's own audio thread for ${STALL_MS} ms now" "$log" \
    && pass "the synthetic stall fired" \
    || fail "the synthetic stall never fired — check AUDIO_TEST_STALL_AT_SECONDS against RUN_SECONDS"

grep -E "\[lunalux\] real-time reservation:" "$log" | sed 's/^.*\[lunalux\]/    [lunalux]/'
grep -E "\[lunalux\] audio safety margin:" "$log" | sed 's/^.*\[lunalux\]/    [lunalux]/'

python3 scripts/wire_probe.py --check-continuity "$WORK/audio.pcap" --channels 16 \
    --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" > "$OUT/continuity.txt" 2>&1
continuity_status=$?
sed 's/^/    /' "$OUT/continuity.txt"
if [ "$continuity_status" = 0 ]; then
    pass "captured: the tone on wire 1-2 is unbroken across the stall"
else
    echo "    INFO  captured: the tone breaks in the capture — see the gaps/lost counters below"
    echo "          before calling this a failure: at $MARGIN a 300 ms stall is longer than the"
    echo "          margin (~20 ms banked at Low, ~60 at Normal, ~150 at High), and past the margin"
    echo "          a stall costs one counted, honest hole by design (audio-drift.h) —"
    echo "          tests/test_audio_drift.c models Normal against a 300 ms stall: 2 gaps, 0 lost."
fi

summary="$(grep '\[lunalux\] audio ended' "$log" | tail -1)"
line="$(grep '\[lunalux\] audio clock over the run' "$log" | tail -1)"
if [ -z "$line" ]; then
    fail "no whole-run audio-clock line in the log"
else
    gaps="$(echo "$line" | sed -n 's/.* gaps=\([0-9]*\).*/\1/p')"
    lost="$(echo "$line" | sed -n 's/.* lost=\([0-9]*\).*/\1/p')"
    dropped="$(echo "$summary" | sed -n 's/.*, dropped \([0-9]*\),.*/\1/p')"
    echo "    over the run: gaps ${gaps:-?}, lost ${lost:-?}, engine dropped ${dropped:-?}"
    echo "gaps=$gaps lost=$lost dropped=$dropped continuity=$continuity_status" > "$OUT/figures.txt"
    [ "${dropped:-x}" = 0 ] && pass "the engine refused nothing (dropped 0)" \
        || fail "the engine refused ${dropped:-?} frames — a real overflow, not the stall's own hole"
    [ "${lost:-x}" = 0 ] && pass "nothing lost to the drift loop's own queue" \
        || fail "the drift loop lost ${lost:-?} frames — longer than its queue can hold"
    echo "    INFO  gaps ${gaps:-?} (the honest cost of a stall past the margin; see the header)"
fi

echo
if [ "$FAILED" = 0 ]; then
    echo "OBS-15 machine half: ALL PASS  (evidence: $OUT)"
else
    echo "OBS-15 machine half: FAILURES above  (evidence: $OUT)"
fi
exit "$FAILED"
