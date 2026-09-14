#!/bin/bash
# The O-03 acceptance run, start to finish, unattended.
#
#   scripts/output-acceptance.sh
#
# The brief's criteria, driven through a real OBS, a real LunaLux Bench,
# this machine's real NMOS node, and a real receiver on the other end of a
# real socket:
#
#   1. The OBS output advertises itself as a routable **sender** in this
#      machine's IS-04, before it has sent a packet and with nothing typed
#      anywhere.
#   2. A controller enabling it over IS-05 starts the transmission — no
#      pasted SDP, nobody at the keyboard.
#   3. **Pixel-verified round trip**: what OBS is showing is what arrives.
#      A known test picture on the canvas, received by `lunalux-probe` off
#      the wire, and every bar checked — the same eight bars, the same
#      tolerance, as the source's own acceptance.
#   4. A controller disabling it stops the transmission, and the run's own
#      counters say what it did.
#   5. With Bench gone, the output still sends to the destination in its
#      settings and says plainly it has no NMOS presence.
#   6. R-35: `kill -9` on OBS clears the sender from the node within the
#      lease window — no ghost sender left advertising.
#   7. The licence boundary still holds with the grown FFI closure
#      (ADR 0003), which is the one mistake here a patch release cannot fix.
#
# Why not just look at it: looking proves it once, on one machine, to one
# person. This says *which* criterion failed, and it can be re-run against a
# new OBS major — which is not optional, because libobs has no stable ABI
# across major versions.
#
# It touches the user's OBS configuration and puts everything back:
# obs-websocket's config, global.ini's current collection and profile, and
# the LunaLux plugin's own output settings. Its scene collection and profile
# are new files with names nothing else uses. LunaLux's *engine* settings
# are not touched at all — this run gets a settings file of its own in the
# work directory, which both Bench and the plugin read through
# $LUNALUX_CONFIG.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
GLOBAL="$OBS_DIR/global.ini"
NAME="LunaLuxOutputAcceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux Acceptance Program"

WORK="$REPO/build/output-acceptance"
rm -rf "$WORK"
mkdir -p "$WORK"

# Unicast loopback, exactly as the other two acceptance scripts: a sender
# that has not asked for multicast loopback puts nothing where a receiver on
# the same host can see it, and the project's own reference receiver sees
# exactly as little as anything else does.
STREAM_PORT=$((41000 + RANDOM % 2000))
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))
DESTINATION="127.0.0.1:$STREAM_PORT"
# Small on purpose. The canvas is what gets sent, and 1280x720 at 30 is a
# real raster that costs a fraction of what 1080p60 does — this run is
# checking correctness, and P-06's cost question is a separate measurement
# with a separate honesty (see the brief's performance note).
#
# Overridable, because the same run at 1920x1080 at 60 is exactly how you
# ask a *different* machine whether it can hold the pacing:
#
#   WIDTH=1920 HEIGHT=1080 RATE=60 scripts/output-acceptance.sh
#
# The `late` and `blocked` counters in section 10's summary are the answer.
WIDTH="${WIDTH:-1280}"
HEIGHT="${HEIGHT:-720}"
RATE="${RATE:-30}"

export LUNALUX_CONFIG="$WORK/config.toml"

BENCH_PID=""
OBS_PID=""
FAILURES=0
CRITERIA=8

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
    if [ -f "$WORK/websocket-config.bak" ]; then
        cp "$WORK/websocket-config.bak" "$WS_CONFIG"
        echo "restored obs-websocket config"
    fi
    if [ -f "$WORK/global.ini.bak" ]; then
        cp "$WORK/global.ini.bak" "$GLOBAL"
        echo "restored global.ini"
    fi
    # The plugin's own settings: put back what was there, including the
    # identity this machine's output keeps, or remove the file if this run
    # created it.
    if [ -f "$WORK/output.json.bak" ]; then
        cp "$WORK/output.json.bak" "$OUTPUT_CONFIG"
        echo "restored the LunaLux output settings"
    else
        rm -f "$OUTPUT_CONFIG"
    fi
    rm -f "$PROGRAM_SDP"
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the acceptance scene collection and profile"
    exit $status
}
trap cleanup EXIT INT TERM

