#!/bin/bash
# OBS-06 — does OBS's audio come out the converter's SDI, and on which pair?
#
#   bash scripts/obs06-embed-check.sh [group] [iface]
#
# Yours, at the bench. No agent is waiting on it; take as long as you like
# at each question.
#
# Why this replaces obs05-embed-check.sh: that one listened to whatever the
# running OBS was playing. At the 2026-09-23 bench that OBS had no audio
# source at all (an acceptance script had left it on an empty scene
# collection), so the wire carried the right shape, on the right clock, of
# pure silence — and nobody could tell the path from the programme. This
# one brings its own programme: a test tone, **500 Hz (low) on the left and
# 1 kHz (high) on the right**, so there is always something to hear and you
# can tell left from right by pitch.
#
# Two listens:
#
#   1. EVERY PAIR — the tone on all eight pairs. The go/no-go: if you hear
#      it anywhere on SDI 1, OBS audio embeds.
#   2. FIRST PAIR — the tone on wire channels 1-2 only (the standard SDI
#      embed carve). Where you hear it answers the channel-map question the
#      AUD-01 ident could not: SDI 1-2 means no offset, SDI 3-4 means +2,
#      nowhere means the converter drops wire 1-2.
#
# Before you start:
#   - LunaLux Bench running with PTP on and locked (PTP clock tab).
#   - OBS quit — this starts its own, with the tone, at 1920x1080 60 fps.
#   - A monitor on the converter's SDI 1 output that shows its audio.
#
# It resets SDI 1's receivers at the start, unpatches them at the end, and
# puts your OBS configuration back (global.ini, user.ini, the output's
# settings) however it exits.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
REPO="$PWD"

GROUP="${1:-239.21.10.5}"
IFACE="${2:-en5}"
BOX="${OBS06_BOX:-http://10.0.0.2:8090}"
CONN="$BOX/x-nmos/connection/v1.1/single/receivers"
VID=15ca603c-a351-5d90-86c0-8d965fe6110b   # SDI 1
AUD=80f27354-3665-54d1-a157-ec3c6337db28   # SDI 1/Audio
PATCHER="${OBS06_PATCH:-../lunalux-engine/scripts/ptp02-patch.py}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
GLOBAL="$OBS_DIR/global.ini"
USER_INI="$OBS_DIR/user.ini"
NAME="LunaLuxEmbedEars"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
REGION="$HOME/Library/Caches/LunaLux/ptp-clock.v1"

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="docs/evidence/obs-06-ears-$STAMP"
WORK="$REPO/build/obs06-ears"
rm -rf "$WORK"; mkdir -p "$WORK" "$OUT"
ANSWERS="$OUT/answers.md"

say() { echo; echo "==> $*"; }
OBS_PID=""

unpatch() {
    for id in "$VID" "$AUD"; do
        curl -s --max-time 8 -X PATCH -H 'Content-Type: application/json' \
            -d '{"master_enable": false, "activation": {"mode": "activate_immediate"}}' \
            "$CONN/$id/staged" > /dev/null || true
    done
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

restore() {
    trap - EXIT INT TERM HUP QUIT
    echo
    echo "==> putting everything back"
    unpatch
    echo "    SDI 1 and SDI 1/Audio unpatched"
    stop_obs
    [ -f "$WORK/global.ini.bak" ] && cp "$WORK/global.ini.bak" "$GLOBAL"
    [ -f "$WORK/user.ini.bak" ] && cp "$WORK/user.ini.bak" "$USER_INI"
    if [ -f "$WORK/output.json.bak" ]; then
        cp "$WORK/output.json.bak" "$OUTPUT_CONFIG"
    else
        rm -f "$OUTPUT_CONFIG"
    fi
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    [ -f "$WORK/obs.log" ] && grep "\[lunalux\]" "$WORK/obs.log" > "$OUT/obs-lunalux.log"
    echo "    OBS configuration restored"
    echo "    your answers: $ANSWERS"
}
trap restore EXIT INT TERM HUP QUIT

# ------------------------------------------------------- 1. ready?
echo "OBS-06 — OBS audio to the converter's SDI, by ear"
echo "  evidence: $OUT"
if pgrep -x OBS > /dev/null; then
    echo
    echo "!! OBS is running. Quit it and run this again — this brings its own OBS."
    exit 1
fi
if [ ! -e "$REGION" ] || ! pgrep -f lunalux-bench > /dev/null; then
    echo
    echo "!! This machine's PTP service is not running."
    echo "!! Without it the output declares localmac, and the converter refuses"
    echo "!! the audio outright (measured 2026-09-20)."
    echo "!! Start LunaLux Bench, switch PTP on, wait for 'locked', run this again."
    exit 1
fi
if [ ! -f "$PATCHER" ]; then
    echo "!! No patch helper at $PATCHER (set OBS06_PATCH)."
    exit 1
fi

# ---------------------------------------------- 2. OBS, with a tone
cp "$GLOBAL" "$WORK/global.ini.bak"
[ -f "$USER_INI" ] && cp "$USER_INI" "$WORK/user.ini.bak"
[ -f "$OUTPUT_CONFIG" ] && cp "$OUTPUT_CONFIG" "$WORK/output.json.bak"
mkdir -p "$OBS_DIR/basic/scenes" "$PROFILE_DIR" "$PLUGIN_CONFIG_DIR"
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
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds 120 \
    --hz 500 --hz-right 1000 > /dev/null
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size 1920x1080 \
    --source-name "Bars" --scene-name "Program" > /dev/null

start_obs() { # start_obs <shape>
    stop_obs
    python3 - "$OUTPUT_CONFIG" "$GROUP" "$IFACE" "$1" <<'PY'
import json, os, sys
path, group, iface, shape = sys.argv[1:5]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": f"{group}:5004",
    "interface": iface,
    "send": True,
    "audio": True,
    "audio_destination": "",
    "audio_channels": 2,
    "audio_shape": shape,
})
json.dump(settings, open(path, "w"), indent=4)
PY
    rm -f "$OBS_DIR/.sentinel/"run_* "$PROGRAM_SDP" 2>/dev/null
    /Applications/OBS.app/Contents/MacOS/OBS \
        --collection "$NAME" --profile "$NAME" --scene "Program" \
        --disable-updater --disable-shutdown-check >> "$WORK/obs.log" 2>&1 &
    OBS_PID=$!
    for _ in $(seq 1 90); do
        [ -s "$PROGRAM_SDP" ] && break
        sleep 0.5
    done
    sleep 3
    [ -s "$PROGRAM_SDP" ]
}

