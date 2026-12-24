#!/bin/bash
# OBS-22: OBS's raw picture and its PyroWave twin into the A and B of a
# difference tile on another machine — MV-32's step, with OBS in place of
# the pattern, unattended.
#
#   scripts/obs22-difference.sh [--wall Mac B] [--bpp 1.0] [--group 239.21.122.1]
#
# This Mac's OBS shows bars (with a tone) at 1080p60 and sends them raw on
# en5 to a scratch group, with Also send PyroWave ticked: the twin four
# ports along on the same group. On the wall host (Mac B) a headless
# wall of one difference tile runs for 45 s (the bench rule); the output's
# picture is routed to its A and the twin to its B through the wall host's
# own Connections (`/api/connections/patch`, the page's call), found by
# name as NMOS advertises them. The wall's log says whether the two were
# matched and the PSNR; its page and a snapshot are kept.
#
# It is the machine half of the owner's look. The owner's own is OBS
# Display Capture of full-motion video, routed from the Connections page,
# with eyes on the tile.
#
# Installs this branch's plugin for the run and puts back the one that was
# installed, holds and restores the owner's OBS configuration
# (scripts/lib/owner-obs-config.sh), takes the gate lock here and on the
# wall host, unroutes both inputs and stops the wall afterwards.
# Evidence: docs/evidence/obs-22-difference-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
. "$REPO/scripts/lib/fleet.sh" || exit 1
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
[ -f "$ENGINE/scripts/lib-gate-lock.sh" ] || ENGINE="$REPO/../../lunalux-engine"

WALL_HOST=${LUNALUX_MAC_B}
BPP=1.0
GROUP=239.21.122.1
while [ $# -gt 0 ]; do
    case "$1" in
        --wall) WALL_HOST="$2"; shift 2 ;;
        --bpp) BPP="$2"; shift 2 ;;
        --group) GROUP="$2"; shift 2 ;;
        *) echo "obs22: unknown argument $1" >&2; exit 2 ;;
    esac
done
IFACE="${OBS22_IFACE:-en5}"
WALL_IFACE="${OBS22_WALL_IFACE:-en0}"
DEST="$GROUP:5004"
LABEL="OBS-22 check"
WALL_NAME="OBS-22 difference"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
TWIN_SDP="$PLUGIN_CONFIG_DIR/program-pyrowave.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
NAME="LunaLuxObs22Diff"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs22-difference-$STAMP"
OUT="$REPO/docs/evidence/obs-22-difference-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
OBS_LOG="$WORK/obs.log"
REMOTE="/tmp/obs22-$STAMP"
# Not under $WORK: ssh refuses a ControlPath with a space in it.
CP="/tmp/obs22-ssh-$$.sock"
mkdir -p "$WORK" "$OUT"
R() { ssh -o BatchMode=yes -o ControlMaster=auto -o ControlPath="$CP" -o ControlPersist=120 "$WALL_HOST" "$@"; }
log() { echo "$(date +%H:%M:%S) $*" | tee -a "$OUT/marks.txt"; }

OBS_PID=""
WALL_LOCKED=""
ROUTED=""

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

cleanup() {
    status=$?
    trap - EXIT INT TERM HUP QUIT
    if [ -n "$ROUTED" ]; then
        for r in 3 4; do unpatch "$r" "unroute-$r" > /dev/null 2>&1; done
        echo "unrouted the difference tile's A and B"
    fi
    if [ -n "$WALL_LOCKED" ]; then
        R "pkill -f '$REMOTE/wall' 2>/dev/null; sleep 1; rm -rf '$REMOTE'; rmdir /tmp/lunalux-gate.lock.d 2>/dev/null; rm -f /tmp/lunalux-gate.lock.info" 2>/dev/null
        echo "stopped the wall on $WALL_HOST and released its gate lock"
    fi
    stop_obs
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$TWIN_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    if [ -d "$PLUGIN_BACKUP" ]; then
        rm -rf "$INSTALLED"
        mv "$PLUGIN_BACKUP" "$INSTALLED"
        echo "put back the plugin that was installed"
    fi
    ssh -o ControlPath="$CP" -O exit "$WALL_HOST" 2>/dev/null
    type gate_lock_release > /dev/null 2>&1 && gate_lock_release
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

if pgrep -xq OBS; then
    echo "obs22: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs22: build the plugin first (scripts/build.sh)" >&2; exit 2; }

. "$ENGINE/scripts/lib-gate-lock.sh"
gate_lock_acquire
echo "OBS-22 difference tile (obs22-difference.sh, pid $$) since $(date '+%H:%M:%S')" > "$GATE_LOCK_INFO"
trap cleanup EXIT INT TERM HUP QUIT
# The wall host's lock, in the mkdir form lib-gate-lock.sh takes on a Mac.
R 'for i in $(seq 1 120); do mkdir /tmp/lunalux-gate.lock.d 2>/dev/null && echo "OBS-22 from '"$LUNALUX_MAC_A"' since $(date +%T)" > /tmp/lunalux-gate.lock.info && exit 0; sleep 1; done; exit 1' \
    || { echo "obs22: $WALL_HOST's gate lock stayed busy" >&2; exit 1; }
