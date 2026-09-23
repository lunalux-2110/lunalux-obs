#!/bin/bash
# The N-03 acceptance run, start to finish, unattended.
#
#   scripts/nmos-acceptance.sh
#
# The brief's five criteria, driven through a real OBS, a real LunaLux
# Bench, and this machine's real NMOS node:
#
#   1. A LunaLux source created in OBS appears in the node's IS-04, under
#      the OBS source's own name, with no SDP typed anywhere.
#   2. Renaming the source in OBS moves the NMOS label and not the UUID.
#   3. A controller can route a stream *to* that source — the picture
#      arrives from an IS-05 patch, with the SDP box still empty.
#   4. Quitting OBS takes the resource off the node; relaunching brings it
#      back with the same UUID. `kill -9` does the same by lease expiry,
#      which is the crash case.
#   5. With Bench not running the source still works from a pasted SDP and
#      reports no NMOS presence, in the log, without a crash or a hang.
#
# Why not just look at the screen: looking proves it once, on one machine,
# to one person. This says *which* criterion failed, and it can be re-run
# against a new OBS major — which is not optional, because libobs has no
# stable ABI across major versions.
#
# It touches the user's OBS configuration and puts everything back, exactly
# as scripts/acceptance.sh does: obs-websocket's config, and global.ini's
# current collection and profile. Its own collection and profile are new
# files with names nothing else uses. LunaLux's own settings are *not*
# touched at all — this run gets a settings file of its own in the work
# directory, which both Bench and the plugin read through $LUNALUX_CONFIG.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
GLOBAL="$OBS_DIR/global.ini"
# OBS 32 keeps the *current* scene collection and profile in user.ini, not
# global.ini. Restoring only global.ini left every machine this ran on
# pointing at a collection this script then deleted, so the next ordinary
# launch of OBS rebuilt it empty — no mic, no desktop audio (OBS-06: the
# 2026-09-23 bench's OBS sent hours of digital silence that way).
USER_INI="$OBS_DIR/user.ini"
NAME="LunaLuxNmosAcceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
SOURCE_NAME="LunaLux Program"
RENAMED="LunaLux Program (renamed)"

WORK="$REPO/build/nmos-acceptance"
rm -rf "$WORK"
mkdir -p "$WORK"

# Loopback, unicast, exactly as scripts/acceptance.sh: a sender that has
# not asked for multicast loopback puts nothing where a receiver on the
# same host can see it.
STREAM_PORT=$((41000 + RANDOM % 2000))
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))
WIDTH=1920
HEIGHT=1080
RATE=60

# Both Bench and the plugin read this, which is what makes them agree about
# which port the node service is on without anybody being told twice.
export LUNALUX_CONFIG="$WORK/config.toml"

PATTERN_PID=""
BENCH_PID=""
OBS_PID=""
FAILURES=0
CRITERIA=7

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

cleanup() {
    status=$?
    note "cleaning up"
    stop_obs
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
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
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the acceptance scene collection and profile"
    exit $status
}
# HUP and QUIT as well as INT/TERM: this script restores obs-websocket's
# config and `global.ini`, and these dev machines are driven over SSH
# (scripts/bench-remote.sh), where a dropped connection sends HUP rather
# than INT. An unhandled HUP skips every restore above and leaves the
# operator's OBS holding the test's settings. See output-acceptance.sh for
# the longer version, including why KILL cannot be added.
trap cleanup EXIT INT TERM HUP QUIT

# The node's own IS-04, read as a controller reads it.
receivers() {
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/receivers"
}

# The id of the receiver labelled $1, or nothing.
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

# Waits up to $1 seconds for the receiver labelled $2 to exist ($3 = "gone"
# waits for it to stop existing instead).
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

launch_obs() {
    # OBS 32 marks every launch with a file under `.sentinel/` and removes
    # it on a clean exit; a leftover one stops the next launch on the
    # safe-mode prompt, which nothing unattended can answer, and
    # `--disable-shutdown-check` does not suppress it. This run kills OBS on
    # purpose — twice — so clearing the marker before each launch is this
    # script's own mess being tidied, not somebody's crash being hidden.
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
    # The source registers on create; give OBS a moment to have created it.
    sleep 3
}

