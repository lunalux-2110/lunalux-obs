#!/bin/bash
# LAT-02: the latency budget through OBS, machine to machine, unattended.
#
#   scripts/lat02-budget.sh --in raw|pyrowave --out raw|pyrowave
#                           [--pattern-on HOST] [--wall-on HOST]
#                           [--label TEXT] [--env NAME=VALUE ...]
#
# The 2026-09-26 bench layout, with nobody at the bench:
#
#   HOST (the-brain): lunalux-pattern latency ──┬──▶ WALL (lab-brat), left tile
#                     (raw, and with --in        │
#                      pyrowave its -22 twin)    └──▶ this Mac's OBS source
#                                                     ─▶ canvas ─▶ OBS output
#                                                     (--out) ─▶ WALL, right tile
#
# The wall runs three times in one held ssh session (lab-brat's Local
# Network privacy refuses multicast to a process whose session has gone),
# 12 s each, and each run snapshots both tiles at 8 s: three machine
# readings of how far the OBS tile is behind the pattern's own, read off
# LAT-01's strip by the engine's `lat01-read-wall.py`. Under 45 s of
# measurement in all (the bench-run rule).
#
# OBS's side of the same frames is in its own log: the plugin's LAT-02 budget,
# one `Latency …` line a stage, written when the transmission ends, and in a
# Save report pressed through the test hook while it runs.
#
# Nothing is installed on either remote machine: their installed pattern and
# wall are used, from a scratch folder that is removed afterwards. On this
# Mac the branch's plugin is put in place for the run and whatever was
# installed is put back, with the owner's OBS configuration (TOOL-03).
#
# `--env NAME=VALUE` sets a variable in OBS's environment for the run (an
# experiment's switch). Evidence: docs/evidence/lat-02-<stamp>-<in>-<out>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
IN=raw
OUT_CODEC=raw
PATTERN_HOST=the-brain
WALL_HOST=lab-brat
LABEL=""
OBS_ENV=()
while [ $# -gt 0 ]; do
    case "$1" in
        --in) IN="$2"; shift 2 ;;
        --out) OUT_CODEC="$2"; shift 2 ;;
        --pattern-on) PATTERN_HOST="$2"; shift 2 ;;
        --wall-on) WALL_HOST="$2"; shift 2 ;;
        --label) LABEL="$2"; shift 2 ;;
        --env)
            case "$2" in
                [A-Z_]*=*) OBS_ENV+=("$2") ;;
                *) echo "lat02: --env takes NAME=VALUE" >&2; exit 2 ;;
            esac
            shift 2 ;;
        *) echo "lat02: unknown argument $1" >&2; exit 2 ;;
    esac
done
case "$IN" in raw|pyrowave) ;; *) echo "lat02: --in raw|pyrowave" >&2; exit 2 ;; esac
case "$OUT_CODEC" in raw|pyrowave) ;; *) echo "lat02: --out raw|pyrowave" >&2; exit 2 ;; esac

IFACE=en5
CODEC_DIR="${LUNALUX_CODEC_DIR:-$HOME/Library/Application Support/LunaLux/codecs}"
. "$REPO/scripts/lib/lat02-remote.sh"
SSH=("${LAT02_SSH[@]}")
# Groups nothing else uses: the pattern, its -22 twin, and OBS's output.
PATTERN_DEST=239.21.102.1:5004
TWIN_DEST=239.21.102.2:5004
OBS_DEST=239.21.102.3:5004

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
NAME="LunaLuxLat02"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="$REPO/docs/evidence/lat-02-$STAMP-$IN-$OUT_CODEC"
WORK="$REPO/build/lat02-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
TEST_SETTINGS="$WORK/apply.json"
REMOTE="lat02-$STAMP"
export LUNALUX_CONFIG="$WORK/config.toml"

if pgrep -xq OBS; then
    echo "lat02: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "lat02: build the plugin first (scripts/build.sh)" >&2; exit 2; }
