#!/bin/bash
# The N-08 acceptance run: an OBS restart keeps what is on air. Unattended,
# on loopback, about two and a half minutes (most of it one lease running
# out after a `kill -9`).
#
#   scripts/n08-acceptance.sh
#
# ADR 0022 addendum §3: a client *leaving* — a clean quit, a crash, a lapsed
# lease — takes its resources off the wire but keeps the node's memory of
# their routing, and the same source registering again is routed where it
# was. Only a *removal* forgets: the operator deleting the source.
#
#   1. A fresh source, routed from IS-05, shows the picture.
#   2. OBS quits cleanly and opens again: the source is back on the node,
#      routed to the same stream, showing the picture, and was never told
#      a controller unrouted it. Nobody routed anything by hand.
#   3. OBS is killed (`kill -9`): the lease runs out, the source goes off
#      the node, OBS opens again, and the route comes back the same way.
#   4. OBS switches to another scene collection and back: the source leaves
#      with its collection and comes back routed.
#   5. The operator deletes the source: it is off the node and the node has
#      forgotten its route. A new source added after it comes back unrouted.
#
# Bench runs throughout, on this run's own settings file (so its node's
# routing memory is this run's too, beside that file). OBS configuration is
# backed up and restored exactly as scripts/obs08-acceptance.sh does.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
GLOBAL="$OBS_DIR/global.ini"
USER_INI="$OBS_DIR/user.ini"
OUTPUT_CONFIG="$OBS_DIR/plugin_config/lunalux-obs/output.json"
NAME="LunaLuxN08Acceptance"
OTHER="LunaLuxN08AcceptanceOther"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
OTHER_FILE="$OBS_DIR/basic/scenes/$OTHER.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
KIND="lunalux_2110_source"
SOURCE="Camera N08"
LATER="Camera N08 (added after)"

WORK="$REPO/build/n08-acceptance"
rm -rf "$WORK"
mkdir -p "$WORK"

PORT1=$((42000 + RANDOM % 1000))
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))
WIDTH=1280
HEIGHT=720
RATE=30

export LUNALUX_CONFIG="$WORK/config.toml"

PATTERN_PID=""
BENCH_PID=""
OBS_PID=""
FAILURES=0

note() { echo; echo "=== $* ==="; }

check() {
    if [ "$1" -eq 0 ]; then
        echo "PASS: $2"
    else
        echo "FAIL: $2"
        FAILURES=$((FAILURES + 1))
    fi
}

# A clean quit: SIGTERM, which OBS answers by closing its main window —
# the same path as Cmd-Q, SCRIPTING_SHUTDOWN and ClearSceneData included.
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

stop_bench() {
    [ -n "$BENCH_PID" ] || return 0
    kill "$BENCH_PID" 2>/dev/null
    wait "$BENCH_PID" 2>/dev/null
    BENCH_PID=""
}

cleanup() {
    status=$?
    note "cleaning up"
    stop_obs
    stop_bench
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    if [ -f "$WORK/websocket-config.bak" ]; then
        cp "$WORK/websocket-config.bak" "$WS_CONFIG"
        echo "restored obs-websocket config"
    fi
    if [ -f "$WORK/global.ini.bak" ]; then
        cp "$WORK/global.ini.bak" "$GLOBAL"
        echo "restored global.ini"
    fi
    if [ -f "$WORK/user.ini.bak" ]; then
        cp "$WORK/user.ini.bak" "$USER_INI"
        echo "restored user.ini"
    fi
    if [ -f "$WORK/output.json.bak" ]; then
        cp "$WORK/output.json.bak" "$OUTPUT_CONFIG"
        echo "restored the output's settings"
    fi
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak" "$OTHER_FILE" "$OTHER_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the acceptance scene collections and profile"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

receiver_id() {
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/receivers" | python3 -c '
import json, sys
want = sys.argv[1]
try:
    for receiver in json.load(sys.stdin):
        if receiver.get("label") == want:
            print(receiver["id"])
            break
except Exception:
    pass
' "$1"
}

# Waits up to $1 seconds for the receiver labelled $2 ($3 = "gone": to go).
wait_for_receiver() {
    local patience="$1" label="$2" gone="${3:-}"
    for _ in $(seq 1 $((patience * 2))); do
        local id
        id=$(receiver_id "$label")
        if [ -n "$gone" ]; then
            [ -z "$id" ] && return 0
        else
            [ -n "$id" ] && return 0
        fi
        sleep 0.5
    done
    return 1
}

# What IS-05 says receiver $1 is doing: "on <multicast or dest> <sender>" or
# "off".
active_of() {
    curl -s --max-time 5 \
        "http://127.0.0.1:$NODE_PORT/x-nmos/connection/v1.1/single/receivers/$1/active" |
        python3 -c '
import json, sys
try:
    active = json.load(sys.stdin)
except Exception:
    print("unreadable")
    sys.exit()
if not active.get("master_enable"):
    print("off")
else:
    leg = (active.get("transport_params") or [{}])[0]
    print("on", leg.get("destination_port"), active.get("sender_id"))
'
}

# Waits up to $1 seconds for receiver $2 to be on.
wait_for_on() {
    local patience="$1" id="$2"
    for _ in $(seq 1 $((patience * 2))); do
        case "$(active_of "$id")" in on*) return 0 ;; esac
        sleep 0.5
    done
    return 1
}