# Machine check before your ears: is the tone really on the wire, carved
# the way this listen says? Stops rather than sending you to listen to
# silence.
wire_check() { # wire_check <mapping> <label>
    local audio_port pcap="$WORK/$2.pcap" pid
    audio_port=$(awk '/^m=audio/ {print $2; exit}' "$PROGRAM_SDP")
    tcpdump -i "$IFACE" -B 65536 -s 512 -w "$pcap" -c 8000 "udp and dst port $audio_port" 2>/dev/null &
    pid=$!
    for _ in $(seq 1 16); do kill -0 "$pid" 2>/dev/null || break; sleep 0.25; done
    kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
    python3 scripts/wire_probe.py --check-embed "$pcap" --mapping "$1" \
        --hz 500 --hz-right 1000 > "$OUT/$2-wire.txt" 2>&1
    local status=$?
    if [ "$status" = 0 ]; then
        echo "    on the wire: the tone, carved $1 — checked from a capture"
    else
        echo "    !! the wire is not carrying the tone as expected:"
        sed 's/^/       /' "$OUT/$2-wire.txt" | tail -6
    fi
    return "$status"
}

patch_sdi1() {
    unpatch
    sleep 1
    python3 "$PATCHER" "$PROGRAM_SDP" > "$1" 2>&1
    local status=$?
    grep -E "PATCH ->|master_enable" "$1" | sed 's/^/    /'
    return "$status"
}

ask() { # ask <question> -> $REPLY, written to the answers file
    echo
    read -r -p "  $1 " REPLY
    printf -- '- **%s** %s\n' "$1" "${REPLY:-(no answer)}" >> "$ANSWERS"
}

cat > "$ANSWERS" <<EOF
# OBS-06 — OBS audio out the SDI, by ear ($STAMP)

Tone: 500 Hz (low) on the left, 1 kHz (high) on the right. Converter SDI 1.

EOF

# ------------------------------------------------- 3. listen 1: every pair
say "listen 1 of 2 — the tone on EVERY pair"
start_obs "sdi-embed-every-pair" || { echo "!! the OBS output never started"; exit 1; }
cp "$PROGRAM_SDP" "$OUT/1-every-pair.sdp"
grep -q "ts-refclk:ptp=" "$PROGRAM_SDP" || {
    echo "!! OBS is declaring localmac, not the PTP clock. Is PTP locked in Bench?"
    exit 1
}
echo "    clock  $(grep -m1 'ts-refclk' "$PROGRAM_SDP")"
wire_check every-pair 1-every-pair || exit 1
say "resetting SDI 1, then patching OBS's two essences onto it"
patch_sdi1 "$OUT/1-patch.txt" || { echo "!! the converter refused a patch — see $OUT/1-patch.txt"; exit 1; }

cat <<'EOF'

  ------------------------------------------------------------------
   Listen to SDI 1's audio. Odd channels should carry the LOW tone,
   even channels the HIGH tone — all eight pairs.
  ------------------------------------------------------------------
EOF
echo "## Listen 1 — every pair" >> "$ANSWERS"
ask "Do you hear the tone anywhere on SDI 1? (y/n)"
ask "Which SDI channels have sound? (e.g. 3-16, or none)"
ask "Anything odd — clicks, dropouts, one pitch where you expected the other?"

# ------------------------------------------------- 4. listen 2: first pair
say "listen 2 of 2 — the tone on wire channels 1 and 2 ONLY"
start_obs "sdi-embed" || { echo "!! the OBS output never started"; exit 1; }
cp "$PROGRAM_SDP" "$OUT/2-first-pair.sdp"
wire_check first-pair 2-first-pair || exit 1
patch_sdi1 "$OUT/2-patch.txt" || { echo "!! the converter refused a patch — see $OUT/2-patch.txt"; exit 1; }

cat <<'EOF'

  ------------------------------------------------------------------
   Now the LOW tone is only on wire channel 1 and the HIGH tone only
   on wire channel 2. Where you hear them is the channel map:

     SDI 1 low, SDI 2 high  -> no offset
     SDI 3 low, SDI 4 high  -> the converter shifts by +2
     nowhere                -> the converter drops wire 1-2
  ------------------------------------------------------------------
EOF
echo >> "$ANSWERS"
echo "## Listen 2 — first pair (wire 1 = low, wire 2 = high)" >> "$ANSWERS"
ask "Which SDI channel has the LOW tone? (number, or none)"
ask "Which SDI channel has the HIGH tone? (number, or none)"
ask "Anything else?"

echo
echo "  Thank you — that is everything. Putting the bench back."