# This machine's senders, as a controller reading IS-04 sees them.
sender_id() {
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/senders" | python3 -c '
import json, sys
want = sys.argv[1]
try:
    for sender in json.load(sys.stdin):
        if sender.get("label") == want:
            print(sender["id"])
            break
except Exception:
    pass
' "$1"
}

# Whether the node believes that sender is on the wire.
sender_active() {
    curl -s --max-time 5 \
        "http://127.0.0.1:$NODE_PORT/x-nmos/connection/v1.1/single/senders/$1/active" \
        | python3 -c '
import json, sys
try:
    print("yes" if json.load(sys.stdin).get("master_enable") else "no")
except Exception:
    print("unknown")
'
}

# Waits up to $1 seconds for the sender labelled $2 to exist ($3 = "gone"
# waits for it to stop existing instead).
wait_for_sender() {
    local patience="$1" label="$2" gone="${3:-}"
    for _ in $(seq 1 $((patience * 2))); do
        local id
        id=$(sender_id "$label")
        if [ -n "$gone" ]; then
            [ -z "$id" ] && return 0
        else
            [ -n "$id" ] && return 0
        fi
        sleep 0.5
    done
    return 1
}

# A controller's IS-05 PATCH on a sender: on ($2 = true) or off.
patch_sender() {
    python3 - "$NODE_PORT" "$1" "$2" <<'PY'
import json, sys, urllib.request
port, sender_id, enable = sys.argv[1:4]
body = json.dumps({
    "master_enable": enable == "true",
    "activation": {"mode": "activate_immediate"},
}).encode()
url = f"http://127.0.0.1:{port}/x-nmos/connection/v1.1/single/senders/{sender_id}/staged"
request = urllib.request.Request(url, data=body, method="PATCH",
                                 headers={"Content-Type": "application/json"})
with urllib.request.urlopen(request, timeout=5) as answer:
    print(f"  IS-05 PATCH master_enable={enable} -> {answer.status}")
PY
}

launch_obs() {
    # OBS 32 marks every launch with a file under `.sentinel/` and removes
    # it on a clean exit; a leftover one stops the next launch on the
    # safe-mode prompt, which nothing unattended can answer. This run kills
    # OBS on purpose, so clearing the marker is this script's own mess being
    # tidied rather than somebody's crash being hidden.
    rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null

    /Applications/OBS.app/Contents/MacOS/OBS \
        --collection "$NAME" --profile "$NAME" --scene "Program" \
        --disable-updater --disable-shutdown-check \
        >> "$WORK/obs.log" 2>&1 &
    OBS_PID=$!
    for _ in $(seq 1 60); do
        grep -q "lunalux" "$WORK/obs.log" 2>/dev/null && break
        sleep 0.5
    done
    # The output is created when the frontend says loading has finished;
    # give that a moment to happen.
    sleep 4
}

# Writes the plugin's own settings file — which is how an operator's choices
# reach this output, and is deliberately not part of the scene collection:
# a 2110 sender is a property of the machine, not of a scene.
write_output_settings() {
    local send="$1"
    mkdir -p "$PLUGIN_CONFIG_DIR"
    python3 - "$OUTPUT_CONFIG" "$DESTINATION" "$LABEL" "$send" <<'PY'
import json, os, sys
path, destination, label, send = sys.argv[1:5]
settings = {}
if os.path.exists(path):
    try:
        with open(path) as handle:
            settings = json.load(handle)
    except Exception:
        settings = {}
settings.update({
    "destination": destination,
    "interface": "lo0",
    "label": label,
    "send": send == "true",
})
with open(path, "w") as handle:
    json.dump(settings, handle, indent=4)
print(f"  output settings: {destination} on lo0, send={send}")
PY
}

note "1. the plugin"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/build.sh && scripts/dev-install.sh." >&2
    exit 1
fi
echo "installed: $OBS_DIR/plugins/lunalux-obs.plugin"

note "2. this machine's settings for the run"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench -p lunalux-probe) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
PROBE="$ENGINE/target/release/lunalux-probe"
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
text = in_section(text, "node", "interface", '"lo0"')
open(path, "w").write(text)
print(f"settings: bench :{bench_port}, node :{node_port}")
PY

