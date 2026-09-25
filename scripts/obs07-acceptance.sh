#!/bin/bash
# OBS-07's machine half: OBS's sound held to the media clock, through a
# real OBS, checked by what is in the wire.
#
#   scripts/obs07-acceptance.sh
#
# OBS makes its audio on this Mac's clock; the wire takes it on the media
# clock. Until OBS-07 the difference was made up by the engine's ring
# refusing whole 21 ms blocks (and, the other way, sending silence). Three
# runs of at most 45 s of media each (the bench-run rule), 1080p60 with
# the SDI embed carve — the bench's own load:
#
#   A. OBS made to look 77 ppm fast (LUNALUX_OBS_AUDIO_TEST_PPM=+77, the
#      class-248 converter's figure).
#   B. The same, 77 ppm slow.
#   C. The real clocks, no offset, beside what the PTP service says the
#      media clock is doing against this Mac's.
#
# Every run: the engine refuses nothing, nothing is lost or gapped once the
# level is primed, and a capture of wire channels 1-2 is tested sample by
# sample for a break in the tone (wire_probe.py --check-continuity).
#
# What 45 s cannot show is a figure. The sender pulls a video frame of
# audio at a time, so the level is seen through a staircase. The loop's
# integral is held off for its first 20 s, and its natural period is 90 s.
# So at 45 s its estimate (`loop_ppm`) has integrated for about 20 s, a
# fraction of one period, and is still climbing. And over 20 s, OBS's
# lateness looks like a clock: run C, with no offset and the real clocks
# 1-3 ppm apart, has measured anywhere from +53 to -594 ppm of "drift",
# and its loop has read from +19 to -134 ppm (five runs, 2026-09-23/25).
#
# So these runs check only what 45 s can show: that the loop's correction
# leans the right way, fast in A and slow in B. They do not check how far.
# Even the sign is not guaranteed. C's -134 is bigger than the offset, so
# a bad 20 s could flip A. It has held in every recorded run so far
# (A +40 to +52, B -26 to -148, six pairs). If it fails with every
# mechanism check passing, look at C's figure before suspecting the loop.
# A figure check was here until TOOL-04. It read B at -27.4 against a -40
# threshold on a run where every mechanism check passed: it failed by
# construction, not because anything was wrong.
#
# The figure lives in the owner's long run instead, scripts/obs07-soak.sh.
# Its summary gives the loop's estimate beside the measured drift and
# checks the two agree (use --test-ppm 77 to push the offset through a
# real OBS). The runs here were not lengthened: that would be an
# agent-attended run of minutes, which the bench rule keeps to a human.
# "The correction matches the measured drift" is the unit test's result
# (simulated, < 1 ppm) and the soak's.
#
# Every stream goes to 127.0.0.1. If this machine's PTP service is already
# running and locked, it is used as it is; otherwise one is started that
# only *listens* for the grandmaster on $OBS07_IFACE. OBS's configuration
# (obs-websocket, global.ini, user.ini, the plugin's settings) is put back
# on exit.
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
GLOBAL="$OBS_DIR/global.ini"
USER_INI="$OBS_DIR/user.ini"
NAME="LunaLuxObs07Acceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
REGION="$HOME/Library/Caches/LunaLux/ptp-clock.v1"
OUTPUT_NAME="LunaLux 2110 Output"

IFACE="${OBS07_IFACE:-en5}"
DOMAIN="${OBS07_DOMAIN:-127}"
OWN_BENCH_PORT=7850
NODE_PORT=7851
VIDEO_PORT=5214
AUDIO_PORT=$((VIDEO_PORT + 2))
DESTINATION="127.0.0.1:$VIDEO_PORT"
HZ_LEFT=500
HZ_RIGHT=1000
# Media seconds per run, from the output's start. The first figure lands
# at about 36 s.
RUN_SECONDS=42

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="docs/evidence/obs-07-acceptance-$STAMP"
# Per run: a new run must never delete an old one's backups.
WORK="$REPO/build/obs07-acceptance-$STAMP"
mkdir -p "$WORK" "$OUT"
export LUNALUX_CONFIG="$WORK/lunalux.toml"

FAILED=0
note() { echo; echo "==> $*"; }
pass() { echo "    PASS  $*"; }
fail() { echo "    FAIL  $*"; FAILED=1; }
obs() { python3 scripts/obs_request.py "$@"; }

BENCH_PID=""
BENCH_PORT=""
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
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
    wait 2>/dev/null
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    if [ -n "$BENCH_PID" ]; then
        # Our own service's region goes; a stale one set aside comes back.
        rm -f "$REGION"
        [ -f "$WORK/ptp-clock.v1.bak" ] && mv "$WORK/ptp-clock.v1.bak" "$REGION"
    fi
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

# The PTP service's view of this Mac's clock: ppm, or empty.
ptp_ppm() {
    [ -n "$BENCH_PORT" ] || return 0
    curl -s --max-time 3 "http://127.0.0.1:$BENCH_PORT/node-service/v1/ptp" 2>/dev/null \
        | python3 -c 'import json,sys
try:
    d = json.load(sys.stdin)
    print("%.2f" % d["freq_ppm"] if d.get("locked") else "")
except Exception:
    print("")'
}