wait_for_log() {
    local patience="$1" text="$2"
    for _ in $(seq 1 $((patience * 2))); do
        grep -qF -- "$text" "$WORK/obs.log" && return 0
        sleep 0.5
    done
    return 1
}

obs() {
    python3 "$REPO/scripts/obs_request.py" "$@"
}

route() {
    # route <receiver id> <sdp file>
    python3 - "$NODE_PORT" "$1" "$2" <<'PY'
import json, sys, urllib.request
port, receiver_id, sdp_path = sys.argv[1:4]
body = json.dumps({
    "sender_id": "5b1e3c2a-7d4f-4e8a-9c1b-2a3d4e5f6071",
    "master_enable": True,
    "transport_file": {"type": "application/sdp", "data": open(sdp_path).read()},
    "activation": {"mode": "activate_immediate"},
}).encode()
url = f"http://127.0.0.1:{port}/x-nmos/connection/v1.1/single/receivers/{receiver_id}/staged"
request = urllib.request.Request(url, data=body, method="PATCH",
                                 headers={"Content-Type": "application/json"})
with urllib.request.urlopen(request, timeout=5) as answer:
    print(f"  IS-05 PATCH -> {answer.status}")
PY
}

# Whether the node's routing memory has an entry for the key the source
# with IS-04 id $1 registered under. The file is keyed by the node key, so
# this reads the identity file beside it to map id -> key.
remembered() {
    python3 - "$WORK" "$1" <<'PY'
import json, pathlib, sys
work, receiver_id = pathlib.Path(sys.argv[1]), sys.argv[2]
key = None
for line in (work / "nmos-node-state.txt").read_text().splitlines():
    name, _, value = line.partition("=")
    if value.strip() == receiver_id and name.strip().startswith("receiver:"):
        key = name.strip()[len("receiver:"):]
try:
    memory = json.loads((work / "nmos-node-state.active.json").read_text())
except FileNotFoundError:
    memory = {"receivers": {}}
print(f"  key {key}: {'remembered' if key in memory.get('receivers', {}) else 'not remembered'}")
sys.exit(0 if key in memory.get("receivers", {}) else 1)
PY
}

start_bench() {
    "$BENCH" --config "$LUNALUX_CONFIG" >> "$WORK/bench.log" 2>&1 &
    BENCH_PID=$!
    for _ in $(seq 1 40); do
        nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null && return 0
        sleep 0.25
    done
    echo "error: this machine's node never came up" >&2
    tail -20 "$WORK/bench.log" >&2
    return 1
}

launch_obs() {
    rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
    echo "--- OBS launch $(date +%T) ---" >> "$WORK/obs.log"
    /Applications/OBS.app/Contents/MacOS/OBS \
        --collection "$NAME" --profile "$NAME" --scene "Program" \
        --disable-updater --disable-shutdown-check \
        >> "$WORK/obs.log" 2>&1 &
    OBS_PID=$!
    for _ in $(seq 1 60); do
        nc -z 127.0.0.1 4455 2>/dev/null && break
        sleep 0.5
    done
    if ! nc -z 127.0.0.1 4455 2>/dev/null; then
        echo "error: obs-websocket never came up" >&2
        tail -40 "$WORK/obs.log" >&2
        return 1
    fi
    sleep 2
}

