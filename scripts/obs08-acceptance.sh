#!/bin/bash
# The OBS-08 acceptance run: the OBS source just works — NMOS first, any
# number of them. Unattended, on loopback, about two minutes.
#
#   scripts/obs08-acceptance.sh
#
# Driven through a real OBS, a real LunaLux Bench and this machine's real
# NMOS node, with sources created the way an operator creates them — the
# "+" button, which is obs-websocket's CreateInput with no settings at all.
# Every test before OBS-08 used a source somebody had configured; the
# finding was that a fresh one did not work.
#
#   1. OBS starts before Bench: a fresh source says Bench is not running.
#   2. An old Bench (v0.2.4) is started instead: the source says it is too
#      old, and names it — not "not running" (finding 3).
#   3. The old Bench is quit and a current one started on the same port:
#      the source registers with no OBS restart (finding 2).
#   4. A fresh source defaults to NMOS mode and to this machine's media
#      interface — the one the settings file names — never "let the system
#      choose" (finding 4).
#   5. Routed from IS-05, the fresh source shows the picture, on that
#      interface, with nothing typed.
#   6. A second fresh source is its own NMOS receiver, is routed a
#      different stream, and both show their pictures at once.
#   7. Bench quits and comes back: both are on the node again, no restart.
#   8. A source saved before OBS-08, with an SDP pasted and no mode, keeps
#      playing its SDP, in SDP mode, and is off the node.
#   9. A source pointed at the NIC holding the default route says so.
#
# This run's "media interface" is lo0, set in its own settings file: the
# check is that a fresh source joins where the settings say, and loopback
# is where a self-contained check can receive a stream. The same check on
# the real media network, with real converter flows, is
# scripts/obs08-multi-source.sh.
#
# It touches the user's OBS configuration and puts everything back, exactly
# as scripts/nmos-acceptance.sh does (obs-websocket's config, global.ini
# and user.ini). LunaLux's own settings are not touched: this run has a
# settings file of its own, which Bench and the plugin read through
# $LUNALUX_CONFIG.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
GLOBAL="$OBS_DIR/global.ini"
USER_INI="$OBS_DIR/user.ini"
# The output's own saved settings. An operator who left the output on gets
# it started by every OBS launch — including this run's, which would then
# send 1080p60 onto the media network and contend with the receivers under
# test (it did, the first time: 71 million late packets and a node too
# starved to answer). Off for the run, and put back after.
OUTPUT_CONFIG="$OBS_DIR/plugin_config/lunalux-obs/output.json"
NAME="LunaLuxObs08Acceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
KIND="lunalux_2110_source"
LEGACY="Legacy (pasted SDP)"
FRESH1="Fresh 1"
FRESH2="Fresh 2"

WORK="$REPO/build/obs08-acceptance"
rm -rf "$WORK"
mkdir -p "$WORK"

PORT1=$((41000 + RANDOM % 1000))
PORT2=$((PORT1 + 10))
PORT3=$((PORT1 + 20))
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))
# Small on purpose. This run is about whether each thing works, not about
# how many 1080p60s this Mac holds — that is measured on the real network
# (obs08-multi-source.sh). Three 1080p60s on loopback, each seen by every
# source's BPF tap, starve the machine and prove nothing about a source.
WIDTH=1280
HEIGHT=720
RATE=30

export LUNALUX_CONFIG="$WORK/config.toml"

PATTERN1_PID=""
PATTERN2_PID=""
PATTERN3_PID=""
BENCH_PID=""
OLD_PID=""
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

stop_old() {
    [ -n "$OLD_PID" ] || return 0
    kill "$OLD_PID" 2>/dev/null
    wait "$OLD_PID" 2>/dev/null
    OLD_PID=""
}

