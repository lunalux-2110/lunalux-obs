#!/bin/bash
# TOOL-08: OBS's stages, in a run log, beside a wall's.
#
#   scripts/tool08-run-log.sh [--out raw|pyrowave] [--seconds N]
#                             [--size WxH] [--rate FPS]
#
# Everything on this Mac, over lo0:
#
#   lunalux-pattern latency ──┬──▶ the wall, left tile    (the pattern)
#                             └──▶ an OBS source ─▶ canvas ─▶ the OBS output
#                                  (--out) ─▶ the wall, right tile
#
# OBS runs this branch's plugin with the machine's logging switch on — in a
# scratch settings file (`LUNALUX_CONFIG`), so the real one is never read
# or touched — and writes its run log the way an operator's would:
# `<results>/logs/obs/obs-<stamp>.jsonl`, one `stages` record a second for
# the source and the output. The wall writes its own run log into the same
# results folder. Both are copied into the evidence, ready for Bench's
# Timing page (*Open files…*, or `--results` as Bench's results folder).
#
# Loopback is enough for this: it checks that the stages are written and
# drawn on one time axis, not what they cost machine to machine (that is
# scripts/lat02-budget.sh). The run is short: --seconds (default 20) of
# wall, inside a pattern a little longer.
#
# It takes the machine's gate lock and waits for no cargo/rustc, like
# lat02-budget.sh. The installed plugin and the owner's OBS configuration
# are put back exactly. Evidence: docs/evidence/tool-08-<stamp>-<out>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
OUT_CODEC=pyrowave
SECONDS_OF_WALL=20
SIZE=1920x1080
RATE=60
while [ $# -gt 0 ]; do
    case "$1" in
        --out) OUT_CODEC="$2"; shift 2 ;;
        --seconds) SECONDS_OF_WALL="$2"; shift 2 ;;
        --size) SIZE="$2"; shift 2 ;;
        --rate) RATE="$2"; shift 2 ;;
        *) echo "tool08: unknown argument $1" >&2; exit 2 ;;
    esac
done
case "$OUT_CODEC" in raw|pyrowave) ;; *) echo "tool08: --out raw|pyrowave" >&2; exit 2 ;; esac
case "$SECONDS_OF_WALL" in ''|*[!0-9]*) echo "tool08: --seconds N" >&2; exit 2 ;; esac
[ "$SECONDS_OF_WALL" -le 45 ] || { echo "tool08: at most 45 s (the bench rule)" >&2; exit 2; }
case "$SIZE" in [0-9]*x[0-9]*) ;; *) echo "tool08: --size WxH" >&2; exit 2 ;; esac
case "$RATE" in ''|*[!0-9]*) echo "tool08: --rate FPS (a whole number)" >&2; exit 2 ;; esac
WIDTH=${SIZE%x*}
HEIGHT=${SIZE#*x}

CODEC_DIR="${LUNALUX_CODEC_DIR:-$HOME/Library/Application Support/LunaLux/codecs}"
OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
NAME="LunaLuxTool08"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="$REPO/docs/evidence/tool-08-$STAMP-$OUT_CODEC"
WORK="$REPO/build/tool08-$STAMP"
RESULTS="$WORK/results"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
BASE=$((46000 + (RANDOM % 500) * 8))
PATTERN_DEST="239.21.10.79:$((BASE + 4))"
OBS_DEST="127.0.0.1:$BASE"
export LUNALUX_CONFIG="$WORK/config.toml"

if pgrep -xq OBS; then
    echo "tool08: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "tool08: build the plugin first (scripts/build.sh)" >&2; exit 2; }
[ "$OUT_CODEC" = raw ] || [ -f "$CODEC_DIR/lunalux-codec-pyrowave.dylib" ] ||
    { echo "tool08: no PyroWave in $CODEC_DIR (or use --out raw)" >&2; exit 2; }
(cd "$ENGINE" && cargo build --release -q -p lunalux-pattern -p lunalux-multiview) || exit 1
PATTERN="$ENGINE/target/release/lunalux-pattern"
WALL="$ENGINE/target/release/lunalux-multiview"

. "$ENGINE/scripts/lib-gate-lock.sh"
gate_lock_acquire
echo "TOOL-08 OBS run log (tool08-run-log.sh, pid $$) since $(date '+%H:%M:%S')" > "$GATE_LOCK_INFO"
quiet=0; waited=0
while [ $quiet -lt 10 ]; do
    if pgrep -xq 'cargo|rustc|cargo-nextest'; then
        quiet=0
        [ $((waited % 30)) -eq 0 ] && echo "tool08: waiting for a quiet Mac (${waited}s)" >&2
    else
        quiet=$((quiet + 1))
    fi
    sleep 1; waited=$((waited + 1))
    [ $waited -lt 900 ] || { echo "tool08: no quiet minute in 15 min" >&2; exit 75; }
done
mkdir -p "$OUT" "$WORK" "$RESULTS"
# The machine's switch, on — in this run's own settings file.
printf '[bench]\nresults = "%s"\nlogging = true\n' "$RESULTS" > "$LUNALUX_CONFIG"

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

echo "=== the pattern, to $PATTERN_DEST on lo0 ==="
"$PATTERN" latency --size "$SIZE" --rate "$RATE" --overlay off --no-nmos \
    --dest "$PATTERN_DEST" --iface lo0 --multicast-loop --duration $((SECONDS_OF_WALL + 25)) \
    --sdp-out "$WORK/pattern.sdp" > "$OUT/pattern.log" 2>&1 &
PATTERN_PID=$!
for _ in $(seq 1 60); do [ -s "$WORK/pattern.sdp" ] && break; sleep 0.25; done
[ -s "$WORK/pattern.sdp" ] || { echo "tool08: the pattern did not start; see $OUT/pattern.log" >&2; exit 1; }
cp "$WORK/pattern.sdp" "$OUT/"

echo "=== OBS: this branch's plugin, logging on, the output as $OUT_CODEC to $OBS_DEST ==="
owner_config_save || exit 1
if [ -d "$INSTALLED" ]; then mv "$INSTALLED" "$PLUGIN_BACKUP"; fi
PLUGIN_SWAPPED=1
mkdir -p "$(dirname "$INSTALLED")" "$PROFILE_DIR" "$PLUGIN_CONFIG_DIR"
cp -R "$BRANCH_PLUGIN" "$INSTALLED"
printf '[General]\nName=%s\n\n[Video]\nBaseCX=%s\nBaseCY=%s\nOutputCX=%s\nOutputCY=%s\nFPSType=0\nFPSCommon=%s\n' \
    "$NAME" "$WIDTH" "$HEIGHT" "$WIDTH" "$HEIGHT" "$RATE" > "$PROFILE_DIR/basic.ini"
python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
    --size "$SIZE" --scene-name Program --sdp-file "$WORK/pattern.sdp" \
    --interface lo0 --source-name Latency > /dev/null || exit 1
python3 - "$OUTPUT_CONFIG" "$OBS_DEST" "$OUT_CODEC" <<'PY'
import json, os, sys
path, destination, codec = sys.argv[1:4]
settings = json.load(open(path)) if os.path.exists(path) else {}
settings.update({"destination": destination, "interface": "lo0", "send": True,
                 "audio": False, "codec": codec, "bpp": 4.0, "label": "LunaLux TOOL-08"})
json.dump(settings, open(path, "w"), indent=4)
PY
rm -f "$OBS_DIR/.sentinel/"run_* "$PROGRAM_SDP" 2>/dev/null
LUNALUX_CODEC_DIR="$CODEC_DIR" /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene Program \
    --disable-updater --disable-shutdown-check > "$OUT/obs.log" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 80); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