# Lines OBS logged since the last launch marker.
since_launch() {
    awk '/^--- OBS launch/ { buf = "" } { buf = buf $0 "\n" } END { printf "%s", buf }' \
        "$WORK/obs.log"
}

# Everything a restart has to show: back on the node as the same receiver,
# routed to the same stream, the picture, and never told it was unrouted.
check_came_back_routed() {
    local what="$1"
    wait_for_receiver 15 "$SOURCE"
    check $? "$what: the source is back on the node"
    local id
    id=$(receiver_id "$SOURCE")
    [ "$id" = "$SOURCE_ID" ]
    check $? "$what: as the same receiver ($id)"
    wait_for_on 10 "$SOURCE_ID"
    check $? "$what: routed where it was, with no controller action ($(active_of "$SOURCE_ID"))"
    sleep 4
    python3 "$REPO/scripts/obs_probe.py" --source "$SOURCE" --expect bars --save "$WORK/$2.bmp"
    check $? "$what: the source shows its picture"
    ! since_launch | grep -qF "'$SOURCE': a controller unrouted this source"
    check $? "$what: the source was never told a controller unrouted it"
}

note "the plugin"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/dev-install.sh." >&2
    exit 1
fi
echo "installed: $OBS_DIR/plugins/lunalux-obs.plugin"
if pgrep -x OBS > /dev/null; then
    echo "error: OBS is already running. Quit it first; this run needs its own." >&2
    trap - EXIT
    exit 1
fi

note "this run's settings (media interface lo0; bench :$BENCH_PORT, node :$NODE_PORT)"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench -p lunalux-pattern) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
"$BENCH" --config "$LUNALUX_CONFIG" --check > /dev/null || exit 1
python3 - "$LUNALUX_CONFIG" "$BENCH_PORT" "$NODE_PORT" "$WORK/results" <<'PY'
import re, sys
path, bench_port, node_port, results = sys.argv[1:5]
text = open(path).read()

def in_section(text, section, key, value):
    start = text.index(f"[{section}]")
    end = text.find("\n[", start + 1)
    end = len(text) if end == -1 else end
    body = re.sub(rf"(?m)^{key} = .*$", f"{key} = {value}", text[start:end], count=1)
    return text[:start] + body + text[end:]

text = in_section(text, "network", "interface", '"lo0"')
text = in_section(text, "bench", "port", bench_port)
text = in_section(text, "bench", "results", f'"{results}"')
text = in_section(text, "node", "port", node_port)
text = in_section(text, "node", "interface", '"lo0"')
open(path, "w").write(text)
PY

note "a stream: 127.0.0.1:$PORT1"
"$ENGINE/target/release/lunalux-pattern" bars \
    --size "${WIDTH}x${HEIGHT}" --rate "$RATE" --dest "127.0.0.1:$PORT1" \
    --sdp-out "$WORK/stream.sdp" > "$WORK/pattern.log" 2>&1 &
PATTERN_PID=$!
for _ in $(seq 1 40); do
    [ -s "$WORK/stream.sdp" ] && break
    sleep 0.25
done
[ -s "$WORK/stream.sdp" ] || { echo "error: lunalux-pattern produced no SDP" >&2; exit 1; }

note "OBS configuration (backed up, restored on exit)"
cp "$WS_CONFIG" "$WORK/websocket-config.bak"
cp "$GLOBAL" "$WORK/global.ini.bak"
[ -f "$USER_INI" ] && cp "$USER_INI" "$WORK/user.ini.bak"
if [ -f "$OUTPUT_CONFIG" ]; then
    cp "$OUTPUT_CONFIG" "$WORK/output.json.bak"
    python3 - "$OUTPUT_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
config = json.load(open(path))
config["send"] = False
json.dump(config, open(path, "w"))
PY
fi
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
with open(path) as handle:
    config = json.load(handle)
config["server_enabled"] = True
config["auth_required"] = False
config["server_port"] = 4455
with open(path, "w") as handle:
    json.dump(config, handle, indent=2)
PY
mkdir -p "$PROFILE_DIR"
cat > "$PROFILE_DIR/basic.ini" <<EOF
[General]
Name=$NAME

