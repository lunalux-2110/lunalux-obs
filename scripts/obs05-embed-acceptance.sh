#!/bin/bash
# OBS-05's machine half: the clock and the shape, checked on a real OBS.
#
#   scripts/obs05-embed-acceptance.sh
#
# The two now-measured reasons a Blackmagic converter refused OBS's audio
# (PTP-02 and AUD-01, 2026-09-20/21) are both about what the SDP says, so
# both are checkable without a converter in the room:
#
#   1. **The clock.** With this machine's PTP service off, the output must
#      declare `ts-refclk:localmac` — it runs no follower of its own
#      (ADR 0030 §1). With the service locked, it must declare
#      `ts-refclk:ptp=…:<gm>:<domain>` and `mediaclk:direct=0`.
#   2. **The shape.** With the SDI embed carve chosen, the audio essence
#      must be `L24/48000/16` at `a=ptime:0.125`. With the standard carve,
#      it must be the ordinary stereo 1 ms essence an ST 2110-30 receiver
#      expects — nobody who wanted plain stereo is given sixteen channels.
#
# What it does not check is whether the converter then embeds it: that is
# the owner's ears at an SDI monitor, and `scripts/obs05-embed-check.sh`
# is the run-and-hold for it. This script never touches live hardware.
#
# It drives a real OBS the way `output-acceptance.sh` does, with its own
# scene collection and profile, and puts the user's OBS configuration back
# on exit. LunaLux's own settings are untouched: Bench and the plugin both
# read a settings file made here, through $LUNALUX_CONFIG.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
GLOBAL="$OBS_DIR/global.ini"
# OBS 32 keeps the *current* scene collection and profile in user.ini, not
# global.ini. Restoring only global.ini left every machine this ran on
# pointing at a collection this script then deleted, so the next ordinary
# launch of OBS rebuilt it empty — no mic, no desktop audio (OBS-06: the
# 2026-09-23 bench's OBS sent hours of digital silence that way).
USER_INI="$OBS_DIR/user.ini"
NAME="LunaLuxEmbedAcceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

IFACE="${OBS05_IFACE:-en5}"
DOMAIN="${OBS05_DOMAIN:-127}"
BENCH_PORT=7830
NODE_PORT=7831
DESTINATION="127.0.0.1:5104"

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="docs/evidence/obs-05-audio-embed-$STAMP"
WORK="$REPO/build/obs05-acceptance"
rm -rf "$WORK"; mkdir -p "$WORK" "$OUT"

FAILED=0
note()  { echo; echo "==> $*"; }
pass()  { echo "    PASS  $*"; }
fail()  { echo "    FAIL  $*"; FAILED=1; }

BENCH_PID=""
OBS_PID=""
SAVED_CONFIG=""

cleanup() {
    trap - EXIT INT TERM
    [ -n "$OBS_PID" ] && kill "$OBS_PID" 2>/dev/null
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
    wait 2>/dev/null
    # The user's OBS configuration, back the way it was.
    if [ -n "$SAVED_CONFIG" ] && [ -f "$SAVED_CONFIG" ]; then
        cp "$SAVED_CONFIG" "$OUTPUT_CONFIG"
    else
        rm -f "$OUTPUT_CONFIG"
    fi
    # OBS writes a `.bak` beside a collection it has loaded; leaving one
    # behind means the next `ls` of somebody's collections has this run in
    # it for ever.
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    [ -f "$WORK/global.ini.bak" ] && cp "$WORK/global.ini.bak" "$GLOBAL"
    [ -f "$WORK/user.ini.bak" ] && cp "$WORK/user.ini.bak" "$USER_INI"
    rm -f "$HOME/Library/Caches/LunaLux/ptp-clock.v1"
}
trap cleanup EXIT INT TERM

note "0. what this run needs"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/build.sh && scripts/dev-install.sh." >&2
    exit 1