note "3. the picture OBS will be showing"
python3 "$REPO/scripts/wire_probe.py" --make-bars "$WORK/bars.png" --size "${WIDTH}x${HEIGHT}" || exit 1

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
[ -f "$OUTPUT_CONFIG" ] && cp "$OUTPUT_CONFIG" "$WORK/output.json.bak"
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
echo "profile: $NAME — ${WIDTH}x${HEIGHT} canvas at $RATE fps"

python3 "$REPO/scripts/make_scene.py" \
    --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --size "${WIDTH}x${HEIGHT}" \
    --source-name "Bars" --scene-name "Program" || exit 1

# The whole point of criteria 1-4: the output starts *stopped*, and a
# controller is what turns it on.
write_output_settings false

note "6. OBS, showing the bars, with the output configured and idle"
launch_obs
rm -f "$PROGRAM_SDP"

note "7. criterion 1 — the output is a routable sender in this machine's IS-04"
wait_for_sender 15 "$LABEL"
check $? "the OBS output advertises itself as a sender, with nothing typed anywhere"
SENDER_ID=$(sender_id "$LABEL")
echo "  id: ${SENDER_ID:-none}"
if [ -z "$SENDER_ID" ]; then
    echo "  (nothing further can be checked without it)"
    grep -i "lunalux" "$WORK/obs.log" | tail -20 | sed 's/^/  /'
    exit 1
fi
echo "  transmitting: $(sender_active "$SENDER_ID") — advertised before it sends, which is what makes it startable"

note "8. criterion 2 — a controller starts the transmission over IS-05"
patch_sender "$SENDER_ID" true
STARTED=1
for _ in $(seq 1 30); do
    if [ -s "$PROGRAM_SDP" ] && grep -q "\[lunalux\] sending" "$WORK/obs.log"; then
        STARTED=0
        break
    fi
    sleep 0.5
done
check $STARTED "an IS-05 activation starts the transmission, with no SDP pasted anywhere"
grep "\[lunalux\] sending" "$WORK/obs.log" | tail -1 | sed 's/^/  /'
echo "  the node now says transmitting: $(sender_active "$SENDER_ID")"

note "9. criterion 3 — the picture that arrives is the picture OBS is showing"
# The output writes its own stream description beside its settings when it
# starts, which is the manual path for whoever is receiving — and here, what
# the receiver is configured from. Nothing was typed to produce it.
sed 's/^/  /' "$PROGRAM_SDP"
rm -rf "$WORK/received"
mkdir -p "$WORK/received"
"$PROBE" live "$PROGRAM_SDP" --iface lo0 --duration 6 \
    --png-every 30 --png-dir "$WORK/received" > "$WORK/probe.log" 2>&1
tail -3 "$WORK/probe.log" | sed 's/^/  /'
RECEIVED=$(find "$WORK/received" -name '*.png' | sort | tail -1)
if [ -z "$RECEIVED" ]; then
    echo "  the receiver got no whole frame off the wire"
    check 1 "the bars OBS is showing arrive over the wire, bar for bar"
else
    python3 "$REPO/scripts/wire_probe.py" --check-bars "$RECEIVED"
    check $? "the bars OBS is showing arrive over the wire, bar for bar"
    cp "$RECEIVED" "$WORK/received-frame.png"
fi

note "10. criterion 4 — a controller stops it, and the run says what it did"
patch_sender "$SENDER_ID" false
STOPPED=1
for _ in $(seq 1 30); do
    if grep -q "transmission ended" "$WORK/obs.log" && [ ! -f "$PROGRAM_SDP" ]; then
        STOPPED=0
        break
    fi
    sleep 0.5
done
if [ $STOPPED -eq 0 ]; then
    SUMMARY=$(grep "transmission ended" "$WORK/obs.log" | tail -1)
    echo "  ${SUMMARY#*\[lunalux\] }"
    # The counters are the evidence that packets really left: a "stopped"
    # that had never started would look identical without them.
    python3 - "$SUMMARY" <<'PY'
import re, sys
summary = sys.argv[1]
sent = int(re.search(r"sent (\d+) \|", summary).group(1))
packets = int(re.search(r"packets (\d+)", summary).group(1))
blocked = int(re.search(r"blocked (\d+)", summary).group(1))
problems = []
if sent < 30:
    problems.append(f"only {sent} frames were packetized; the canvas was not reaching the wire")