cleanup() {
    status=$?
    note "cleaning up"
    stop_obs
    stop_bench
    stop_old
    [ -n "$PATTERN1_PID" ] && kill "$PATTERN1_PID" 2>/dev/null
    [ -n "$PATTERN2_PID" ] && kill "$PATTERN2_PID" 2>/dev/null
    [ -n "$PATTERN3_PID" ] && kill "$PATTERN3_PID" 2>/dev/null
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
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the acceptance scene collection and profile"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

receivers() {
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/receivers"
}

receiver_id() {
    receivers | python3 -c '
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

# Waits up to $1 seconds for OBS's log to contain $2 (a fixed string).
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
    "sender_id": None,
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

# The "+" button: a new source, and nothing in its settings. Added to the
# scene so its picture can be screenshotted.
add_fresh_source() {
    obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$1\", \"inputKind\": \"$KIND\", \"inputSettings\": {}}" > /dev/null
}

pattern() {
    # pattern <port> <sdp out> <log>
    "$ENGINE/target/release/lunalux-pattern" bars \
        --size "${WIDTH}x${HEIGHT}" --rate "$RATE" --dest "127.0.0.1:$1" \
        --sdp-out "$2" > "$3" 2>&1 &
    echo $!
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

# Three, one per source: these are unicast, and a unicast port is one
# socket's (two sources on one *multicast* group is fine, and is checked on
# the real network by obs08-multi-source.sh).
note "three streams: 127.0.0.1:$PORT1 (pasted), :$PORT2 and :$PORT3 (routed)"
PATTERN1_PID=$(pattern "$PORT1" "$WORK/stream1.sdp" "$WORK/pattern1.log")
PATTERN2_PID=$(pattern "$PORT2" "$WORK/stream2.sdp" "$WORK/pattern2.log")
PATTERN3_PID=$(pattern "$PORT3" "$WORK/stream3.sdp" "$WORK/pattern3.log")
for _ in $(seq 1 40); do
    [ -s "$WORK/stream1.sdp" ] && [ -s "$WORK/stream2.sdp" ] && [ -s "$WORK/stream3.sdp" ] && break
    sleep 0.25
done
if [ ! -s "$WORK/stream1.sdp" ] || [ ! -s "$WORK/stream2.sdp" ] || [ ! -s "$WORK/stream3.sdp" ]; then
    echo "error: lunalux-pattern produced no SDP" >&2
    exit 1
fi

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
# The one saved source: made the way a pre-OBS-08 build saved it, with an
# SDP pasted and no mode at all (criterion 8).
python3 "$REPO/scripts/make_scene.py" \
    --out "$SCENE_FILE" --collection "$NAME" \
    --sdp-file "$WORK/stream1.sdp" --interface lo0 \
    --size "${WIDTH}x${HEIGHT}" --source-name "$LEGACY" \
    --scene-name "Program" || exit 1

note "1. OBS before Bench: a fresh source says Bench is not running"
launch_obs || exit 1
add_fresh_source "$FRESH1"
wait_for_log 6 "'$FRESH1': NMOS: not available. LunaLux Bench is not running."
check $? "with no Bench, a fresh source says Bench is not running"
FIRST_OBS=$OBS_PID

note "2. an old Bench (v0.2.4) on Bench's port: the source says it is too old"
python3 "$REPO/scripts/old_bench.py" --port "$BENCH_PORT" --version v0.2.4 &
OLD_PID=$!
wait_for_log 8 "'$FRESH1': NMOS: not available. LunaLux Bench v0.2.4 is running. It is too old"
check $? "with an old Bench running, the source names it and says it is too old"
grep -F "'$FRESH1': NMOS" "$WORK/obs.log" | tail -1 | sed 's/^/  /'

note "3. the old Bench quits, the current one starts: registered, no OBS restart"
stop_old
STARTED_AT=$(date +%s)
start_bench || exit 1
wait_for_receiver 10 "$FRESH1"
REGISTERED=$?
echo "  on the node $(( $(date +%s) - STARTED_AT )) s after Bench started"
[ "$REGISTERED" -eq 0 ] && [ "$OBS_PID" = "$FIRST_OBS" ] && kill -0 "$OBS_PID" 2>/dev/null
check $? "the same OBS process's source reaches the node once a current Bench runs"
wait_for_log 5 "'$FRESH1': NMOS: registered with this machine's node."
check $? "and says so in the log, the moment it happens"

note "4. a fresh source's defaults: NMOS, and this machine's media interface"
obs GetInputDefaultSettings "{\"inputKind\": \"$KIND\"}" > "$WORK/defaults.json"
python3 - "$WORK/defaults.json" <<'PY'
import json, sys
defaults = json.load(open(sys.argv[1]))["defaultInputSettings"]
print(f"  defaults: mode={defaults.get('mode')!r} interface={defaults.get('interface')!r}")
sys.exit(0 if defaults.get("mode") == "nmos" and defaults.get("interface") == "lo0" else 1)
PY
check $? "a new source defaults to NMOS mode on the interface the settings name"

note "5. route a stream to the fresh source: the picture, on lo0, nothing typed"
FRESH1_ID=$(receiver_id "$FRESH1")
route "$FRESH1_ID" "$WORK/stream2.sdp"
sleep 6
python3 "$REPO/scripts/obs_probe.py" --source "$FRESH1" --expect bars --save "$WORK/fresh1.bmp"
check $? "a fresh source shows the stream a controller routes to it"
grep -q "receiving ${WIDTH}x${HEIGHT} @ ${RATE}/1 .* on lo0" "$WORK/obs.log"
check $? "and receives it on the media interface, not the system's choice"

note "6. a second fresh source: its own receiver, its own stream, both at once"
add_fresh_source "$FRESH2"
wait_for_receiver 10 "$FRESH2"
FRESH2_ID=$(receiver_id "$FRESH2")
echo "  $FRESH1: $FRESH1_ID"
echo "  $FRESH2: ${FRESH2_ID:-none}"
[ -n "$FRESH2_ID" ] && [ "$FRESH2_ID" != "$FRESH1_ID" ]
check $? "the second source is a distinct NMOS receiver"
route "$FRESH2_ID" "$WORK/stream3.sdp"
sleep 6
python3 "$REPO/scripts/obs_probe.py" --source "$FRESH2" --expect bars --save "$WORK/fresh2.bmp" \
    && python3 "$REPO/scripts/obs_probe.py" --source "$FRESH1" --expect bars > /dev/null
check $? "both fresh sources show their own stream at the same time"

note "7. Bench quits and comes back: both sources back on the node, no restart"
stop_bench
wait_for_log 8 "'$FRESH1': NMOS: not available. LunaLux Bench is not running."
check $? "with Bench gone, the source says so"
start_bench || exit 1
wait_for_receiver 10 "$FRESH1" && wait_for_receiver 10 "$FRESH2"
check $? "both sources are back on the node after Bench restarts"

note "8. a source from before OBS-08 (SDP pasted, no mode) keeps playing it"
python3 "$REPO/scripts/obs_probe.py" --source "$LEGACY" --expect bars --save "$WORK/legacy.bmp"
check $? "the pasted SDP still plays"
obs GetInputSettings "{\"inputName\": \"$LEGACY\"}" > "$WORK/legacy-settings.json"
python3 - "$WORK/legacy-settings.json" <<'PY'
import json, sys
settings = json.load(open(sys.argv[1]))["inputSettings"]
print(f"  mode={settings.get('mode')!r} interface={settings.get('interface')!r}")
sys.exit(0 if settings.get("mode") == "sdp" and settings.get("interface") == "lo0" else 1)
PY
check $? "it is in SDP mode, with its saved interface kept"
[ -z "$(receiver_id "$LEGACY")" ]
check $? "and it is off the node: controllers cannot route to a pasted source"

note "9. a source pointed at the default route's NIC says so"
ROUTED_NIC=$(/sbin/route -n get default 2>/dev/null | awk '/interface:/ {print $2}')
if [ -n "$ROUTED_NIC" ]; then
    obs SetInputSettings "{\"inputName\": \"$FRESH2\", \"inputSettings\": {\"interface\": \"$ROUTED_NIC\"}, \"overlay\": true}" > /dev/null
    wait_for_log 5 "'$FRESH2': $ROUTED_NIC has this machine's default route."
    check $? "joining on $ROUTED_NIC (the default route's) is warned about, not silently done"
else
    echo "  (no default route on this machine; nothing to warn about)"
fi

note "what OBS logged"
grep -i "lunalux" "$WORK/obs.log" | grep -v "^.*sending on the system clock" | sed 's/^/  /' | tail -40

stop_obs
note "result"
if [ "$FAILURES" -eq 0 ]; then
    echo "OBS-08 acceptance: all criteria passed"
else
    echo "OBS-08 acceptance: $FAILURES failure(s)"
fi
echo "evidence: $WORK"
[ "$FAILURES" -eq 0 ]
