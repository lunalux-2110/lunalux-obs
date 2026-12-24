#!/bin/bash
# OBS-05 — does OBS's own audio come out the converter's SDI?
#
#   bash scripts/obs05-embed-check.sh [group] [iface]
#
# SUPERSEDED by scripts/obs06-embed-check.sh (OBS-06). This one listens to
# whatever the running OBS is playing, and at the 2026-09-23 bench that was
# nothing — so it could not tell a broken path from a silent programme.
# The OBS-06 check brings its own tone and answers the channel-map
# question too. Kept for its history; use the other one.
#
# The machine half is `scripts/obs05-embed-acceptance.sh`: it checks the
# SDP says the two things a Blackmagic converter needs before it will
# embed anything — a locked `ts-refclk:ptp` clock (PTP-02, 2026-09-20) and
# the native 16ch/125 µs shape (AUD-01, 2026-09-21). Neither alone is
# sufficient; both together were enough for the *pattern* generator.
#
# This is the other half, and it is yours: whether the sound OBS is
# playing arrives at an SDI monitor. It sets everything up, patches the
# converter, prints what it did, and then HOLDS until you press Ctrl-C.
#
# There is no agent waiting on this. Run it for as long as you like.
#
# Before you start:
#   1. PTP on and locked — LunaLux Bench, PTP clock tab.
#   2. OBS running, with something making noise on the programme bus.
#   3. The LunaLux 2110 output configured: Tools -> LunaLux 2110 Output,
#      audio on, "Audio shape on the wire" set to **SDI embed**.
#
# It RESETS the converter's SDI 1 receivers first rather than snapshotting
# around whatever was flowing — a deterministic start is worth more than
# preserving a stream nobody is watching (`reset-bench-to-known-good`).
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
. "$PWD/scripts/lib/fleet.sh" || exit 1

GROUP="${1:-239.21.10.5}"
IFACE="${2:-en5}"
BOX="${OBS05_BOX:-http://${LUNALUX_CONVERTER_A}:${LUNALUX_CONVERTER_A_PORT}}"
CONN="$BOX/x-nmos/connection/v1.1/single/receivers"
VID=15ca603c-a351-5d90-86c0-8d965fe6110b   # SDI 1
AUD=80f27354-3665-54d1-a157-ec3c6337db28   # SDI 1/Audio

OBS_DIR="$HOME/Library/Application Support/obs-studio"
PROGRAM_SDP="$OBS_DIR/plugin_config/lunalux-obs/program.sdp"
STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="docs/evidence/obs-05-ears-$STAMP"
mkdir -p "$OUT"

echo "OBS-05 — OBS audio to the converter's SDI"
echo "  evidence: $OUT"

# ---------------------------------------------------- 1. is it all ready?
REGION="${LUNALUX_PTP_CLOCK:-$HOME/Library/Caches/LunaLux/ptp-clock.v1}"
if [ ! -e "$REGION" ]; then
    echo
    echo "!! This machine's PTP service is not running, so the output will"
    echo "!! declare localmac and the converter will refuse the audio"
    echo "!! outright (measured 2026-09-20)."
    echo "!!"
    echo "!! Switch PTP on in LunaLux Bench's Settings and run this again."
    exit 1
fi

if [ ! -s "$PROGRAM_SDP" ]; then
    echo
    echo "!! The LunaLux 2110 output is not sending."
    echo "!! In OBS: Tools -> LunaLux 2110 Output, then start it."
    echo "!! (It writes its stream description to $PROGRAM_SDP.)"
    exit 1
fi
cp "$PROGRAM_SDP" "$OUT/01-obs-output.sdp"

echo
echo "==> what OBS is sending"
MISSING=0
if grep -q "ts-refclk:ptp=" "$OUT/01-obs-output.sdp"; then
    echo "    clock  $(grep -m1 'ts-refclk' "$OUT/01-obs-output.sdp" | tr -d '\r')"
else
    echo "    clock  localmac — the converter will refuse this audio."
    MISSING=1
fi
if grep -q "L24/48000/16" "$OUT/01-obs-output.sdp" && grep -q "a=ptime:0.125" "$OUT/01-obs-output.sdp"; then
    echo "    shape  16 channels at 125 µs — the shape it embeds"
else
    echo "    shape  NOT 16ch/125µs — the converter will accept this and embed nothing."
    echo "           In OBS: Tools -> LunaLux 2110 Output -> Audio shape -> SDI embed."
    MISSING=1
fi
if [ "$MISSING" = 1 ]; then
    echo
    echo "!! Fix the above first: both halves are needed and neither alone is"
    echo "!! sufficient. Stopping rather than sending you to listen to silence."
    exit 1
fi

# ------------------------------------------------- 2. reset, then patch
restore() {
    status=$?
    trap - EXIT INT TERM HUP QUIT
    echo
    echo "==> unpatching SDI 1 and SDI 1/Audio"
    for id in "$VID" "$AUD"; do
        curl -s --max-time 8 -X PATCH -H 'Content-Type: application/json' \
            -d '{"master_enable": false, "activation": {"mode": "activate_immediate"}}' \
            "$CONN/$id/staged" > /dev/null || true
    done
    echo "    done. The table for your answer is in $OUT/."
    exit $status
}
trap restore EXIT INT TERM HUP QUIT

echo
echo "==> resetting SDI 1's receivers"
for id in "$VID" "$AUD"; do
    curl -s --max-time 8 -X PATCH -H 'Content-Type: application/json' \
        -d '{"master_enable": false, "activation": {"mode": "activate_immediate"}}' \
        "$CONN/$id/staged" > /dev/null || true
done
sleep 1

echo
echo "==> patching OBS's two essences onto SDI 1, separately"
# Separately, because the box refuses any two-media SDP on one receiver
# (NMOS-FIX-02's bisection, unchanged).
python3 "${OBS05_PATCH:-../lunalux-engine/scripts/ptp02-patch.py}" "$OUT/01-obs-output.sdp" \
    || { echo "!! could not patch the converter — is $BOX reachable?"; exit 1; }

cat > "$OUT/02-mapping-table.md" <<'TABLE'
# OBS-05 — what came out of the SDI, by ear

The plugin's carve (`src/audio-fan.h`): **OBS channel n goes to wire
channel n, and wire channels above the mix are silent.** A stereo mix is
therefore on wire channels 1 and 2 — SDI audio group 1, pair 1.

Fill this in at the monitor. "—" means you heard nothing, which for
channels 3 upwards is the correct answer.

| SDI channel | what you heard | expected |
|---|---|---|
| 1  |  | the OBS mix, left  |
| 2  |  | the OBS mix, right |
| 3  |  | silence |
| 4  |  | silence |
| 5–16 |  | silence |

Notes (anything that surprised you):
TABLE

cat <<EOF

--------------------------------------------------------------------
 Everything a machine can check has passed. The rest is your ears.

 Listen to SDI 1's audio on the monitor.

   - The OBS programme on pair 1, and nothing on the other pairs
     -> OBS audio embeds. The arc that started at the 2026-09-20 bench
        day is closed for OBS as well as for the pattern generator.

   - Silence everywhere
     -> a real measured finding, not a bug to hide. Note it in
        $OUT/02-mapping-table.md and say what the SDP said.

   - Sound on a pair it should not be on
     -> the carve in src/audio-fan.h is wrong. Write down which pair.

 A table to fill in: $OUT/02-mapping-table.md

 Press Ctrl-C when you are done — the converter goes back to unpatched.
--------------------------------------------------------------------
EOF

while true; do sleep 3600; done