write_settings() {
    python3 - "$OUTPUT_CONFIG" "$DESTINATION" <<'PY'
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
    "label": "LunaLux OBS-07 Acceptance",
    "send": True,
    "audio": True,
    "audio_destination": "",
    "audio_channels": 2,
    "audio_shape": "sdi-embed",
})
json.dump(settings, open(path, "w"), indent=4)
PY
}

# One run: OBS with the tone, the output on, RUN_SECONDS of media, a
# capture in the middle, the log's figures read at the end.
#   run <label> <test ppm or empty>
run() {
    local label="$1" test_ppm="$2" log="$WORK/$1-obs.log"
    note "$label: ${test_ppm:+test offset $test_ppm ppm, }${RUN_SECONDS} s at 1080p60, SDI embed"
    rm -f "$OBS_DIR/.sentinel/"run_* "$PROGRAM_SDP" 2>/dev/null
    LUNALUX_OBS_AUDIO_TEST_PPM="$test_ppm" /Applications/OBS.app/Contents/MacOS/OBS \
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
        return
    fi
    local started=$SECONDS
    cp "$PROGRAM_SDP" "$OUT/$label.sdp"
    grep -q "L24/48000/16" "$PROGRAM_SDP" && grep -q "a=ptime:0.125" "$PROGRAM_SDP" \
        && pass "SDP: L24/48000/16 at 125 µs ($(grep -m1 -o 'ts-refclk:[^ ]*' "$PROGRAM_SDP"))" \
        || fail "the SDP is not 16ch/125 µs"

    # The capture, once the level is primed and the loop has had a while:
    # 22 s to 32 s in. Analysed after the run, so the run stays inside its
    # 45 s.
    sleep 22
    capture "$AUDIO_PORT" 400000 10 "$WORK/$label-audio.pcap"
    local ptp_before; ptp_before="$(ptp_ppm)"
    while [ $((SECONDS - started)) -lt "$RUN_SECONDS" ]; do sleep 1; done
    local ptp_after; ptp_after="$(ptp_ppm)"
    obs StopOutput "{\"outputName\": \"$OUTPUT_NAME\"}" > /dev/null \
        || fail "obs-websocket could not stop the output"
    echo "    output stopped after $((SECONDS - started)) s"
    sleep 2
    stop_obs
    grep -E "\[lunalux\]" "$log" > "$OUT/$label-lunalux.log"

    python3 scripts/wire_probe.py --check-continuity "$WORK/$label-audio.pcap" --channels 16 \
        --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" > "$OUT/$label-continuity.txt" 2>&1
    local status=$?
    sed 's/^/    /' "$OUT/$label-continuity.txt"
    [ "$status" = 0 ] && pass "captured: the tone on wire 1-2 is unbroken" \
        || fail "captured: the tone on the wire breaks"

    grep -E "\[lunalux\] (audio clock|audio ended|TEST)" "$log" | sed 's/^.*\[lunalux\]/    [lunalux]/'
    local line; line="$(grep '\[lunalux\] audio clock over the run' "$log" | tail -1)"
    local summary; summary="$(grep '\[lunalux\] audio ended' "$log" | tail -1)"
    if [ -z "$line" ]; then
        fail "no whole-run audio-clock line in the log"
        return
    fi
    local drift correction gaps lost dropped loop
    drift="$(echo "$line" | sed -n 's/.*drift_ppm=\([-+0-9.]*\).*/\1/p')"
    loop="$(echo "$line" | sed -n 's/.*loop_ppm=\([-+0-9.]*\).*/\1/p')"
    correction="$(echo "$line" | sed -n 's/.*correction_ppm=\([-+0-9.]*\).*/\1/p')"
    gaps="$(echo "$line" | sed -n 's/.* gaps=\([0-9]*\).*/\1/p')"
    lost="$(echo "$line" | sed -n 's/.* lost=\([0-9]*\).*/\1/p')"
    dropped="$(echo "$summary" | sed -n 's/.*, dropped \([0-9]*\),.*/\1/p')"
    echo "    over the run: drift $drift ppm, correction $correction ppm, the loop's estimate now $loop ppm${ptp_before:+ | PTP service, media clock vs this Mac: $ptp_before then $ptp_after ppm}"
    echo "$label drift=$drift correction=$correction loop=$loop ptp=${ptp_before}..${ptp_after} gaps=$gaps lost=$lost dropped=$dropped" >> "$OUT/figures.txt"
    eval "DRIFT_$label=$loop"

    [ "${dropped:-x}" = 0 ] && pass "the engine refused nothing (dropped 0)" \
        || fail "the engine refused ${dropped:-?} frames"
    [ "${gaps:-x}" = 0 ] && [ "${lost:-x}" = 0 ] && pass "no gaps and nothing lost once primed" \
        || fail "gaps ${gaps:-?}, lost ${lost:-?}"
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
strings "$OBS_DIR/plugins/lunalux-obs.plugin/Contents/MacOS/lunalux-obs" \
    | grep -q "LUNALUX_OBS_AUDIO_TEST_PPM" \
    || { echo "error: the installed plugin predates OBS-07. Run scripts/dev-install.sh." >&2; exit 1; }

# This machine's PTP service: use a running one, or start our own.
for port in ${OBS07_BENCH_PORT:-} 7810 7840 7800; do
    if curl -s --max-time 2 "http://127.0.0.1:$port/node-service/v1/ptp" 2>/dev/null \
        | grep -q '"locked":true'; then
        BENCH_PORT=$port
        break
    fi
done
if [ -n "$BENCH_PORT" ]; then
    echo "PTP: this machine's service is locked (Bench on :$BENCH_PORT); using it as it is"
else
    BENCH="$ENGINE/target/release/lunalux-bench"
    if pgrep -f lunalux-bench > /dev/null; then
        echo "error: a Bench is running but its PTP service is not locked (or not on a port" >&2
        echo "       this tried). Set OBS07_BENCH_PORT, lock it, or quit it." >&2
        exit 1
    fi
    if [ ! -x "$BENCH" ] || ! "$BENCH" --print-settings 2>/dev/null | grep -q '^\[ptp\]'; then
        echo "error: need a lunalux-bench with the PTP service (PTP-03+) at $BENCH" >&2
        exit 1
    fi
    [ -e "$REGION" ] && mv "$REGION" "$WORK/ptp-clock.v1.bak"
    cat > "$LUNALUX_CONFIG" <<EOF
version = 1

[network]
interface = "$IFACE"

[ptp]
enabled = true
interface = "$IFACE"
domain = $DOMAIN

[bench]
port = $OWN_BENCH_PORT
results = "$WORK/results"

[node]
port = $NODE_PORT
EOF
    "$BENCH" --config "$LUNALUX_CONFIG" > "$WORK/bench.log" 2>&1 &
    BENCH_PID=$!
    BENCH_PORT=$OWN_BENCH_PORT
    for _ in $(seq 1 30); do
        sleep 1
        curl -s --max-time 3 "http://127.0.0.1:$BENCH_PORT/node-service/v1/ptp" 2>/dev/null \
            | grep -q '"locked":true' && break
    done
    [ -n "$(ptp_ppm)" ] && echo "PTP: started a service; locked on $IFACE, domain $DOMAIN" \
        || { echo "PTP: not locked — the runs go on the system clock (localmac)"; BENCH_PORT=""; }
fi
echo "plugin:   $(stat -f '%Sm' "$OBS_DIR/plugins/lunalux-obs.plugin/Contents/MacOS/lunalux-obs")"
echo "evidence: $OUT"

# ----------------------------------------------------------------- setup
owner_config_save || exit 1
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
# Longer than a run, so the media source never loops inside one — a loop
# point is OBS's own seam, not ours, and would read as a break.
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds 90 \
    --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" | sed 's/^/    /'
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size 1920x1080 \
    --source-name "Bars" --scene-name "Program" > /dev/null
write_settings

# ----------------------------------------------------------------- runs
DRIFT_A=""; DRIFT_B=""; DRIFT_C=""
# OBS07_ONLY=C runs just that one (a look at the loop, not the acceptance).
ONLY="${OBS07_ONLY:-ABC}"
case "$ONLY" in *A*) run A +77 ;; esac
case "$ONLY" in *B*) run B -77 ;; esac
case "$ONLY" in *C*) run C "" ;; esac
[ "$ONLY" != ABC ] && { echo; echo "(OBS07_ONLY=$ONLY: a partial run, not the acceptance)"; exit "$FAILED"; }

