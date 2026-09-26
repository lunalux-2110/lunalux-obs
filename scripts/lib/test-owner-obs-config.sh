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
    printf '{\n    "nmos_key": "663dca58",\n    "send": false\n}' \
        > "$SCRATCH/obs/plugin_config/lunalux-obs/output.json.bak"
}
run() { # run <bash that sources the helper and does something>
    OBS_DIR="$SCRATCH/obs" REPO="$SCRATCH/repo" bash -c \
        ". scripts/lib/owner-obs-config.sh; $1" > /dev/null
}
sum() { cat "$SCRATCH/obs/global.ini" "$SCRATCH/obs/user.ini" \
    "$SCRATCH/obs/plugin_config/obs-websocket/config.json" \
    "$SCRATCH/obs/plugin_config/lunalux-obs/output.json" \
    "$SCRATCH/obs/plugin_config/lunalux-obs/output.json.bak" 2>/dev/null | shasum; }
OUTPUT="$SCRATCH/obs/plugin_config/lunalux-obs/output.json"
# The plugin saves as libobs does: output.json.tmp written, the old
# output.json moved to .bak, the .tmp renamed into place (OBS-10).
save_like_obs() {
    local dir="$OBS_DIR/plugin_config/lunalux-obs"
    echo "$1" > "$dir/output.json.tmp"
    [ -f "$dir/output.json" ] && mv "$dir/output.json" "$dir/output.json.bak"
    mv "$dir/output.json.tmp" "$dir/output.json"
}
export -f save_like_obs

echo "a run holds the output off and puts everything back byte for byte"
fresh; BEFORE="$(sum)"
run 'owner_config_save; owner_output_hold_off
     python3 -c "import json;print(json.load(open(\"$OBS_DIR/plugin_config/lunalux-obs/output.json\"))[\"send\"])" > "$REPO/during"
     echo changed > "$OBS_DIR/global.ini"; echo changed > "$OBS_DIR/user.ini"
     owner_config_restore'
check "send was false during the run" '[ "$(cat "$SCRATCH/repo/during")" = False ]'
check "all five files are what they were" '[ "$(sum)" = "$BEFORE" ]'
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

echo "OBS saving the output twice during a run: output.json.bak is the owner's again"
fresh; BEFORE="$(sum)"
run 'owner_config_save; owner_output_hold_off
     save_like_obs "{\"label\": \"run 1\", \"send\": true}"
     save_like_obs "{\"label\": \"run 2\", \"send\": true}"
     owner_config_restore'
check "output.json and output.json.bak are what they were" '[ "$(sum)" = "$BEFORE" ]'

echo "no output.json.bak before the run: the one OBS made is removed"
fresh; rm -f "$OUTPUT.bak"
run 'owner_config_save; save_like_obs "{\"send\": true}"; owner_config_restore'
check "no .bak with this run's settings is left" '[ ! -e "$OUTPUT.bak" ]'
check "output.json is the owner's" 'grep -q 663dca58 "$OUTPUT"'

echo "no output.json at all: nothing the plugin could fall back to is left"
fresh; rm -f "$OUTPUT" "$OUTPUT.bak"
run 'owner_config_save; save_like_obs "{\"send\": true}"; save_like_obs "{\"send\": true}"; owner_config_restore'
check "neither output.json nor its .bak" '[ ! -e "$OUTPUT" ] && [ ! -e "$OUTPUT.bak" ]'

echo "restoring twice is harmless"
fresh; BEFORE="$(sum)"
run 'owner_config_save; owner_output_hold_off; owner_config_restore; owner_config_restore'
check "unchanged" '[ "$(sum)" = "$BEFORE" ]'

# The restore only helps if the trap runs it, and a trap handler that
# returns instead of exiting lets the script carry on (TOOL-04: a TERMed
# obs07-acceptance.sh restored, then launched OBS twice more against the
# owner's restored configuration, and nothing restored after that). So every
# script with an exit trap must trap the signals a dropped SSH session
# sends, and its handler must end in `exit`.
echo "every script's exit trap covers HUP and QUIT, and its handler exits"
for script in scripts/*.sh; do
    line="$(grep -nE '^trap [a-z_]+ EXIT' "$script" | head -1)"
    [ -n "$line" ] || continue
    number="${line%%:*}"; handler="$(echo "${line#*:}" | awk '{print $2}')"
    check "$script traps EXIT INT TERM HUP QUIT" \
        'grep -qE "^trap $handler EXIT INT TERM HUP QUIT\$" "$script"'
    # The handler's closing brace is the last lone `}` above the trap line
    # (a heredoc inside it can hold a `}` of its own, so not the first).
    last="$(head -n "$number" "$script" | awk '/^}$/ {before = previous} {previous = $0} END {print before}')"
    check "$script: $handler() ends in exit" 'echo "$last" | grep -qE "^[[:space:]]*exit"'
done

echo
[ "$FAILED" = 0 ] && echo "owner-obs-config: all passed" || echo "owner-obs-config: FAILURES"
exit "$FAILED"
