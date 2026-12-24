#!/bin/bash
# OBS-10: the owner's look at PyroWave's delay through OBS.
#
#   scripts/obs10-latency-look.sh [--codec raw|pyrowave] [--codec-dir DIR]
#                                 [--wall-on HOST [--pattern-on HOST]]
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
# **Machine to machine (LAT-02): `--wall-on HOST`** puts the wall on another
# Mac (Mac B) over ssh, which is the only reading LAT-02 accepts: one M2
# doing pattern, OBS and wall skews the number. Everything then goes over
# the media network (en5 here, 239.21.102.x) instead of lo0. The wall
# opens on HOST's screen: read it there, close it there, and answer the
# prompts here. `--pattern-on HOST` sends the pattern from a third machine
# (the-brain, as at the 2026-09-26 bench) instead of from this Mac, which
# otherwise carries the pattern beside OBS. Each host's installed tools are
# used; nothing is installed. For the same run with nobody at the bench,
# and OBS's own budget beside it, see scripts/lat02-budget.sh.
#
# Your OBS configuration is held and put back exactly. The reading and the
# logs go to docs/evidence/obs-10-look-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
. "$REPO/scripts/lib/fleet.sh" || exit 1
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
LAT_ENGINE="${LUNALUX_LAT_ENGINE:-$ENGINE}"
CODEC_DIR="${LUNALUX_CODEC_DIR:-$REPO/../lunalux-codec-pyrowave/build}"
CODEC=pyrowave
WALL_HOST=""
PATTERN_HOST=""
while [ $# -gt 0 ]; do
    case "$1" in
        --codec) CODEC="$2"; shift 2 ;;
        --codec-dir) CODEC_DIR="$2"; shift 2 ;;
        --wall-on) WALL_HOST="$2"; shift 2 ;;
        --pattern-on) PATTERN_HOST="$2"; shift 2 ;;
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
IFACE=lo0
OUTPUT_DEST="127.0.0.1:$BASE"
export LUNALUX_CONFIG=/tmp/lunalux-obs10-look-deliberately-absent.toml

# LAT-02: the wall (and perhaps the pattern) on other machines.
[ -n "$PATTERN_HOST" ] && [ -z "$WALL_HOST" ] &&
    { echo "obs10: --pattern-on needs --wall-on" >&2; exit 2; }
if [ -n "$WALL_HOST" ]; then
    . "$REPO/scripts/lib/lat02-remote.sh"
    IFACE="${LUNALUX_MEDIA_IFACE:-en5}"
    PATTERN_DEST=239.21.102.1:5004
    OUTPUT_DEST=239.21.102.3:5004
    W_DIR=$(lat02_remote_dir "$WALL_HOST" "obs10-look-$STAMP")
    W_BIN=$(lat02_remote_bin "$WALL_HOST")
    W_IFACE=$(lat02_remote_iface "$WALL_HOST")
    [ -n "$W_IFACE" ] || { echo "obs10: $WALL_HOST has no media-network interface" >&2; exit 2; }
    if [ -n "$PATTERN_HOST" ]; then
        P_DIR=$(lat02_remote_dir "$PATTERN_HOST" "obs10-look-$STAMP")
        P_BIN=$(lat02_remote_bin "$PATTERN_HOST")
        P_IFACE=$(lat02_remote_iface "$PATTERN_HOST")
        [ -n "$P_IFACE" ] || { echo "obs10: $PATTERN_HOST has no media-network interface" >&2; exit 2; }
    fi
fi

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
    if [ -n "$PATTERN_HOST" ]; then
        "${LAT02_SSH[@]}" "$PATTERN_HOST" "pkill -f '$P_DIR/pattern.sdp'; rm -rf ~/$P_DIR" 2>/dev/null
    fi
    [ -n "$WALL_HOST" ] && "${LAT02_SSH[@]}" "$WALL_HOST" "rm -rf ~/$W_DIR" 2>/dev/null
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

echo "=== building ==="
(cd "$LAT_ENGINE" && cargo build --release -q -p lunalux-pattern -p lunalux-multiview) || exit 1

