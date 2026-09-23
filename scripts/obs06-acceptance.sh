#!/bin/bash
# OBS-06's machine half: the sound is on the wire, and a resolution change
# does not kill the output.
#
#   scripts/obs06-acceptance.sh
#
# OBS-05's acceptance proved the *SDP* said 16ch/125 µs on a PTP clock. The
# 2026-09-23 bench then found the wire saying exactly that for hours with
# every sample zero — the OBS it ran had no audio source in its scene — and
# found that a 720p30 -> 1080p60 change left the output sending nothing
# until OBS itself was restarted. So this run checks what is *in* the wire,
# from a capture, and drives the resolution change through a real OBS:
#
#   A. SDI embed: a stereo test tone (500 Hz left, 1 kHz right) is on wire
#      channels 1 and 2 and channels 3-16 are exact silence; the SDP says
#      L24/48000/16 at ptime 0.125 on ts-refclk:ptp.
#   B. SDI embed, every pair: left on every odd channel, right on every
#      even one, bit for bit.
#   C. The 30 fps canvas is named in the log before any converter refuses
#      it — and not named at 60.
#   D. Resolution change: stop the output, change the canvas 720p30 ->
#      1080p60, start it — frames flow, and no "Bad scale conversion type".
#   E. Silence is said out loud: mute the tone and the log says the
#      programme is digital silence; unmute and it says the sound is back.
#
# It never touches live hardware: every stream goes to 127.0.0.1. The PTP
# service it starts only *listens* for the grandmaster on $OBS06_IFACE.
# The user's OBS configuration — obs-websocket's config, global.ini,
# user.ini and the plugin's own settings — is put back on exit.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
GLOBAL="$OBS_DIR/global.ini"
# OBS 32 keeps the current collection and profile here, not in global.ini.
USER_INI="$OBS_DIR/user.ini"
NAME="LunaLuxObs06Acceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
REGION="$HOME/Library/Caches/LunaLux/ptp-clock.v1"
OUTPUT_NAME="LunaLux 2110 Output"

IFACE="${OBS06_IFACE:-en5}"
DOMAIN="${OBS06_DOMAIN:-127}"
BENCH_PORT=7840
NODE_PORT=7841
VIDEO_PORT=5204
AUDIO_PORT=$((VIDEO_PORT + 2))
DESTINATION="127.0.0.1:$VIDEO_PORT"
HZ_LEFT=500
HZ_RIGHT=1000

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="docs/evidence/obs-06-audio-embed-$STAMP"
WORK="$REPO/build/obs06-acceptance"
rm -rf "$WORK"; mkdir -p "$WORK" "$OUT"
export LUNALUX_CONFIG="$WORK/lunalux.toml"

FAILED=0
note() { echo; echo "==> $*"; }
pass() { echo "    PASS  $*"; }
fail() { echo "    FAIL  $*"; FAILED=1; }
obs() { python3 scripts/obs_request.py "$@"; }

BENCH_PID=""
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
    trap - EXIT INT TERM HUP QUIT
    stop_obs
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
    wait 2>/dev/null
    [ -f "$WORK/websocket-config.bak" ] && cp "$WORK/websocket-config.bak" "$WS_CONFIG"
    [ -f "$WORK/global.ini.bak" ] && cp "$WORK/global.ini.bak" "$GLOBAL"
    [ -f "$WORK/user.ini.bak" ] && cp "$WORK/user.ini.bak" "$USER_INI"
    if [ -f "$WORK/output.json.bak" ]; then
        cp "$WORK/output.json.bak" "$OUTPUT_CONFIG"
    else
        rm -f "$OUTPUT_CONFIG"
    fi
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    # Our service's region goes; a stale one we set aside comes back.
    rm -f "$REGION"
    [ -f "$WORK/ptp-clock.v1.bak" ] && mv "$WORK/ptp-clock.v1.bak" "$REGION"
    echo
    echo "restored OBS's configuration (websocket, global.ini, user.ini, output settings)"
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