write_scene() {
    python3 "$REPO/scripts/make_scene.py" \
        --out "$SCENE_FILE" --collection "$NAME" \
        --sdp-file "$1" --interface lo0 \
        --size "${WIDTH}x${HEIGHT}" --source-name "$SOURCE_NAME" \
        --scene-name "Program" || exit 1
}

note "1. the plugin"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/build.sh && scripts/dev-install.sh." >&2
    exit 1
fi
echo "installed: $OBS_DIR/plugins/lunalux-obs.plugin"

note "2. this machine's settings for the run"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench -p lunalux-pattern) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
"$BENCH" --config "$LUNALUX_CONFIG" --check > /dev/null || exit 1
python3 - "$LUNALUX_CONFIG" "$BENCH_PORT" "$NODE_PORT" "$WORK/results" <<'PY'
import re, sys
path, bench_port, node_port, results = sys.argv[1:5]
text = open(path).read()

def in_section(text, section, key, value):
    """Replace `key = ...` inside [section] only."""
    start = text.index(f"[{section}]")
    end = text.find("\n[", start + 1)
    end = len(text) if end == -1 else end
    body = re.sub(rf"(?m)^{key} = .*$", f"{key} = {value}", text[start:end], count=1)
    return text[:start] + body + text[end:]

text = in_section(text, "bench", "port", bench_port)
text = in_section(text, "bench", "results", f'"{results}"')
text = in_section(text, "node", "port", node_port)
# The node has to serve its API somewhere, and loopback is where every
# self-contained check in this project runs (M6-04). It is not advertised
# over mDNS from there, which this run does not need: a controller is
# standing in for itself with curl.
text = in_section(text, "node", "interface", '"lo0"')
open(path, "w").write(text)
print(f"settings: bench :{bench_port}, node :{node_port}, results {results}")
PY

note "3. the stream a controller will route (${WIDTH}x${HEIGHT} @ $RATE -> 127.0.0.1:$STREAM_PORT)"
"$ENGINE/target/release/lunalux-pattern" bars \
    --size "${WIDTH}x${HEIGHT}" --rate "$RATE" --dest "127.0.0.1:$STREAM_PORT" \
    --sdp-out "$WORK/stream.sdp" > "$WORK/pattern.log" 2>&1 &
PATTERN_PID=$!
for _ in $(seq 1 40); do
    [ -s "$WORK/stream.sdp" ] && break
    sleep 0.25
done
if [ ! -s "$WORK/stream.sdp" ]; then
    echo "error: lunalux-pattern produced no SDP" >&2
    tail -20 "$WORK/pattern.log" >&2
    exit 1
fi

note "4. LunaLux Bench, hosting this machine's node and its node service"
"$BENCH" --config "$LUNALUX_CONFIG" > "$WORK/bench.log" 2>&1 &
BENCH_PID=$!
for _ in $(seq 1 40); do
    nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null && break
    sleep 0.25
done
if ! nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null; then
    echo "error: this machine's node never came up" >&2
    cat "$WORK/bench.log" >&2
    exit 1
fi
grep -E "nmos node|node service" "$WORK/bench.log" | sed 's/^/  /'

note "5. OBS configuration (backed up, restored on exit)"
cp "$WS_CONFIG" "$WORK/websocket-config.bak"
cp "$GLOBAL" "$WORK/global.ini.bak"
[ -f "$USER_INI" ] && cp "$USER_INI" "$WORK/user.ini.bak"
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
print("obs-websocket: enabled, unauthenticated, port 4455")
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

# The whole point of criteria 1-3: the source is created with **no SDP**.
: > "$WORK/empty.sdp"
write_scene "$WORK/empty.sdp"

note "6. OBS, with one LunaLux source and nothing pasted into it"
launch_obs || exit 1

note "7. criterion 1 — the source is in this machine's node, by its OBS name"
wait_for_receiver 10 "$SOURCE_NAME"
check $? "a LunaLux source appears in the node's IS-04 with no SDP typed"
FIRST_ID=$(receiver_id "$SOURCE_NAME")
echo "  id: ${FIRST_ID:-none}"