[ -f "$ENGINE/scripts/lat01-read-wall.py" ] ||
    { echo "lat02: no $ENGINE/scripts/lat01-read-wall.py (set LUNALUX_ENGINE)" >&2; exit 2; }
for host in "$PATTERN_HOST" "$WALL_HOST"; do
    "${SSH[@]}" "$host" true || { echo "lat02: cannot reach $host" >&2; exit 2; }
done
# A quiet Mac (the sprint's "all three, quiet"): a build beside OBS starved
# its video thread into skipping 96 % of its frames on 2026-10-01. Take the
# machine's gate lock, so another session's gate queues behind this run,
# then wait until no cargo or rustc has run for 20 s.
. "$ENGINE/scripts/lib-gate-lock.sh"
gate_lock_acquire
echo "LAT-02 measuring through OBS (lat02-budget.sh, pid $$) since $(date '+%H:%M:%S')" > "$GATE_LOCK_INFO"
quiet=0; waited=0
while [ $quiet -lt 20 ]; do
    # LAT-03: a test binary still running after its gate let go spoils a
    # run as surely as a build does.
    if pgrep -xq 'cargo|rustc|cargo-nextest' || pgrep -fq '^/[^ ]*/target/[a-z]*/deps/'; then
        quiet=0
        [ $((waited % 30)) -eq 0 ] &&
            echo "lat02: waiting for a quiet Mac — a build is running (${waited}s)" >&2
    else
        quiet=$((quiet + 1))
    fi
    sleep 1; waited=$((waited + 1))
    [ $waited -lt 900 ] || { echo "lat02: no quiet minute in 15 min; not measuring" >&2; exit 75; }
done
mkdir -p "$OUT" "$WORK"
# What else this Mac was doing: a sender sharing the GPU or the NIC moves
# the numbers, and the reader of the evidence should see it.
{ uptime; ps -Ao pcpu,comm -r | head -8; } > "$OUT/machine.txt"

P_DIR=$(lat02_remote_dir "$PATTERN_HOST" "$REMOTE"); P_BIN=$(lat02_remote_bin "$PATTERN_HOST")
P_IFACE=$(lat02_remote_iface "$PATTERN_HOST"); P_CODECS=$(lat02_remote_codecs "$PATTERN_HOST")
W_DIR=$(lat02_remote_dir "$WALL_HOST" "$REMOTE"); W_BIN=$(lat02_remote_bin "$WALL_HOST")
W_IFACE=$(lat02_remote_iface "$WALL_HOST")
[ -n "$P_IFACE" ] && [ -n "$W_IFACE" ] ||
    { echo "lat02: no 10.0.0.x interface on $PATTERN_HOST or $WALL_HOST" >&2; exit 2; }

