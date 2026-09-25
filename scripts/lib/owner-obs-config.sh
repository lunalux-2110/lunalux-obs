# The owner's OBS configuration, held for the length of an acceptance run
# and put back exactly afterwards. Sourced, not run:
#
#   . "$REPO/scripts/lib/owner-obs-config.sh"
#   trap cleanup EXIT INT TERM HUP QUIT    # cleanup: stop OBS, then
#                                          #   owner_config_restore
#   owner_config_save                      # before anything is touched
#   owner_output_hold_off                  # unless the output is under test
#
# Why this exists (TOOL-03). Every script that launches OBS changes the
# owner's OBS for its run — obs-websocket's config, `global.ini`, `user.ini`
# (OBS 32 keeps the current scene collection there, OBS-06 finding 2), and
# the output's `output.json`. Each script carried its own copy of the
# backup, and the copies drifted:
#
# - `acceptance.sh` and `nmos-acceptance.sh` never touched `output.json`,
#   so an owner who had left the output on (`send: true`) had it started by
#   every run — 1080p60 onto en5 for the run's length, once 71 M late
#   packets and a node too starved to answer (OBS-08).
# - Scripts that *did* back it up deleted it on the way out whenever there
#   was no backup — including when they had exited before taking one. That
#   deleted the output's `nmos_key`, its NMOS identity (OBS-07).
# - The plugin saves `output.json` the way libobs saves safely: a temporary
#   file, then the old one moved to `output.json.bak` (OBS-10 found it).
#   So after a run the `.bak` held the *run's* settings, and the plugin
#   reads the `.bak` whenever `output.json` is missing or unreadable
#   (`obs_data_create_from_json_file_safe`). An owner with no `output.json`
#   would have loaded the last acceptance run's output, `send: true`
#   included. The `.bak` is the owner's too — OBS-07 recovered the
#   output's `nmos_key` from it — so it is kept like the other files, not
#   deleted.
#
# So the rule, once, here:
#
# 1. Each file, the `.bak` included, is put back **byte for byte** if it
#    existed, and removed only if it did not exist before *and* the run
#    created it. Nothing is touched if `owner_config_save` never ran.
# 2. The backups live in a folder of this run's own, never in a work folder
#    a later run empties, so a run killed with -9 leaves them where the
#    next person can find them (the path is printed).
# 3. `owner_config_restore` belongs in the EXIT trap, **after OBS has
#    quit**: OBS writes its configuration as it exits, and a restore that
#    ran first would be overwritten.
#
# The caller sets OBS_DIR and REPO before sourcing.

: "${OBS_DIR:?set OBS_DIR before sourcing owner-obs-config.sh}"
: "${REPO:?set REPO before sourcing owner-obs-config.sh}"

OWNER_OUTPUT_CONFIG="$OBS_DIR/plugin_config/lunalux-obs/output.json"
OWNER_FILES=(
    "$OBS_DIR/plugin_config/obs-websocket/config.json"
    "$OBS_DIR/global.ini"
    "$OBS_DIR/user.ini"
    "$OWNER_OUTPUT_CONFIG"
    "$OWNER_OUTPUT_CONFIG.bak"
)
OWNER_BACKUP=""

# Back up the owner's five files. Call before changing any of them.
owner_config_save() {
    OWNER_BACKUP="$REPO/build/owner-obs-config/$(date +%Y%m%d-%H%M%S)-$$"
    mkdir -p "$OWNER_BACKUP" || { OWNER_BACKUP=""; return 1; }
    local index=0 file
    for file in "${OWNER_FILES[@]}"; do
        if [ -f "$file" ]; then
            cp -p "$file" "$OWNER_BACKUP/$index" || return 1
        else
            : > "$OWNER_BACKUP/$index.absent"
        fi
        index=$((index + 1))
    done
    echo "backed up the owner's OBS configuration: $OWNER_BACKUP"
}

# The output off for this run: an owner who left it on would otherwise
# have every acceptance OBS send onto the media network. No file means
# "off" already (the plugin's default), so there is nothing to write.
owner_output_hold_off() {
    [ -f "$OWNER_OUTPUT_CONFIG" ] || return 0
    python3 - "$OWNER_OUTPUT_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
try:
    settings = json.load(open(path))
except Exception:
    sys.exit(0)  # unreadable: the plugin will not start from it either
if settings.get("send"):
    settings["send"] = False
    json.dump(settings, open(path, "w"), indent=4)
    print("held the owner's LunaLux output off for this run (send: false)")
PY
}

# Put the five files back exactly. Safe to call more than once and when
# nothing was saved.
owner_config_restore() {
    [ -n "$OWNER_BACKUP" ] && [ -d "$OWNER_BACKUP" ] || return 0
    local index=0 file
    for file in "${OWNER_FILES[@]}"; do
        if [ -f "$OWNER_BACKUP/$index" ]; then
            # A rename, so nothing ever reads a half-written file — OBS, or
            # this script signalled mid-copy (output-acceptance.sh's rule).
            cp -p "$OWNER_BACKUP/$index" "$file.restoring.$$" &&
                mv "$file.restoring.$$" "$file"
        elif [ -f "$OWNER_BACKUP/$index.absent" ]; then
            rm -f "$file"
        fi
        index=$((index + 1))
    done
    rm -rf "$OWNER_BACKUP"
    OWNER_BACKUP=""
    echo "restored the owner's OBS configuration (websocket, global.ini, user.ini, output.json and its .bak)"
}