if packets < 1000:
    problems.append(f"only {packets} packets left this machine")
# `blocked` is reported and not failed on: the loopback interface has a
# small send buffer and refuses packets at any real raster rate — measured
# here with `lunalux-pattern` too, on a path with no plugin in it. On a real
# NIC it would be a finding; on `lo0` it is the medium.
if blocked:
    print(f"  note: {blocked} packets the loopback interface had no room for "
          "(lo0's send buffer, not this output)")
for problem in problems:
    print(f"  - {problem}")
sys.exit(1 if problems else 0)
PY
    STOPPED=$?
fi
check $STOPPED "an IS-05 deactivation stops a transmission that had really been sending"
echo "  the node now says transmitting: $(sender_active "$SENDER_ID")"

note "11. criterion 6 — a killed OBS leaves no ghost sender behind (R-35)"
# Before the Bench-less check, because it needs Bench alive to watch the
# lease expire. The bound is lease + poll + sweep, measured at ~43 s on
# real OBS in N-03; the patience below has room in it, because a flaky
# acceptance is worse than a slow one.
echo "  kill -9 $OBS_PID; a crash costs one lease (30 s) plus one poll (15 s) to notice"
kill -9 "$OBS_PID" 2>/dev/null
OBS_PID=""
CRASHED_AT=$(date +%s)
wait_for_sender 75 "$LABEL" gone
CRASH_RESULT=$?
echo "  gone after $(( $(date +%s) - CRASHED_AT )) s"
check $CRASH_RESULT "a killed OBS loses its lease and its sender, with no ghost left advertising"

note "12. criterion 5 — with Bench gone, the output still sends where it was told"
kill "$BENCH_PID" 2>/dev/null
wait "$BENCH_PID" 2>/dev/null
BENCH_PID=""
sleep 1
# This time the operator's own setting says send, and there is no node on
# the machine at all. The manual path owes nothing to NMOS.
write_output_settings true
: > "$WORK/obs.log"
rm -f "$PROGRAM_SDP"
launch_obs
MANUAL=1
for _ in $(seq 1 30); do
    [ -s "$PROGRAM_SDP" ] && { MANUAL=0; break; }
    sleep 0.5
done
if [ $MANUAL -eq 0 ]; then
    rm -rf "$WORK/received-manual"
    mkdir -p "$WORK/received-manual"
    "$PROBE" live "$PROGRAM_SDP" --iface lo0 --duration 5 \
        --png-every 30 --png-dir "$WORK/received-manual" > "$WORK/probe-manual.log" 2>&1
    MANUAL_FRAME=$(find "$WORK/received-manual" -name '*.png' | sort | tail -1)
    if [ -n "$MANUAL_FRAME" ]; then
        python3 "$REPO/scripts/wire_probe.py" --check-bars "$MANUAL_FRAME" > /dev/null
        MANUAL=$?
    else
        MANUAL=1
    fi
fi
check $MANUAL "with no node service on the machine, the output still sends to its own destination"

if grep -q "no NMOS client\|NMOS: not available" "$WORK/obs.log"; then
    check 0 "and says it has no NMOS presence, rather than failing to start one"
else
    # The plugin says it in the properties panel either way; the log line is
    # what an unattended run can read.
    grep -i "lunalux" "$WORK/obs.log" | tail -5 | sed 's/^/  /'
    check 1 "and says it has no NMOS presence, rather than failing to start one"
fi
stop_obs

note "13. the licence boundary (ADR 0003)"
"$REPO/scripts/license-check.sh" > "$WORK/license.log" 2>&1
check $? "every crate the plugin links offers an MIT arm, none is copyleft"
tail -3 "$WORK/license.log" | sed 's/^/  /'

note "14. what OBS logged"
grep -i "lunalux" "$WORK/obs.log" | sed 's/^/  /' || echo "  (nothing)"

note "result"
if [ $FAILURES -eq 0 ]; then
    echo "ACCEPTANCE PASSED ($CRITERIA criteria) — artifacts in $WORK"
else
    echo "ACCEPTANCE FAILED ($FAILURES of $CRITERIA) — artifacts in $WORK"
fi
exit $FAILURES
