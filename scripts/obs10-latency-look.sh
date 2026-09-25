#!/bin/bash
# OBS-10: the owner's look at PyroWave's delay through OBS.
#
#   scripts/obs10-latency-look.sh [--codec raw|pyrowave] [--codec-dir DIR]
#
# LAT-01's instrument with OBS in the middle:
#
#   lunalux-pattern latency ──┬──▶ the wall, left tile       (the pattern itself)
#                             └──▶ an OBS source ─▶ OBS's canvas ─▶ the OBS
#                                  output (--codec) ─▶ the wall, right tile
#
# Read the left counter minus the right one, and the ruler steps between
# the two bars. They must agree. Run it once with `--codec raw` and once
# with `--codec pyrowave` (the default): the difference is what PyroWave
# costs through OBS. LAT-01 measured the pattern tool's own at 1 frame.
#
# From a terminal the wall stays up until you close it, and then asks for
# your reading. Everything is loopback on this Mac, and the pattern, OBS and
# the wall share its GPU: if the right tile stutters, the sender's
# "slots skipped" in the OBS log (written into the evidence) says whether
# the machine ran out.
#
# Your OBS configuration is held and put back exactly. The reading and the
# logs go to docs/evidence/obs-10-look-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
LAT_ENGINE="${LUNALUX_LAT_ENGINE:-$ENGINE}"
CODEC_DIR="${LUNALUX_CODEC_DIR:-$REPO/../lunalux-codec-pyrowave/build}"
CODEC=pyrowave
while [ $# -gt 0 ]; do
    case "$1" in
        --codec) CODEC="$2"; shift 2 ;;
        --codec-dir) CODEC_DIR="$2"; shift 2 ;;
        *) echo "obs10: unknown argument $1" >&2; exit 2 ;;
    esac
done
CODEC_DIR="$(cd "$CODEC_DIR" && pwd)" || { echo "obs10: no codec directory" >&2; exit 2; }
export LUNALUX_CODEC_DIR="$CODEC_DIR"

if [ ! -t 0 ]; then
    echo "obs10: this is a person's look, from a terminal. Unattended runs are" >&2
    echo "       scripts/obs10-acceptance.sh." >&2
    exit 2
fi

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
NAME="LunaLuxObs10Look"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="$REPO/docs/evidence/obs-10-look-$STAMP"
mkdir -p "$OUT"
BASE=$((45000 + (RANDOM % 500) * 8))
PATTERN_DEST="239.21.10.78:$((BASE + 4))"
export LUNALUX_CONFIG=/tmp/lunalux-obs10-look-deliberately-absent.toml

OBS_PID=""
PATTERN_PID=""
cleanup() {
    status=$?
    if [ -n "$OBS_PID" ]; then
        kill "$OBS_PID" 2>/dev/null
        for _ in $(seq 1 30); do kill -0 "$OBS_PID" 2>/dev/null || break; sleep 0.5; done
        kill -9 "$OBS_PID" 2>/dev/null
    fi
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$PLUGIN_CONFIG_DIR/output.json.bak" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

echo "=== building ==="
(cd "$LAT_ENGINE" && cargo build --release -q -p lunalux-pattern -p lunalux-multiview) || exit 1

echo "=== the pattern, to $PATTERN_DEST on lo0 ==="
"$LAT_ENGINE/target/release/lunalux-pattern" latency --size 1920x1080 --rate 60 \
    --dest "$PATTERN_DEST" --iface lo0 --multicast-loop --overlay off \
    --sdp-out "$OUT/pattern.sdp" > "$OUT/pattern.log" 2>&1 &
PATTERN_PID=$!
for _ in $(seq 1 60); do [ -s "$OUT/pattern.sdp" ] && break; sleep 0.25; done

echo "=== OBS: the pattern on the canvas, the output as $CODEC ==="
owner_config_save || exit 1
python3 - "$WS_CONFIG" <<'PY'
import json, sys
config = json.load(open(sys.argv[1]))
config.update(server_enabled=True, auth_required=False, server_port=4455)
json.dump(config, open(sys.argv[1], "w"), indent=2)
PY
mkdir -p "$PROFILE_DIR" "$PLUGIN_CONFIG_DIR"
printf '[General]\nName=%s\n\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\nFPSType=0\nFPSCommon=60\n' \
    "$NAME" > "$PROFILE_DIR/basic.ini"
python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
    --size 1920x1080 --scene-name Program --sdp-file "$OUT/pattern.sdp" \
    --interface lo0 --source-name Latency > /dev/null || exit 1
python3 - "$OUTPUT_CONFIG" "127.0.0.1:$BASE" "$CODEC" <<'PY'
import json, os, sys
path, destination, codec = sys.argv[1:4]
settings = json.load(open(path)) if os.path.exists(path) else {}
settings.update({"destination": destination, "interface": "lo0", "send": True,
                 "audio": False, "codec": codec, "bpp": 4.0,
                 "label": "LunaLux OBS-10 look"})
json.dump(settings, open(path, "w"), indent=4)
PY
rm -f "$OBS_DIR/.sentinel/"run_* "$PROGRAM_SDP" 2>/dev/null
/Applications/OBS.app/Contents/MacOS/OBS --collection "$NAME" --profile "$NAME" \
    --scene Program --disable-updater --disable-shutdown-check > "$OUT/obs.log" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 80); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