note "the loop's correction leans the right way (the sign only; see the header)"
python3 - "${DRIFT_A:-nan}" "${DRIFT_B:-nan}" "${DRIFT_C:-nan}" <<'PY'
import sys
a, b, c = (float(x) for x in sys.argv[1:4])
checks = [
    ("the loop corrects OBS as fast in A (+77 offset)", a > 0.0, f"{a:+.1f} ppm"),
    ("the loop corrects OBS as slow in B (-77 offset)", b < 0.0, f"{b:+.1f} ppm"),
]
bad = False
for what, ok, figure in checks:
    print(f"    {'PASS' if ok else 'FAIL'}  {what}: {figure}")
    bad = bad or not ok
print(f"    (informational, ~20 s of integration: A - B {a - b:.1f} of 154 ppm; "
      f"C, the real clocks, {c:+.1f} ppm. The figure is the soak's.)")
sys.exit(1 if bad else 0)
PY
[ $? = 0 ] || FAILED=1

cp "$WORK/bench.log" "$OUT/bench.log" 2>/dev/null
echo
if [ "$FAILED" = 0 ]; then
    echo "OBS-07 machine half: ALL PASS  (evidence: $OUT)"
else
    echo "OBS-07 machine half: FAILURES above  (evidence: $OUT)"
fi
exit "$FAILED"