[ -s "$PROGRAM_SDP" ] || { echo "tool08: the OBS output did not start; see $OUT/obs.log" >&2; exit 1; }
cp "$PROGRAM_SDP" "$OUT/obs-output.sdp"
sleep 3

echo "=== the wall, headless, logging: $SECONDS_OF_WALL s ==="
"$WALL" --layout latency-pair \
    --tile "raw=$OUT/pattern.sdp" --tile "coded=$OUT/obs-output.sdp" \
    --codec-dir "$CODEC_DIR" --no-nmos --iface lo0 --headless \
    --log "$RESULTS/logs/multiview/multiview-tool08-$STAMP.jsonl" \
    --duration "$SECONDS_OF_WALL" > "$OUT/wall.log" 2>&1

kill "$OBS_PID" 2>/dev/null
for _ in $(seq 1 30); do kill -0 "$OBS_PID" 2>/dev/null || break; sleep 0.5; done
OBS_PID=""

echo "=== the run logs ==="
mkdir -p "$OUT/results"
cp -R "$RESULTS/logs" "$OUT/results/" 2>/dev/null
OBS_LOG=$(ls "$OUT"/results/logs/obs/*.jsonl 2>/dev/null | head -1)
WALL_LOG=$(ls "$OUT"/results/logs/multiview/*.jsonl 2>/dev/null | head -1)
python3 - "$OBS_LOG" "$WALL_LOG" <<'PY' | tee "$OUT/README.md"
import json, sys
def stages(path):
    by = {}
    if not path:
        return by
    for line in open(path):
        try:
            r = json.loads(line)
        except ValueError:
            continue
        if r.get("event") == "stages":
            by.setdefault(r["subject"], []).append(r)
    return by
obs, wall = stages(sys.argv[1]), stages(sys.argv[2])
print("# TOOL-08 — OBS's stages beside the wall's\n")
for title, path, by in (("OBS", sys.argv[1], obs), ("wall", sys.argv[2], wall)):
    print(f"## {title}: `{path.split('/results/')[-1] if path else 'no run log'}`\n")
    for subject, records in by.items():
        last = records[-1]
        stages = ", ".join(f"{s} {last[s]:.2f}" for s in last["order"].split(","))
        print(f"- **{subject}**: {len(records)} records; the last, in ms a frame: {stages}")
    print()
ok = bool(obs) and bool(wall)
print("RESULT:", "PASS" if ok else "FAIL",
      "- both run logs carry stages records" if ok else "- a run log has no stages records")
sys.exit(0 if ok else 1)
PY
status=${PIPESTATUS[0]}
grep "\[lunalux\] run log" "$OUT/obs.log" | sed 's/.*\[lunalux\] //' >> "$OUT/README.md"
echo "=== written: $OUT ==="
exit "$status"