[ -s "$PROGRAM_SDP" ] || { echo "obs10: the OBS output did not start; see $OUT/obs.log" >&2; exit 1; }
cp "$PROGRAM_SDP" "$OUT/obs-output.sdp"
sleep 2

echo
echo "=== the wall: the pattern on the left, through OBS ($CODEC) on the right ==="
echo "  Read the left counter minus the right one, and the ruler steps between"
echo "  the two bars. Watch that it stays the same. Close the window when done."
"$LAT_ENGINE/target/release/lunalux-multiview" --layout latency-pair \
    --tile "raw=$OUT/pattern.sdp" --tile "coded=$OUT/obs-output.sdp" \
    --codec-dir "$CODEC_DIR" --no-nmos --iface lo0 \
    --snapshot "$OUT/wall.png" --snapshot-after 10 > "$OUT/wall.log" 2>&1

kill "$OBS_PID" 2>/dev/null
for _ in $(seq 1 30); do kill -0 "$OBS_PID" 2>/dev/null || break; sleep 0.5; done
OBS_PID=""
MACHINE=""
[ -s "$OUT/wall.png" ] &&
    MACHINE=$(python3 "$LAT_ENGINE/scripts/lat01-read-wall.py" "$OUT/wall.png" 2>/dev/null |
        grep '^frames_behind=' | cut -d= -f2)

printf "Frames the OBS tile was behind (left counter minus right): "
read -r FRAMES
printf "Ruler steps between the two bars: "
read -r STEPS
printf "Did it stay the same for the whole look? (yes/no): "
read -r STEADY
printf "Anything else you saw (enter to skip): "
read -r NOTES

cat > "$OUT/README.md" <<EOF
# OBS-10 — the pattern through OBS as $CODEC ($STAMP)

Machine: $(hostname -s). 1920x1080@60 on loopback. Left: \`pattern latency\`.
Right: the same pattern on OBS's canvas, sent by the OBS output as $CODEC.

| | |
|---|---|
| **frames behind, read by eye** | **${FRAMES:-—}** |
| ruler steps between the bars | ${STEPS:-—} |
| steady over the look | ${STEADY:-—} |
| machine read of the snapshot | ${MACHINE:-—} |
| the OBS sender's own account | $(grep "transmission ended" "$OUT/obs.log" | sed 's/.*\[lunalux\] //; s/|/\\|/g' | tail -1) |
| encode | $(grep ": encode .* ms a frame" "$OUT/obs.log" | sed 's/.*\[lunalux\] //; s/|/\\|/g' | tail -1) |

${NOTES:+Notes: $NOTES}
EOF
echo "=== written: $OUT/README.md ==="