note "8. criterion 2 — a rename follows the source, the identity does not move"
python3 "$REPO/scripts/obs_probe.py" --source "$SOURCE_NAME" --rename "$RENAMED" || true
wait_for_receiver 10 "$RENAMED"
RENAMED_ID=$(receiver_id "$RENAMED")
if [ -n "$FIRST_ID" ] && [ "$FIRST_ID" = "$RENAMED_ID" ]; then
    echo "  id unchanged: $RENAMED_ID"
    check 0 "the NMOS label follows an OBS rename and the UUID does not move"
else
    echo "  before: ${FIRST_ID:-none}  after: ${RENAMED_ID:-none}"
    check 1 "the NMOS label follows an OBS rename and the UUID does not move"
fi

note "9. criterion 3 — a controller routes a stream to the OBS source"
python3 - "$NODE_PORT" "$RENAMED_ID" "$WORK/stream.sdp" <<'PY'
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
# The join, the first frames and OBS's own async buffering take a moment.
sleep 8
python3 "$REPO/scripts/obs_probe.py" \
    --source "$RENAMED" --expect bars --save "$WORK/routed.bmp"
check $? "the picture arrives from an IS-05 patch, with the SDP box empty"

note "10. criterion 4a — quitting OBS takes the resource off the node"
stop_obs
wait_for_receiver 10 "$RENAMED" gone
check $? "a clean quit removes the app's resource from this machine's node"

note "11. criterion 4b — the same source next launch is the same resource"
launch_obs || exit 1
wait_for_receiver 10 "$RENAMED"
AGAIN_ID=$(receiver_id "$RENAMED")
if [ -n "$FIRST_ID" ] && [ "$FIRST_ID" = "$AGAIN_ID" ]; then
    echo "  id: $AGAIN_ID"
    check 0 "relaunching OBS brings the source back with the UUID it had"
else
    echo "  was: ${FIRST_ID:-none}  now: ${AGAIN_ID:-none}"
    check 1 "relaunching OBS brings the source back with the UUID it had"
fi

note "12. criterion 4c — a crash expires the lease and the resource goes"
# The bound is lease + poll + sweep: the client renews at the start of each
# long poll and parks for fifteen seconds, so a process killed just after
# one starts has thirty seconds of lease left to run when it stops renewing,
# and Bench's own three-second timer notices within a tick of that. Measured
# at 43 s here; the patience below is that bound with room in it, because a
# flaky acceptance is worse than a slow one.
echo "  kill -9 $OBS_PID; a crash costs one lease (30 s) plus one poll (15 s) to notice"
kill -9 "$OBS_PID" 2>/dev/null
OBS_PID=""
CRASHED_AT=$(date +%s)
wait_for_receiver 75 "$RENAMED" gone
CRASH_RESULT=$?
echo "  gone after $(( $(date +%s) - CRASHED_AT )) s"
check $CRASH_RESULT "a killed OBS loses its lease and its resource, with no ghost left behind"

note "13. criterion 5 — with Bench gone, the source still works from an SDP"
kill "$BENCH_PID" 2>/dev/null
wait "$BENCH_PID" 2>/dev/null
BENCH_PID=""
sleep 1
# This time the scene carries the pasted SDP — the manual path, which owes
# nothing to NMOS and must be untouched by all of the above.
write_scene "$WORK/stream.sdp"
: > "$WORK/obs.log"
launch_obs || exit 1
sleep 8
python3 "$REPO/scripts/obs_probe.py" \
    --source "$SOURCE_NAME" --expect bars --save "$WORK/manual.bmp"
check $? "with no node service on the machine, a pasted SDP still shows the picture"

if grep -q "no NMOS client" "$WORK/obs.log"; then
    check 1 "the plugin says it has no NMOS presence, rather than failing to start one"
else
    check 0 "the plugin says it has no NMOS presence, rather than failing to start one"
fi
stop_obs

note "14. what OBS logged"
grep -i "lunalux" "$WORK/obs.log" | sed 's/^/  /' || echo "  (nothing)"

note "result"
if [ $FAILURES -eq 0 ]; then
    echo "ACCEPTANCE PASSED ($CRITERIA checks) — artifacts in $WORK"
else
    echo "ACCEPTANCE FAILED ($FAILURES of $CRITERIA) — artifacts in $WORK"
fi
exit $FAILURES