[Video]
BaseCX=$WIDTH
BaseCY=$HEIGHT
OutputCX=$WIDTH
OutputCY=$HEIGHT
FPSType=0
FPSCommon=$RATE
EOF
# An empty collection with one scene; the source is added the way an
# operator adds one.
python3 - "$SCENE_FILE" "$NAME" <<'PY'
import json, sys
path, name = sys.argv[1:3]
json.dump({
    "name": name,
    "current_scene": "Program",
    "current_program_scene": "Program",
    "scene_order": [{"name": "Program"}],
    "sources": [{
        "id": "scene", "versioned_id": "scene", "name": "Program",
        "settings": {"items": [], "id_counter": 0}, "mixers": 0,
    }],
}, open(path, "w"))
PY

start_bench || exit 1

note "1. a fresh source, routed from IS-05, shows the picture"
launch_obs || exit 1
obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$SOURCE\", \"inputKind\": \"$KIND\", \"inputSettings\": {}}" > /dev/null
wait_for_receiver 10 "$SOURCE"
check $? "the source is on the node"
SOURCE_ID=$(receiver_id "$SOURCE")
route "$SOURCE_ID" "$WORK/stream.sdp"
sleep 5
python3 "$REPO/scripts/obs_probe.py" --source "$SOURCE" --expect bars --save "$WORK/1-routed.bmp"
check $? "a controller routes it, and it shows the picture"
# Let OBS write the new source into the collection before anything below
# quits or kills it.
obs SaveSourceScreenshot "{\"sourceName\": \"$SOURCE\", \"imageFormat\": \"png\", \"imageFilePath\": \"$WORK/1-routed.png\"}" > /dev/null 2>&1
sleep 2

note "2. OBS quits cleanly and opens again"
stop_obs
wait_for_receiver 10 "$SOURCE" gone
check $? "quitting takes the source off the node"
grep -qF "[lunalux] '$SOURCE': off the node while OBS closes its scenes" "$WORK/obs.log"
check $? "and the source says it is leaving, not deleted"
remembered "$SOURCE_ID"
check $? "the node still remembers its route while OBS is closed"
launch_obs || exit 1
check_came_back_routed "after a quit" 2-reopened

note "3. OBS is killed (kill -9); the lease runs out; OBS opens again"
kill -9 "$OBS_PID" 2>/dev/null
OBS_PID=""
KILLED_AT=$(date +%s)
wait_for_receiver 60 "$SOURCE" gone
check $? "the lapsed lease takes the source off the node"
echo "  gone $(( $(date +%s) - KILLED_AT )) s after the kill"
remembered "$SOURCE_ID"
check $? "and the node still remembers its route"
launch_obs || exit 1
check_came_back_routed "after a crash" 3-after-crash

note "4. OBS switches scene collection and back"
obs CreateSceneCollection "{\"sceneCollectionName\": \"$OTHER\"}" > /dev/null
wait_for_receiver 10 "$SOURCE" gone
check $? "closing its collection takes the source off the node"
remembered "$SOURCE_ID"
check $? "and keeps its route"
# From here the frontend's "changed" has fired: a later deletion is one.
echo "--- OBS launch $(date +%T) (collection switched back, same process) ---" >> "$WORK/obs.log"
obs SetCurrentSceneCollection "{\"sceneCollectionName\": \"$NAME\"}" > /dev/null
check_came_back_routed "after a collection switch" 4-collection

note "5. the operator deletes the source"
obs RemoveInput "{\"inputName\": \"$SOURCE\"}" > /dev/null
wait_for_receiver 10 "$SOURCE" gone
check $? "deleting the source takes it off the node"
grep -qF "[lunalux] '$SOURCE': deleted, so it is off the node" "$WORK/obs.log"
check $? "and the source says it was deleted"
! remembered "$SOURCE_ID"
check $? "the node has forgotten its route"
obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$LATER\", \"inputKind\": \"$KIND\", \"inputSettings\": {}}" > /dev/null
wait_for_receiver 10 "$LATER"
LATER_ID=$(receiver_id "$LATER")
sleep 3
[ "$(active_of "$LATER_ID")" = "off" ]
check $? "a new source added after it comes back unrouted"

note "what OBS logged"
grep -i "lunalux" "$WORK/obs.log" | grep -iE "node|route|receiving|deleted|leav|---" | sed 's/^/  /' | tail -40

stop_obs
note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "N-08 acceptance: all criteria passed"
else
    echo "N-08 acceptance: $FAILURES failure(s)"
fi
echo "evidence: $WORK"
[ "$FAILURES" -eq 0 ]