OBS_PID=""
PATTERN_SSH=""
cleanup() {
    status=$?
    if [ -n "$OBS_PID" ]; then
        kill "$OBS_PID" 2>/dev/null
        for _ in $(seq 1 30); do kill -0 "$OBS_PID" 2>/dev/null || break; sleep 0.5; done
        kill -9 "$OBS_PID" 2>/dev/null
    fi
    if [ -n "$PATTERN_SSH" ]; then
        "${SSH[@]}" "$PATTERN_HOST" "pkill -f '$P_DIR/pattern.sdp' 2>/dev/null; true"
        kill "$PATTERN_SSH" 2>/dev/null
    fi
    "${SSH[@]}" "$PATTERN_HOST" "rm -rf ~/$P_DIR" 2>/dev/null
    "${SSH[@]}" "$WALL_HOST" "rm -rf ~/$W_DIR" 2>/dev/null
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    if [ -d "$PLUGIN_BACKUP" ]; then
        rm -rf "$INSTALLED"
        mv "$PLUGIN_BACKUP" "$INSTALLED"
    elif [ -n "${PLUGIN_SWAPPED:-}" ]; then
        rm -rf "$INSTALLED"
    fi
    rm -rf "$WORK"
    gate_lock_release
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

echo "=== the pattern, on $PATTERN_HOST ($P_IFACE) ==="
TWIN=""
[ "$IN" = pyrowave ] && TWIN="--codec pyrowave --codec-dir ~/'$P_CODECS' --codec-dest $TWIN_DEST --codec-sdp-out ~/$P_DIR/twin.sdp"
"${SSH[@]}" "$PATTERN_HOST" "mkdir -p ~/$P_DIR"
"${SSH[@]}" "$PATTERN_HOST" "~/$P_BIN/lunalux-pattern --version; ~/$P_BIN/lunalux-pattern latency --size 1920x1080 --rate 60 \
    --dest $PATTERN_DEST --iface $P_IFACE --overlay off --no-nmos --ptp --ptp-wait 2 --duration 90 \
    --sdp-out ~/$P_DIR/pattern.sdp $TWIN" > "$OUT/pattern.log" 2>&1 &
PATTERN_SSH=$!
for _ in $(seq 1 40); do
    "${SSH[@]}" "$PATTERN_HOST" "test -s ~/$P_DIR/pattern.sdp" && break
    sleep 0.5
done
scp -q "$PATTERN_HOST:$P_DIR/pattern.sdp" "$OUT/pattern.sdp" ||
    { echo "lat02: the pattern did not start; see $OUT/pattern.log" >&2; exit 1; }
SOURCE_SDP="$OUT/pattern.sdp"
if [ "$IN" = pyrowave ]; then
    for _ in $(seq 1 20); do
        "${SSH[@]}" "$PATTERN_HOST" "test -s ~/$P_DIR/twin.sdp" && break
        sleep 0.5
    done
    scp -q "$PATTERN_HOST:$P_DIR/twin.sdp" "$OUT/twin.sdp" ||
        { echo "lat02: the pattern's PyroWave twin did not start" >&2; exit 1; }
    SOURCE_SDP="$OUT/twin.sdp"
fi

echo "=== OBS: the pattern ($IN) on the canvas, the output as $OUT_CODEC to $OBS_DEST ==="
owner_config_save || exit 1
python3 - "$WS_CONFIG" <<'PY'
import json, sys
config = json.load(open(sys.argv[1]))
config.update(server_enabled=True, auth_required=False, server_port=4455)
json.dump(config, open(sys.argv[1], "w"), indent=2)
PY
if [ -d "$INSTALLED" ]; then mv "$INSTALLED" "$PLUGIN_BACKUP"; fi
PLUGIN_SWAPPED=1
mkdir -p "$(dirname "$INSTALLED")" "$PROFILE_DIR" "$PLUGIN_CONFIG_DIR"
cp -R "$BRANCH_PLUGIN" "$INSTALLED"
printf '[General]\nName=%s\n\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\nFPSType=0\nFPSCommon=60\n' \
    "$NAME" > "$PROFILE_DIR/basic.ini"
python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
    --size 1920x1080 --scene-name Program --sdp-file "$SOURCE_SDP" \
    --interface "$IFACE" --source-name Latency > /dev/null || exit 1
python3 - "$OUTPUT_CONFIG" "$OBS_DEST" "$IFACE" "$OUT_CODEC" <<'PY'
import json, os, sys
path, destination, iface, codec = sys.argv[1:5]
settings = json.load(open(path)) if os.path.exists(path) else {}
settings.update({"destination": destination, "interface": iface, "send": True,
                 "audio": False, "codec": codec, "bpp": 4.0,
                 "label": "LunaLux LAT-02"})
json.dump(settings, open(path, "w"), indent=4)
print("audio margin:", settings.get("audio_margin", "(default)"))
PY
rm -f "$OBS_DIR/.sentinel/"run_* "$PROGRAM_SDP" 2>/dev/null
env ${OBS_ENV[@]+"${OBS_ENV[@]}"} LUNALUX_CODEC_DIR="$CODEC_DIR" LUNALUX_OBS_TEST_SETTINGS="$TEST_SETTINGS" \
    /Applications/OBS.app/Contents/MacOS/OBS --collection "$NAME" --profile "$NAME" \
    --scene Program --disable-updater --disable-shutdown-check > "$OUT/obs.log" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 80); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