packets_in() { # packets in a pcap: (size - 24) is not enough, so ask tcpdump
    tcpdump -r "$1" 2>/dev/null | wc -l | tr -d ' '
}

write_settings() { # write_settings <shape>
    python3 - "$OUTPUT_CONFIG" "$DESTINATION" "$1" <<'PY'
import json, os, sys
path, destination, shape = sys.argv[1:4]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": destination,
    "interface": "lo0",
    "label": "LunaLux OBS-06 Acceptance",
    "send": True,
    "audio": True,
    "audio_destination": "",
    "audio_channels": 2,
    "audio_shape": shape,
})
json.dump(settings, open(path, "w"), indent=4)
print(f"    output settings: {destination} on lo0, shape={shape}")
PY
}

launch_obs() {
    rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
    rm -f "$PROGRAM_SDP"
    /Applications/OBS.app/Contents/MacOS/OBS \
        --collection "$NAME" --profile "$NAME" --scene "Program" \
        --disable-updater --disable-shutdown-check \
        >> "$WORK/obs.log" 2>&1 &
    OBS_PID=$!
    for _ in $(seq 1 90); do
        [ -s "$PROGRAM_SDP" ] && break
        kill -0 "$OBS_PID" 2>/dev/null || break
        sleep 0.5
    done
    # The tone's media source has to open and fill the mix.
    sleep 3
}

# ----------------------------------------------------------------- 0.
note "0. what this run needs"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/build.sh && scripts/dev-install.sh." >&2
    exit 1
fi
if pgrep -x OBS > /dev/null; then
    echo "error: OBS is already running. It allows one instance; quit it and run this again." >&2
    exit 1
fi
BENCH="$ENGINE/target/release/lunalux-bench"
if [ ! -x "$BENCH" ] || ! "$BENCH" --print-settings 2>/dev/null | grep -q '^\[ptp\]'; then
    echo "error: need a lunalux-bench with the PTP service (PTP-03+) at $BENCH" >&2
    echo "       cargo build --release -p lunalux-bench in $ENGINE" >&2
    exit 1
fi
if [ -e "$REGION" ]; then
    if pgrep -f lunalux-bench > /dev/null; then
        echo "error: a LunaLux PTP service is running here. Quit that Bench and run this again." >&2
        exit 1
    fi
    # Left by a Bench that is no longer running: stale, and set aside
    # rather than deleted — it goes back where it was on exit.
    mv "$REGION" "$WORK/ptp-clock.v1.bak"
    echo "set aside a stale PTP region (no Bench is running); restored on exit"
fi
echo "plugin:   $(stat -f '%Sm' "$OBS_DIR/plugins/lunalux-obs.plugin/Contents/MacOS/lunalux-obs")"
echo "evidence: $OUT"

# ----------------------------------------------------------------- setup
cp "$WS_CONFIG" "$WORK/websocket-config.bak"
cp "$GLOBAL" "$WORK/global.ini.bak"
[ -f "$USER_INI" ] && cp "$USER_INI" "$WORK/user.ini.bak"
[ -f "$OUTPUT_CONFIG" ] && cp "$OUTPUT_CONFIG" "$WORK/output.json.bak"
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
config = json.load(open(path))
config.update({"server_enabled": True, "auth_required": False, "server_port": 4455})
json.dump(config, open(path, "w"), indent=2)
PY
mkdir -p "$OBS_DIR/basic/scenes" "$PROFILE_DIR" "$PLUGIN_CONFIG_DIR"
cat > "$PROFILE_DIR/basic.ini" <<EOF
[General]
Name=$NAME

[Video]
BaseCX=1280
BaseCY=720
OutputCX=1280
OutputCY=720
FPSType=0
FPSCommon=30
EOF
python3 scripts/wire_probe.py --make-bars "$WORK/bars.png" --size 1280x720 > /dev/null
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds 60 \
    --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" | sed 's/^/    /'
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size 1280x720 \
    --source-name "Bars" --scene-name "Program" > /dev/null

note "the machine's PTP service"
cat > "$LUNALUX_CONFIG" <<EOF
version = 1

[network]
interface = "$IFACE"