WALL_LOCKED=1

log "OBS on $(hostname -s) $IFACE: raw to $DEST, the PyroWave twin at $BPP bpp to $GROUP:5008; wall on $WALL_HOST"
owner_config_save || exit 1
[ -d "$INSTALLED" ] && mv "$INSTALLED" "$PLUGIN_BACKUP"
mkdir -p "$(dirname "$INSTALLED")"
cp -R "$BRANCH_PLUGIN" "$INSTALLED"
mkdir -p "$PLUGIN_CONFIG_DIR" "$OBS_DIR/basic/scenes" "$PROFILE_DIR"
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
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds 120 > /dev/null
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size 1920x1080 \
    --source-name "Bars" --scene-name "Program" > /dev/null
python3 - "$OUTPUT_CONFIG" "$DEST" "$IFACE" "$LABEL" "$BPP" <<'PY'
import json, os, sys
path, destination, iface, label, bpp = sys.argv[1:6]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": destination, "interface": iface, "label": label, "send": True,
    "video": True, "audio": True, "audio_destination": "", "audio_channels": 2,
    "audio_shape": "2110", "codec": "raw", "large_packets": False,
    "audio_margin": "low", "take": "live", "twin": True, "twin_bpp": float(bpp),
})
json.dump(settings, open(path, "w"), indent=4)
PY

rm -f "$PROGRAM_SDP" "$TWIN_SDP" "$OBS_DIR/.sentinel/"run_* 2>/dev/null
/Applications/OBS.app/Contents/MacOS/OBS --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$OBS_LOG" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 90); do
    [ -s "$TWIN_SDP" ] && break
    kill -0 "$OBS_PID" 2>/dev/null || break
    sleep 0.5
done
if [ ! -s "$TWIN_SDP" ]; then
    log "the output or its twin never started"
    grep "\[lunalux\]" "$OBS_LOG" | tail -15
    exit 1
fi
cp "$PROGRAM_SDP" "$OUT/program.sdp"
cp "$TWIN_SDP" "$OUT/twin.sdp"
log "OBS is sending both"

log "wall on $WALL_HOST: one difference tile, 45 s"
R "mkdir -p '$REMOTE' && cd '$REMOTE' && ln -sf ~/Applications/LunaLux/bin/lunalux-multiview wall && \
    nohup ./wall --name '$WALL_NAME' --layout difference --headless --iface $WALL_IFACE \
    --duration 45 --snapshot wall.png --snapshot-after 40 > wall.log 2>&1 &"
START=$(date +%s)
at() { while [ $(( $(date +%s) - START )) -lt "$1" ]; do sleep 0.2; done; }

# The output's picture and its twin on this Mac's node, the tile's A and B
# on the wall host's, as the wall host's Connections lists them.
find_in_connections() {
    R 'curl -s -m 3 127.0.0.1:7810/api/connections' > "$OUT/connections.json"
    python3 - "$OUT/connections.json" "$LABEL" "$WALL_NAME" <<'PY'
import json, sys
view = json.load(open(sys.argv[1]))
label, wall = sys.argv[2], sys.argv[3]
found = {}
for node in view.get("nodes", []):
    for device in node.get("devices", []):
        for s in device.get("sources", []):
            name = s.get("name", "")
            if s.get("essence") == "video" and name.endswith(f"{label} — video"):
                found["raw"] = (node["key"], s["id"], name)
            if s.get("essence") == "video" and name.endswith(f"{label} · PyroWave"):
                found["twin"] = (node["key"], s["id"], name)
        for r in device.get("destinations", []):
            name = r.get("name", "")
            if r.get("essence") == "video" and wall in name and name.endswith(" · A"):
                found["a"] = (node["key"], r["id"], name)
            if r.get("essence") == "video" and wall in name and name.endswith(" · B"):
                found["b"] = (node["key"], r["id"], name)
if len(found) < 4:
    sys.exit(1)
for k in ("raw", "twin", "a", "b"):
    print(*found[k], sep="\t")
PY
}
ids=""
for _ in $(seq 1 12); do
    ids=$(find_in_connections) && break
    sleep 1
done
line() { sed -n "${1}p" "$OUT/ids.txt"; }
if [ -n "$ids" ]; then
    VIA=connections
    echo "$ids" > "$OUT/ids.txt"
    log "found in $WALL_HOST's Connections: $(cut -f3 "$OUT/ids.txt" | tr '\n' '|')"
else
    # What a controller does under Connections: an IS-05 activation on
    # each receiver with the sender's own description. Used when the wall
    # host's Connections cannot see this Mac's node (the reason is kept).
    VIA=is05
    python3 - "$OUT/connections.json" <<'PY' | tee -a "$OUT/marks.txt"