[ -s "$PROGRAM_SDP" ] || { echo "lat02: the OBS output did not start; see $OUT/obs.log" >&2; exit 1; }
cp "$PROGRAM_SDP" "$OUT/obs-output.sdp"
# OBS's source has to be receiving before the wall starts (R-50's rule:
# the far end after the near end says it is going).
sleep 4

echo "=== the wall, on $WALL_HOST ($W_IFACE): three looks of 12 s ==="
"${SSH[@]}" "$WALL_HOST" "mkdir -p ~/$W_DIR"
scp -q "$OUT/pattern.sdp" "$OUT/obs-output.sdp" "$WALL_HOST:$W_DIR/" || exit 1
# The report, pressed while the wall's second look runs.
( sleep 18; printf '{"test_save_report": true}' > "$TEST_SETTINGS.tmp" && mv "$TEST_SETTINGS.tmp" "$TEST_SETTINGS" ) &
"${SSH[@]}" "$WALL_HOST" "for n in 1 2 3; do ~/$W_BIN/lunalux-multiview --layout latency-pair \
    --tile raw=\$HOME/$W_DIR/pattern.sdp --tile coded=\$HOME/$W_DIR/obs-output.sdp \
    --no-nmos --no-resend-nmos --iface $W_IFACE --duration 12 \
    --snapshot \$HOME/$W_DIR/wall-\$n.png --snapshot-after 8 > \$HOME/$W_DIR/wall-\$n.log 2>&1; done" \
    > "$OUT/wall-ssh.log" 2>&1
scp -q "$WALL_HOST:$W_DIR/wall-*" "$OUT/" 2>/dev/null

REPORT=$(grep -o "TEST: the report is at .*" "$OUT/obs.log" | tail -1 | sed 's/TEST: the report is at //')
[ -n "$REPORT" ] && [ -f "$REPORT" ] && cp "$REPORT" "$OUT/report.txt"
kill "$OBS_PID" 2>/dev/null
for _ in $(seq 1 30); do kill -0 "$OBS_PID" 2>/dev/null || break; sleep 0.5; done
OBS_PID=""
wait "$PATTERN_SSH" 2>/dev/null &

echo "=== reading ==="
READS=""
for n in 1 2 3; do
    [ -s "$OUT/wall-$n.png" ] || continue
    r=$(python3 "$ENGINE/scripts/lat01-read-wall.py" "$OUT/wall-$n.png" 2>/dev/null |
        grep '^frames_behind=' | cut -d= -f2)
    READS="$READS ${r:-?}"
done
BUILD=$(grep -o "\[lunalux\] loaded version .*" "$OUT/obs.log" | head -1 | sed 's/\[lunalux\] //')
{
    echo "# LAT-02 — $IN in, $OUT_CODEC out through OBS ($STAMP)${LABEL:+ — $LABEL}"
    echo
    echo "Pattern on $PATTERN_HOST, OBS on $(hostname -s), wall on $WALL_HOST. 1920x1080@60."
    [ ${#OBS_ENV[@]} -gt 0 ] && echo "OBS environment: ${OBS_ENV[*]}"
    echo
    echo "| | |"
    echo "|---|---|"
    echo "| **frames behind the pattern, wall (three looks)** | **${READS# }** |"
    echo "| plugin | ${BUILD:-—} |"
    echo "| the OBS sender's own account | $(grep "\[lunalux\] transmission ended" "$OUT/obs.log" | sed 's/.*\[lunalux\] //; s/|/\\|/g' | tail -1) |"
    echo
    echo "OBS's budget for the same frames:"
    echo
    echo '```'
    grep "\[lunalux\] Latency" "$OUT/obs.log" | sed 's/.*\[lunalux\] //'
    echo '```'
} > "$OUT/README.md"
cat "$OUT/README.md"
echo "=== written: $OUT ==="