[ptp]
enabled = true
interface = "$IFACE"
domain = $DOMAIN

[bench]
port = $BENCH_PORT
results = "$WORK/results"

[node]
port = $NODE_PORT
EOF
"$BENCH" --config "$LUNALUX_CONFIG" > "$WORK/bench.log" 2>&1 &
BENCH_PID=$!
LOCKED=0
for _ in $(seq 1 30); do
    sleep 1
    kill -0 "$BENCH_PID" 2>/dev/null || break
    curl -s --max-time 3 "http://127.0.0.1:$BENCH_PORT/node-service/v1/ptp" 2>/dev/null \
        | grep -q '"locked":true' && { LOCKED=1; break; }
done
[ "$LOCKED" = 1 ] && pass "locked on $IFACE, domain $DOMAIN" \
    || fail "the PTP service never locked — is the grandmaster on $IFACE, domain $DOMAIN?"

# ----------------------------------------------------------------- A.
note "A. SDI embed: the programme on wire 1-2, silence on 3-16"
write_settings "sdi-embed"
launch_obs
if [ -s "$PROGRAM_SDP" ]; then
    cp "$PROGRAM_SDP" "$OUT/A-embed.sdp"
    grep -q "L24/48000/16" "$PROGRAM_SDP" && grep -q "a=ptime:0.125" "$PROGRAM_SDP" \
        && pass "the SDP says L24/48000/16 at 125 µs" \
        || fail "the SDP is not 16ch/125 µs"
    grep -q "ts-refclk:ptp=" "$PROGRAM_SDP" \
        && pass "on the machine's PTP clock ($(grep -m1 -o 'ptp=[^ ]*' "$PROGRAM_SDP"))" \
        || fail "the SDP does not declare ts-refclk:ptp"
    capture "$AUDIO_PORT" 16000 4 "$WORK/A-audio.pcap"
    python3 scripts/wire_probe.py --check-embed "$WORK/A-audio.pcap" --mapping first-pair \
        --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" > "$OUT/A-wire.txt"
    STATUS=$?
    sed 's/^/    /' "$OUT/A-wire.txt"
    [ "$STATUS" = 0 ] && pass "captured: the tone is on wire 1-2 and 3-16 are silent" \
        || fail "captured: the first-pair carve is not what is on the wire"
else
    fail "the output never started"
fi

note "C. the 30 fps canvas is named before a converter refuses it"
grep -q "the canvas is 30 fps" "$WORK/obs.log" \
    && pass "the log names 30 fps and says to use 60" \
    || fail "nothing in the log says a converter refuses 30 fps"
stop_obs

# ----------------------------------------------------------------- B.
note "B. SDI embed, every pair: left on every odd channel, right on every even"
write_settings "sdi-embed-every-pair"
launch_obs
if [ -s "$PROGRAM_SDP" ]; then
    cp "$PROGRAM_SDP" "$OUT/B-every-pair.sdp"
    capture "$AUDIO_PORT" 16000 4 "$WORK/B-audio.pcap"
    python3 scripts/wire_probe.py --check-embed "$WORK/B-audio.pcap" --mapping every-pair \
        --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" > "$OUT/B-wire.txt"
    STATUS=$?
    sed 's/^/    /' "$OUT/B-wire.txt"
    [ "$STATUS" = 0 ] && pass "captured: the programme is on all eight pairs" \
        || fail "captured: the every-pair carve is not what is on the wire"
else
    fail "the output never started"
fi

# ----------------------------------------------------------------- D.
note "D. a resolution change, 720p30 -> 1080p60, and the output survives it"
obs StopOutput "{\"outputName\": \"$OUTPUT_NAME\"}" > /dev/null \
    || fail "obs-websocket could not stop the output"
sleep 1
MARK=$(wc -l < "$WORK/obs.log")
obs SetVideoSettings '{"baseWidth": 1920, "baseHeight": 1080, "outputWidth": 1920,
    "outputHeight": 1080, "fpsNumerator": 60, "fpsDenominator": 1}' > /dev/null \
    && pass "the canvas is now 1920x1080 at 60 — OBS rebuilt its video" \
    || fail "OBS would not change the canvas"