import json, sys
for node in json.load(open(sys.argv[1])).get("nodes", []):
    if not node.get("is_self") and not node.get("reachable", True):
        print(f"  {node['key']}: not reachable from the wall host's Connections: {node.get('detail')}")
PY
    log "routing through $WALL_HOST's own IS-05 with OBS's descriptions instead"
    awk '/^m=/{media=1} /^m=video/{keep=1} /^m=audio/{keep=0} !media||keep' "$OUT/program.sdp" > "$OUT/picture.sdp"
    # The node listens on the host's own address, as obs21's wall does.
    WALL_NODE="$(R "ipconfig getifaddr $WALL_IFACE"):7811"
    R "curl -s -m 3 $WALL_NODE/x-nmos/node/v1.3/receivers" > "$OUT/receivers.json"
    python3 - "$OUT/receivers.json" "$WALL_NAME" > "$OUT/ids.txt" <<'PY'
import json, sys
wall = sys.argv[2]
found = {}
for r in json.load(open(sys.argv[1])):
    label = r.get("label", "")
    if wall in label and label.endswith(" · A") and "video" in r.get("format", ""):
        found["a"] = r["id"]
    if wall in label and label.endswith(" · B") and "video" in r.get("format", ""):
        found["b"] = r["id"]
print("\n\n" + found.get("a", "") + "\n" + found.get("b", ""))
PY
    [ -n "$(line 3)" ] && [ -n "$(line 4)" ] || { log "the tile's A and B are not on $WALL_HOST's node"; exit 1; }
fi
patch() { # sender-line receiver-line name
    local s r body
    s=$(line "$1"); r=$(line "$2")
    if [ "$VIA" = connections ]; then
        body=$(printf '{"from_node":"%s","sender":"%s","to_node":"%s","receiver":"%s","follow_audio":false}' \
            "$(echo "$s" | cut -f1)" "$(echo "$s" | cut -f2)" "$(echo "$r" | cut -f1)" "$(echo "$r" | cut -f2)")
        R "curl -s -m 5 -X POST 127.0.0.1:7810/api/connections/patch -H 'Content-Type: application/json' -d '$body'" > "$OUT/$3.json"
    else
        local file
        file="$OUT/picture.sdp"; [ "$1" = 2 ] && file="$OUT/twin.sdp"
        python3 -c 'import json, sys
print(json.dumps({"sender_id": None, "master_enable": True,
                  "activation": {"mode": "activate_immediate"},
                  "transport_file": {"data": open(sys.argv[1]).read(), "type": "application/sdp"}}))' "$file" > "$WORK/body.json"
        scp -q -o ControlPath="$CP" "$WORK/body.json" "$WALL_HOST:$REMOTE/body.json"
        R "curl -s -m 5 -w ' %{http_code}' -X PATCH -H 'Content-Type: application/json' -d @$REMOTE/body.json $WALL_NODE/x-nmos/connection/v1.1/single/receivers/$r/staged" > "$OUT/$3.json"
    fi
    log "$3: $(head -c 200 "$OUT/$3.json")"
}
unpatch() { # receiver-line name
    local r body
    r=$(line "$1")
    if [ "$VIA" = connections ]; then
        body=$(printf '{"node":"%s","receiver":"%s"}' "$(echo "$r" | cut -f1)" "$(echo "$r" | cut -f2)")
        R "curl -s -m 5 -X POST 127.0.0.1:7810/api/connections/unpatch -H 'Content-Type: application/json' -d '$body'" > "$OUT/$2.json"
    else
        R "curl -s -m 5 -X PATCH -H 'Content-Type: application/json' -d '{\"sender_id\": null, \"master_enable\": false, \"activation\": {\"mode\": \"activate_immediate\"}}' $WALL_NODE/x-nmos/connection/v1.1/single/receivers/$r/staged" > "$OUT/$2.json"
    fi
}

patch 1 3 route-raw-to-a
patch 2 4 route-twin-to-b
ROUTED=1
at 20
PAGE=$(R "grep -o 'settings at http://127.0.0.1:[0-9]*' '$REMOTE/wall.log' | grep -o '[0-9]*$'")
R "curl -s -m 3 127.0.0.1:$PAGE/api/v1/wall" > "$OUT/wall-api.json"
log "the wall's page ($PAGE) saved"
at 47
sleep 2
R "cat '$REMOTE/wall.log'" > "$OUT/wall.log"
scp -q -o ControlPath="$CP" "$WALL_HOST:$REMOTE/wall.png" "$OUT/wall.png" 2>/dev/null
grep -E "\[lunalux\]" "$OBS_LOG" > "$OUT/obs-lunalux.log"
echo
echo "obs22: the difference tile, as the wall said it:"
grep -i "difference tile" "$OUT/wall.log" | tail -6 | tee "$OUT/difference.txt"
echo "evidence: $OUT"
grep -q -i "psnr" "$OUT/difference.txt"
