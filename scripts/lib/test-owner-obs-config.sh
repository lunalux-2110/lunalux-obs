#!/bin/bash
# The owner-config helper against a scratch OBS directory — no OBS, no
# network, under a second. Run it after touching owner-obs-config.sh:
#
#   bash scripts/lib/test-owner-obs-config.sh
#
# What it pins is what went wrong before the helper existed (TOOL-03): a
# script that exited before it had backed anything up deleted the owner's
# output.json, and with it the output's NMOS identity (OBS-07).
set -u
cd "$(dirname "$0")/../.." || exit 1
SCRATCH="$(mktemp -d)"
trap 'rm -rf "$SCRATCH"' EXIT
FAILED=0
check() { if eval "$2"; then echo "  ok  $1"; else echo "  FAIL $1"; FAILED=1; fi; }

fresh() {
    rm -rf "$SCRATCH/obs" "$SCRATCH/repo"
    mkdir -p "$SCRATCH/obs/plugin_config/obs-websocket" \
        "$SCRATCH/obs/plugin_config/lunalux-obs" "$SCRATCH/repo/build"
    echo '{"server_enabled": false}' > "$SCRATCH/obs/plugin_config/obs-websocket/config.json"
    printf '[General]\nKeep=me\n' > "$SCRATCH/obs/global.ini"
    printf '[Basic]\nSceneCollection=Mine\n' > "$SCRATCH/obs/user.ini"
    printf '{\n    "nmos_key": "663dca58",\n    "send": true\n}' \
        > "$SCRATCH/obs/plugin_config/lunalux-obs/output.json"
}
run() { # run <bash that sources the helper and does something>
    OBS_DIR="$SCRATCH/obs" REPO="$SCRATCH/repo" bash -c \
        ". scripts/lib/owner-obs-config.sh; $1" > /dev/null
}
sum() { cat "$SCRATCH/obs/global.ini" "$SCRATCH/obs/user.ini" \
    "$SCRATCH/obs/plugin_config/obs-websocket/config.json" \
    "$SCRATCH/obs/plugin_config/lunalux-obs/output.json" 2>/dev/null | shasum; }
OUTPUT="$SCRATCH/obs/plugin_config/lunalux-obs/output.json"

echo "a run holds the output off and puts everything back byte for byte"
fresh; BEFORE="$(sum)"
run 'owner_config_save; owner_output_hold_off
     python3 -c "import json;print(json.load(open(\"$OBS_DIR/plugin_config/lunalux-obs/output.json\"))[\"send\"])" > "$REPO/during"
     echo changed > "$OBS_DIR/global.ini"; echo changed > "$OBS_DIR/user.ini"
     owner_config_restore'
check "send was false during the run" '[ "$(cat "$SCRATCH/repo/during")" = False ]'
check "all four files are what they were" '[ "$(sum)" = "$BEFORE" ]'
check "the backup folder is cleaned up" '[ -z "$(ls "$SCRATCH/repo/build/owner-obs-config" 2>/dev/null)" ]'

echo "a run that exits before saving touches nothing"
fresh; BEFORE="$(sum)"
run 'owner_config_restore'
check "output.json is still there, unchanged" '[ -f "$OUTPUT" ] && [ "$(sum)" = "$BEFORE" ]'

echo "a file the run created is removed; one it found is not"
fresh; rm -f "$OUTPUT"
run 'owner_config_save; echo "{\"send\": true}" > "$OBS_DIR/plugin_config/lunalux-obs/output.json"; owner_config_restore'
check "the output.json this run wrote is gone" '[ ! -e "$OUTPUT" ]'

echo "no output.json at all: holding off writes nothing"
fresh; rm -f "$OUTPUT"
run 'owner_config_save; owner_output_hold_off; owner_config_restore'
check "still no output.json" '[ ! -e "$OUTPUT" ]'

echo "restoring twice is harmless"
fresh; BEFORE="$(sum)"
run 'owner_config_save; owner_output_hold_off; owner_config_restore; owner_config_restore'
check "unchanged" '[ "$(sum)" = "$BEFORE" ]'

echo
[ "$FAILED" = 0 ] && echo "owner-obs-config: all passed" || echo "owner-obs-config: FAILURES"
exit "$FAILED"