if [ -n "$PATTERN_HOST" ]; then
    echo "=== the pattern, on $PATTERN_HOST to $PATTERN_DEST ==="
    "${LAT02_SSH[@]}" "$PATTERN_HOST" "mkdir -p ~/$P_DIR"
    "${LAT02_SSH[@]}" "$PATTERN_HOST" "~/$P_BIN/lunalux-pattern latency --size 1920x1080 --rate 60 \
        --dest $PATTERN_DEST --iface $P_IFACE --overlay off --no-nmos --ptp --ptp-wait 2 \
        --sdp-out ~/$P_DIR/pattern.sdp" > "$OUT/pattern.log" 2>&1 &
    PATTERN_PID=$!
    for _ in $(seq 1 40); do
        "${LAT02_SSH[@]}" "$PATTERN_HOST" "test -s ~/$P_DIR/pattern.sdp" && break
        sleep 0.5
    done
    scp -q "$PATTERN_HOST:$P_DIR/pattern.sdp" "$OUT/pattern.sdp"
else
    LOOP=""
    [ "$IFACE" = lo0 ] && LOOP=--multicast-loop
    echo "=== the pattern, to $PATTERN_DEST on $IFACE ==="
    "$LAT_ENGINE/target/release/lunalux-pattern" latency --size 1920x1080 --rate 60 \
        --dest "$PATTERN_DEST" --iface "$IFACE" $LOOP --overlay off --no-nmos \
        --sdp-out "$OUT/pattern.sdp" > "$OUT/pattern.log" 2>&1 &
    PATTERN_PID=$!
    for _ in $(seq 1 60); do [ -s "$OUT/pattern.sdp" ] && break; sleep 0.25; done
fi
[ -s "$OUT/pattern.sdp" ] || { echo "obs10: the pattern did not start; see $OUT/pattern.log" >&2; exit 1; }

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
    --interface "$IFACE" --source-name Latency > /dev/null || exit 1
python3 - "$OUTPUT_CONFIG" "$OUTPUT_DEST" "$CODEC" "$IFACE" <<'PY'
import json, os, sys
path, destination, codec, iface = sys.argv[1:5]
settings = json.load(open(path)) if os.path.exists(path) else {}
settings.update({"destination": destination, "interface": iface, "send": True,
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
if [ -n "$WALL_HOST" ]; then
    echo "  The wall is on $WALL_HOST's screen: read it and close it there."
    "${LAT02_SSH[@]}" "$WALL_HOST" "mkdir -p ~/$W_DIR" &&
        scp -q "$OUT/pattern.sdp" "$OUT/obs-output.sdp" "$WALL_HOST:$W_DIR/" || exit 1
    # Held: Mac B refuses multicast to a process whose session is gone.
    "${LAT02_SSH[@]}" "$WALL_HOST" "~/$W_BIN/lunalux-multiview --layout latency-pair \
        --tile raw=\$HOME/$W_DIR/pattern.sdp --tile coded=\$HOME/$W_DIR/obs-output.sdp \
        --no-nmos --no-resend-nmos --iface $W_IFACE \
        --snapshot \$HOME/$W_DIR/wall.png --snapshot-after 10" > "$OUT/wall.log" 2>&1
    scp -q "$WALL_HOST:$W_DIR/wall.png" "$OUT/wall.png" 2>/dev/null
else
    "$LAT_ENGINE/target/release/lunalux-multiview" --layout latency-pair \
        --tile "raw=$OUT/pattern.sdp" --tile "coded=$OUT/obs-output.sdp" \
        --codec-dir "$CODEC_DIR" --no-nmos --iface lo0 \
        --snapshot "$OUT/wall.png" --snapshot-after 10 > "$OUT/wall.log" 2>&1
fi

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

WHERE="on loopback"
[ -n "$WALL_HOST" ] && WHERE="over $IFACE, wall on $WALL_HOST, pattern on ${PATTERN_HOST:-this Mac}"
cat > "$OUT/README.md" <<EOF
# OBS-10 — the pattern through OBS as $CODEC ($STAMP)

Machine: $(hostname -s). 1920x1080@60 $WHERE. Left: \`pattern latency\`.
Right: the same pattern on OBS's canvas, sent by the OBS output as $CODEC.

| | |
|---|---|
| **frames behind, read by eye** | **${FRAMES:-—}** |
| ruler steps between the bars | ${STEPS:-—} |
| steady over the look | ${STEADY:-—} |
| machine read of the snapshot | ${MACHINE:-—} |
| the OBS sender's own account | $(grep "\[lunalux\] transmission ended" "$OUT/obs.log" | sed 's/.*\[lunalux\] //; s/|/\\|/g' | tail -1) |
| encode | $(grep ": encode .* ms a frame" "$OUT/obs.log" | sed 's/.*\[lunalux\] //; s/|/\\|/g' | tail -1) |

${NOTES:+Notes: $NOTES}
EOF
echo "=== written: $OUT/README.md ==="