sleep 2
obs StartOutput "{\"outputName\": \"$OUTPUT_NAME\"}" > /dev/null \
    || fail "obs-websocket could not start the output"
sleep 3
capture "$VIDEO_PORT" 20000 3 "$WORK/D-video.pcap"
VIDEO_PACKETS=$(packets_in "$WORK/D-video.pcap")
cp "$PROGRAM_SDP" "$OUT/D-after-res-change.sdp" 2>/dev/null
AFTER="$(tail -n +"$((MARK + 1))" "$WORK/obs.log")"
echo "$AFTER" | grep -E "\[lunalux\] sending|video_input_init" | sed 's/^/    /'
if echo "$AFTER" | grep -q "Bad scale conversion type"; then
    fail "libobs logged \"Bad scale conversion type\" after the change"
else
    pass "no \"Bad scale conversion type\""
fi
echo "$AFTER" | grep -q "sending 1920x1080 @ 60/1" \
    && pass "the output restarted at 1920x1080 @ 60" \
    || fail "the output did not restart at the new canvas"
[ "${VIDEO_PACKETS:-0}" -gt 1000 ] \
    && pass "$VIDEO_PACKETS video packets on the wire in 3 s" \
    || fail "only ${VIDEO_PACKETS:-0} video packets on the wire in 3 s — the output is not sending"
echo "$AFTER" | grep -q "the canvas is 30 fps" \
    && fail "the 30 fps warning fired at 60 fps" \
    || pass "no 30 fps warning at 60"

# ----------------------------------------------------------------- E.
note "E. silence is said out loud"
MARK=$(wc -l < "$WORK/obs.log")
obs SetInputMute '{"inputName": "Tone", "inputMuted": true}' > /dev/null \
    || fail "could not mute the tone"
echo "    muted the tone; waiting out the 10 s the warning allows a pause"
sleep 13
capture "$AUDIO_PORT" 8000 3 "$WORK/E-audio.pcap"
python3 scripts/wire_probe.py --check-embed "$WORK/E-audio.pcap" --mapping every-pair \
    --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" > "$OUT/E-wire-muted.txt"
grep -q "wire  1:   silent" "$OUT/E-wire-muted.txt" \
    && pass "captured: the wire really is silent" \
    || fail "captured: the wire is not silent with the only source muted"
tail -n +"$((MARK + 1))" "$WORK/obs.log" | grep -q "programme audio has been digital silence" \
    && pass "the log says the programme is digital silence" \
    || fail "nothing said the programme went silent"
obs SetInputMute '{"inputName": "Tone", "inputMuted": false}' > /dev/null
sleep 2
tail -n +"$((MARK + 1))" "$WORK/obs.log" | grep -q "programme audio has sound again" \
    && pass "and says so when the sound comes back" \
    || fail "nothing said the sound came back"

obs StopOutput "{\"outputName\": \"$OUTPUT_NAME\"}" > /dev/null
sleep 1
grep -E "\[lunalux\] (transmission|audio) ended" "$WORK/obs.log" | tail -2 | sed 's/^/    /'
LAST_FRAMES=$(grep "transmission ended" "$WORK/obs.log" | tail -1 \
    | sed -n 's/.*frames from OBS \([0-9]*\).*/\1/p')
[ "${LAST_FRAMES:-0}" -gt 0 ] \
    && pass "the post-change transmission ended with $LAST_FRAMES frames from OBS" \
    || fail "the post-change transmission took no frames from OBS"

stop_obs
grep -E "\[lunalux\]|video_input_init" "$WORK/obs.log" > "$OUT/obs-lunalux.log"
cp "$WORK/bench.log" "$OUT/bench.log" 2>/dev/null

echo
if [ "$FAILED" = 0 ]; then
    echo "OBS-06 machine half: ALL PASS  (evidence: $OUT)"
else
    echo "OBS-06 machine half: FAILURES above  (evidence: $OUT)"
fi
exit "$FAILED"