fi
BENCH="$ENGINE/target/release/lunalux-bench"
[ -x "$BENCH" ] || {
    echo "error: no lunalux-bench at $BENCH" >&2
    echo "       cargo build --release -p lunalux-bench in $ENGINE" >&2
    echo "       (or point LUNALUX_ENGINE at the checkout you built against)" >&2
    exit 1
}
# A Bench from before PTP-03 has no PTP service at all, and would fail step
# 3 as "the service never locked" — which would send somebody to look at
# their grandmaster for a problem that is a stale binary. Ask it what it
# knows instead.
if ! "$BENCH" --print-settings 2>/dev/null | grep -q '^\[ptp\]'; then
    echo "error: $BENCH predates PTP-03 and has no PTP service." >&2
    echo "       This run needs a Bench that can switch PTP on (ADR 0030)." >&2
    echo "       Build one in the engine checkout this plugin links:" >&2
    echo "         cargo build --release -p lunalux-bench" >&2
    echo "       and set LUNALUX_ENGINE to it." >&2
    exit 1
fi
if [ -e "$HOME/Library/Caches/LunaLux/ptp-clock.v1" ]; then
    echo "error: a LunaLux PTP service is already publishing on this machine." >&2
    echo "       Quit the running Bench (or switch PTP off) and run this again." >&2
    exit 1
fi
echo "plugin:   $OBS_DIR/plugins/lunalux-obs.plugin"
echo "engine:   $ENGINE"
echo "evidence: $OUT"

# ------------------------------------------------------------ OBS's setup
[ -f "$OUTPUT_CONFIG" ] && { SAVED_CONFIG="$WORK/output.json.bak"; cp "$OUTPUT_CONFIG" "$SAVED_CONFIG"; }
[ -f "$GLOBAL" ] && cp "$GLOBAL" "$WORK/global.ini.bak"
[ -f "$USER_INI" ] && cp "$USER_INI" "$WORK/user.ini.bak"
mkdir -p "$OBS_DIR/basic/scenes" "$PROFILE_DIR" "$PLUGIN_CONFIG_DIR"
# A silent still on the canvas: this run looks at what the SDP says, not at
# pixels or sound, so the scene only has to exist and be loadable.
python3 scripts/wire_probe.py --make-bars "$WORK/bars.png" --size 1280x720 > /dev/null
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --size 1280x720 --scene-name "Program" > /dev/null
printf '[General]\n' > "$PROFILE_DIR/basic.ini"

write_settings() {   # write_settings <shape>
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
    "label": "LunaLux Embed Acceptance",
    "send": True,
    "audio": True,
    "audio_destination": "",
    "audio_channels": 2,
    "audio_shape": shape,
})
json.dump(settings, open(path, "w"), indent=4)
print(f"  output settings: {destination} on lo0, shape={shape}")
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
    sleep 1
}

stop_obs() {
    [ -n "$OBS_PID" ] && kill "$OBS_PID" 2>/dev/null
    wait "$OBS_PID" 2>/dev/null
    OBS_PID=""
    sleep 1
}

# ---------------------------------------------- 1. PTP off, standard shape
note "1. PTP off, standard ST 2110-30 shape"
write_settings "2110"
launch_obs
if [ -s "$PROGRAM_SDP" ]; then
    cp "$PROGRAM_SDP" "$OUT/01-ptp-off-standard.sdp"
    grep -q "ts-refclk:localmac" "$PROGRAM_SDP" \
        && pass "declares localmac — it ran no follower of its own" \
        || fail "does not declare localmac with the PTP service off"
    grep -q "L24/48000/2" "$PROGRAM_SDP" \
        && pass "an ordinary stereo essence" \
        || fail "the standard shape is not stereo"
    grep -qE "^a=ptime:1" "$PROGRAM_SDP" \
        && pass "at ST 2110-30's 1 ms" \
        || fail "the standard shape is not 1 ms"
    grep -q "ts-refclk:ptp" "$PROGRAM_SDP" \
        && fail "claims a PTP clock with no service running" \
        || pass "claims no PTP clock it does not have"
else
    fail "the output never wrote a stream description"
    tail -40 "$WORK/obs.log"
fi
stop_obs

# ------------------------------------------------- 2. PTP off, embed shape
note "2. PTP off, the SDI embed carve"
write_settings "sdi-embed"
launch_obs
if [ -s "$PROGRAM_SDP" ]; then
    cp "$PROGRAM_SDP" "$OUT/02-ptp-off-embed.sdp"
    grep -q "L24/48000/16" "$PROGRAM_SDP" \
        && pass "16 channels, which is what the converter embeds" \
        || fail "the embed carve is not 16 channels"
    grep -q "a=ptime:0.125" "$PROGRAM_SDP" \
        && pass "at 125 µs, which is the other half of the shape" \
        || fail "the embed carve is not 125 µs"
    grep -q "ts-refclk:localmac" "$PROGRAM_SDP" \
        && pass "still localmac — the shape does not invent a clock" \
        || fail "the shape changed what it says about the clock"
else
    fail "the output never wrote a stream description"
fi
stop_obs

# ------------------------------------------------ 3. PTP on, embed shape
note "3. the machine's PTP service, locked"
cat > "$WORK/lunalux.toml" <<EOF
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
"$BENCH" --config "$WORK/lunalux.toml" > "$WORK/bench.log" 2>&1 &
BENCH_PID=$!
LOCKED=0
for _ in $(seq 1 30); do
    sleep 1
    kill -0 "$BENCH_PID" 2>/dev/null || break
    curl -s --max-time 3 "http://127.0.0.1:$BENCH_PORT/node-service/v1/ptp" 2>/dev/null \
        | grep -q '"locked":true' && { LOCKED=1; break; }
done
curl -s --max-time 3 "http://127.0.0.1:$BENCH_PORT/node-service/v1/ptp" > "$OUT/03-ptp-status.json" 2>/dev/null
if [ "$LOCKED" = 1 ]; then
    GM=$(python3 -c 'import json,sys;print((json.load(open(sys.argv[1])).get("grandmaster") or {}).get("identity",""))' "$OUT/03-ptp-status.json")
    pass "locked to $GM on domain $DOMAIN"
else
    fail "the service never locked — is the grandmaster on $IFACE, domain $DOMAIN?"
    GM=""
fi

note "4. PTP locked, the SDI embed carve — the shape a converter embeds"
launch_obs
if [ -s "$PROGRAM_SDP" ]; then
    cp "$PROGRAM_SDP" "$OUT/04-ptp-locked-embed.sdp"
    grep -q "ts-refclk:ptp=" "$PROGRAM_SDP" \
        && pass "declares $(grep -m1 'ts-refclk' "$PROGRAM_SDP" | tr -d '\r')" \
        || fail "does not declare ts-refclk:ptp with the service locked"
    if [ -n "$GM" ] && grep -q "$GM" "$PROGRAM_SDP"; then
        pass "and names the service's own grandmaster, $GM"
    else
        fail "the SDP's grandmaster is not the service's ($GM)"
    fi
    grep -q "mediaclk:direct=0" "$PROGRAM_SDP" \
        && pass "anchored to the reference clock (mediaclk:direct=0)" \
        || fail "no mediaclk:direct=0 — the RTP timeline is not anchored"
    grep -q "L24/48000/16" "$PROGRAM_SDP" && grep -q "a=ptime:0.125" "$PROGRAM_SDP" \
        && pass "16 channels at 125 µs, on a locked clock — both halves of the recipe" \
        || fail "the embed shape did not survive turning PTP on"
else
    fail "the output never wrote a stream description"
    tail -40 "$WORK/obs.log"
fi
stop_obs

# ------------------------------------------------------------- verdict
cp "$WORK/obs.log" "$OUT/05-obs.log" 2>/dev/null
cp "$WORK/bench.log" "$OUT/06-bench.log" 2>/dev/null
{
    echo "OBS-05 machine half — $STAMP"
    echo "machine:   $(hostname)"
    echo "interface: $IFACE   domain: $DOMAIN"
    echo "verdict:   $([ $FAILED -eq 0 ] && echo PASS || echo FAIL)"
} > "$OUT/00-summary.txt"

echo
echo "--------------------------------------------------------------------"
if [ $FAILED -eq 0 ]; then
    echo " PASS — the clock and the shape are both what the converter needs."
    echo " The remaining half is ears at an SDI output:"
    echo "   bash scripts/obs05-embed-check.sh"
else
    echo " FAIL — see the logs; every step's output is in the folder."
fi
echo " evidence: $OUT"
echo "--------------------------------------------------------------------"
exit $FAILED
