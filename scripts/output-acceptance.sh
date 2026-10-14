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
# O-04 added the audio half, which is the same shape of question again:
#
#   8. Both essences are advertised as **distinct** routable senders, and
#      the audio one reads as audio (urn:x-nmos:format:audio, L24, its own
#      sample rate and channel count) rather than as a video flow.
#   9. A receiver takes both essences, pairs them, and the A/V skew is
#      inside M5-01's own tolerance — judged the way M5-01 judges it, against
#      what the sender's description declares rather than against zero.
#  10. A controller can switch the audio essence off on its own, and the
#      audio group really does go quiet.
#  11. `kill -9` clears **both** senders, not just the video one.
#
# OBS-16 added the other half of criterion 10: the audio sender a
# controller switched off is still on the node, inactive, and switching it
# on over IS-05 brings the sound back. (Before OBS-16 the disable removed
# it, and the re-enable below answered 404 without anything checking.)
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

. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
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
NAME="LunaLuxOutputAcceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux Acceptance Program"
VIDEO_LABEL="$LABEL — video"
AUDIO_LABEL="$LABEL — audio"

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
# Two along, which is this project's own spacing and what the plugin
# derives when the setting is left empty — so this run also proves the
# derivation rather than only the typed case.
AUDIO_DESTINATION="127.0.0.1:$((STREAM_PORT + 2))"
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
# Counted as they are checked, rather than kept by hand: the hand count
# said 12 long after the checks had grown past it.
CRITERIA=0

note() { echo; echo "=== $* ==="; }

check() {
    CRITERIA=$((CRITERIA + 1))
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
    # Including the plugin's own settings and the identity this machine's
    # output keeps (scripts/lib/owner-obs-config.sh).
    owner_config_restore
    rm -f "$PROGRAM_SDP"
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "removed the acceptance scene collection and profile"
    exit $status
}
# HUP matters as much as INT/TERM here: this project's own dev machines are
# driven over SSH (scripts/bench-remote.sh), and a dropped connection sends
# the foreground process HUP, not INT — an unhandled HUP kills the script
# outright and skips every line above, which is the exact "operator opens
# OBS to find the test's settings" failure this brief reported. QUIT is the
# same shape of gap for a local terminal. KILL cannot be added: no process
# on any Unix system can trap or act on SIGKILL, by kernel design — a `kill
# -9` on this script (or a lost machine) is the one interruption no trap
# anywhere could ever soften, and is not particular to this script.
trap cleanup EXIT INT TERM HUP QUIT

# This machine's senders, as a controller reading IS-04 sees them. The
# node leads every label with the machine's name (N-28), so a sender is the
# label it was given or that with "<host> · " in front.
sender_id() {
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/senders" | python3 -c '
import json, sys
want = sys.argv[1]
try:
    for sender in json.load(sys.stdin):
        label = sender.get("label", "")
        if label == want or label.endswith(" · " + want):
            print(sender["id"])
            break
except Exception:
    pass
' "$1"
}

# What IS-04 says the flow behind a sender is: its format urn, and for
# audio its media type, depth, rate and channel count.
sender_flow() {
    local id="$1"
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/senders" \
        > "$WORK/senders.json"
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/flows" \
        > "$WORK/flows.json"
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/sources" \
        > "$WORK/sources.json"
    python3 "$REPO/scripts/flow_of.py" "$WORK/senders.json" "$WORK/flows.json" \
        "$WORK/sources.json" "$id"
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
    local id="$1" enable="$2" status=""
    local body="{\"master_enable\":$enable,\"activation\":{\"mode\":\"activate_immediate\"}}"
    local url="http://127.0.0.1:$NODE_PORT/x-nmos/connection/v1.1/single/senders/$id/staged"
    # Two tries: a loopback connect can fail transiently under the socket
    # churn a run like this makes, and a flaky acceptance is worse than a
    # slow one.
    for _ in 1 2; do
        status=$(curl -s -o /dev/null -w '%{http_code}' --max-time 5 \
            -X PATCH -H 'Content-Type: application/json' -d "$body" "$url")
        case "$status" in 2*) break;; esac
        sleep 1
    done
    echo "  IS-05 PATCH master_enable=$enable -> ${status:-no answer}"
    case "$status" in 2*) return 0;; *) return 1;; esac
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
    python3 - "$OUTPUT_CONFIG" "$DESTINATION" "$LABEL" "$send" "${2:-true}" <<'PY'
import json, os, sys
path, destination, label, send, audio = sys.argv[1:6]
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
    "audio": audio == "true",
    # Left empty deliberately: the plugin derives two ports past the video,
    # and this run checks the derivation rather than a typed value.
    "audio_destination": "",
    "audio_channels": 2,
    # Pinned, because these settings are *merged* into whatever the
    # machine's own output was left on: an owner who last chose the SDI
    # embed carve (OBS-05) made this run advertise 16 channels and fail
    # criterion 8 for a reason that had nothing to do with it (OBS-06).
    "audio_shape": "2110",
    # Pinned for the same reason (OBS-13): an owner who last chose
    # PyroWave made this run send it, and a compressed picture's sound is
    # a session of its own, so criterion 9's receiver found no audio in the
    # picture's description and failed for a reason that was not the
    # output's.
    "codec": "raw",
})
with open(path, "w") as handle:
    json.dump(settings, handle, indent=4)
print(f"  output settings: {destination} on lo0, send={send}, audio={audio}")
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

note "3. the picture OBS will be showing, and the sound it will be playing"
python3 "$REPO/scripts/wire_probe.py" --make-bars "$WORK/bars.png" --size "${WIDTH}x${HEIGHT}" || exit 1
python3 "$REPO/scripts/wire_probe.py" --make-tone "$WORK/tone.wav" --seconds 30 || exit 1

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
owner_config_save || exit 1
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
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size "${WIDTH}x${HEIGHT}" \
    --source-name "Bars" --scene-name "Program" || exit 1

# The whole point of criteria 1-4: the output starts *stopped*, and a
# controller is what turns it on.
write_output_settings false

note "6. OBS, showing the bars, with the output configured and idle"
launch_obs
rm -f "$PROGRAM_SDP"

note "7. criterion 1 — the output is a routable sender in this machine's IS-04"
wait_for_sender 15 "$VIDEO_LABEL"
check $? "the OBS output advertises itself as a sender, with nothing typed anywhere"
SENDER_ID=$(sender_id "$VIDEO_LABEL")
echo "  id: ${SENDER_ID:-none}"
if [ -z "$SENDER_ID" ]; then
    echo "  (nothing further can be checked without it)"
    grep -i "lunalux" "$WORK/obs.log" | tail -20 | sed 's/^/  /'
    exit 1
fi
echo "  transmitting: $(sender_active "$SENDER_ID") — advertised before it sends, which is what makes it startable"

note "7b. criterion 8 — the audio essence is its own sender, and reads as audio"
wait_for_sender 15 "$AUDIO_LABEL"
AUDIO_SENDER_ID=$(sender_id "$AUDIO_LABEL")
VIDEO_FLOW=$(sender_flow "$SENDER_ID")
AUDIO_FLOW=$(sender_flow "$AUDIO_SENDER_ID")
echo "  video sender $SENDER_ID -> $VIDEO_FLOW"
echo "  audio sender ${AUDIO_SENDER_ID:-none} -> ${AUDIO_FLOW:-none}"
if [ -n "$AUDIO_SENDER_ID" ] && [ "$AUDIO_SENDER_ID" != "$SENDER_ID" ] &&
   case "$AUDIO_FLOW" in "audio audio/L24 24-bit 48000/1 Hz 2ch") true;; *) false;; esac &&
   case "$VIDEO_FLOW" in video*) true;; *) false;; esac; then
    check 0 "both essences are distinct routable senders, and the audio one reads as audio"
else
    check 1 "both essences are distinct routable senders, and the audio one reads as audio"
fi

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

note "9b. criterion 9 — both essences arrive, paired, and the A/V skew is inside tolerance"
# `probe live` receives a description that declares `m=audio` whole — video,
# audio and both essences' Sender Reports — and reports the skew the way
# M5-01b defined it: measured against what the sender's own description
# declares it does, not against zero. Seconds, not minutes: the figure
# settles as soon as one report of each essence has been read.
"$PROBE" live "$PROGRAM_SDP" --iface lo0 --duration 12 --interval 1 --json \
    > "$WORK/avsync.jsonl" 2> "$WORK/avsync.log"
python3 - "$WORK/avsync.jsonl" <<'AVSYNC'
import json, sys

audio = []
for line in open(sys.argv[1]):
    line = line.strip()
    if not line:
        continue
    try:
        row = json.loads(line)
    except ValueError:
        continue
    if row.get("kind") == "audio":
        audio.append(row)

if not audio:
    print("  the receiver reported no audio essence at all")
    sys.exit(1)

last = audio[-1]
print(f"  audio: {last['packets_delivered']} packets, {last['packets_lost']} lost, "
      f"{last['sample_frames_delivered']} sample frames")
print(f"  RTCP: {last['rtcp']['reports_video']} video reports, "
      f"{last['rtcp']['reports_audio']} audio reports")

sync = last.get("avsync")
problems = []
if last["packets_delivered"] == 0:
    problems.append("no audio packets arrived")
if last["packets_lost"]:
    problems.append(f"{last['packets_lost']} audio packets lost on loopback")
if last["payload_errors"]:
    problems.append(f"{last['payload_errors']} payloads were not whole sample frames")

if not sync:
    problems.append("the two essences were never paired — no A/V skew figure")
else:
    print(f"  A/V skew {sync['skew_ns'] / 1e6:+.3f} ms "
          f"(mean {sync['mean_ns'] / 1e6:+.3f} ms over {sync['samples']} samples), "
          f"basis {sync['basis']}")
    print(f"  declared {sync['expected_ns'] / 1e6:+.3f} ms, "
          f"departure {sync['departure_ns'] / 1e6:+.3f} ms, "
          f"tolerance +/-{sync['tolerance_ns'] / 1e6:.3f} ms")
    if sync.get("refusal"):
        problems.append(f"the pairing was refused: {sync['refusal']}")
    elif sync.get("within_tolerance") is not True:
        problems.append(
            f"the skew is {sync['departure_ns'] / 1e6:+.3f} ms away from what this "
            f"sender declares it does, outside the tolerance"
        )

for problem in problems:
    print(f"  - {problem}")
sys.exit(1 if problems else 0)
AVSYNC
check $? "a receiver pairs the two essences and the skew is inside M5-01's tolerance"

note "9c. criterion 10 — a controller switches the audio essence off on its own"
# The seam this brief's design note is about: one transmission carries both
# essences, so taking the audio off the wire restarts the session. What is
# checked is that the audio group really goes quiet and the video does not
# stay stopped — the restart is a break, not an ending.
patch_sender "$AUDIO_SENDER_ID" false
AUDIO_OFF=1
for _ in $(seq 1 30); do
    if [ -s "$PROGRAM_SDP" ] && ! grep -q "m=audio" "$PROGRAM_SDP"; then
        AUDIO_OFF=0
        break
    fi
    sleep 0.5
done
if [ $AUDIO_OFF -eq 0 ]; then
    # Nothing on the audio port any more — asked of the socket rather than
    # of the node, because the node reporting it is the claim under test.
    python3 - "$((STREAM_PORT + 2))" <<'QUIET'
import socket, sys, time
port = int(sys.argv[1])
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.settimeout(1.5)
try:
    sock.bind(("127.0.0.1", port))
except OSError as problem:
    print(f"  could not listen on the audio port: {problem}")
    sys.exit(1)
heard = 0
deadline = time.time() + 2.0
while time.time() < deadline:
    try:
        sock.recv(2048)
        heard += 1
    except socket.timeout:
        break
print(f"  {heard} packets on the audio port in two seconds")
sys.exit(1 if heard else 0)
QUIET
    AUDIO_OFF=$?
fi
grep -q "\[lunalux\] sending" "$WORK/obs.log" || AUDIO_OFF=1
check $AUDIO_OFF "disabling the audio sender takes the audio off the wire and leaves the video sending"
# The node has to still be *reachable* after this, and that is not a
# formality: the first version of this criterion took the machine's whole
# ephemeral port range with it. A refused report the node-service client
# kept retrying turned into sixteen thousand loopback sockets in TIME_WAIT
# and a node nothing could dial — diagnosed from here, fixed in the client,
# and covered by a test of its own
# (`a_refused_ask_is_answered_once_and_not_retried_for_ever`). This check is
# what would notice it coming back.
NODE_ANSWER=$(curl -s -o /dev/null -w '%{http_code}' --max-time 5 \
    "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/self")
if ! kill -0 "$BENCH_PID" 2>/dev/null; then
    echo "  bench has EXITED — everything after this is about that, not about the output"
    tail -5 "$WORK/bench.log" | sed 's/^/    /'
elif case "$NODE_ANSWER" in 2*) false;; *) true;; esac; then
    netstat -an -p tcp > "$WORK/netstat.txt" 2>/dev/null
    echo "  the node stopped answering (HTTP $NODE_ANSWER) while bench is still alive."
    echo "  loopback sockets in TIME_WAIT: $(grep -c 'TIME_WAIT' "$WORK/netstat.txt")"
    echo "  a large number there means something is retrying without a backoff."
fi
echo "  node answers /self: $NODE_ANSWER"
echo "  video is still transmitting: $(sender_active "$SENDER_ID")"

note "9d. OBS-16 — the switched-off audio sender stays routable, and switches back on"
# Still on the node, as the same resource, and not transmitting: a
# controller that switched it off must be able to find it to switch it on.
STILL_THERE=$(sender_id "$AUDIO_LABEL")
echo "  audio sender after the disable: ${STILL_THERE:-gone}, transmitting: $(sender_active "${STILL_THERE:-none}")"
if [ -n "$STILL_THERE" ] && [ "$STILL_THERE" = "$AUDIO_SENDER_ID" ] &&
   [ "$(sender_active "$STILL_THERE")" = "no" ]; then
    check 0 "a disabled audio sender stays on the node as the same, inactive sender"
else
    check 1 "a disabled audio sender stays on the node as the same, inactive sender"
fi
AUDIO_BACK=1
if patch_sender "$AUDIO_SENDER_ID" true; then
    for _ in $(seq 1 30); do
        if [ -s "$PROGRAM_SDP" ] && grep -q "m=audio" "$PROGRAM_SDP"; then
            AUDIO_BACK=0
            break
        fi
        sleep 0.5
    done
fi
if [ $AUDIO_BACK -eq 0 ]; then
    # Sound on the wire again, asked of the socket.
    python3 - "$((STREAM_PORT + 2))" <<'LOUD'
import socket, sys, time
port = int(sys.argv[1])
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.settimeout(1.5)
try:
    sock.bind(("127.0.0.1", port))
except OSError as problem:
    print(f"  could not listen on the audio port: {problem}")
    sys.exit(1)
heard = 0
deadline = time.time() + 2.0
while time.time() < deadline:
    try:
        sock.recv(2048)
        heard += 1
    except socket.timeout:
        break
print(f"  {heard} packets on the audio port in two seconds")
sys.exit(0 if heard else 1)
LOUD
    AUDIO_BACK=$?
fi
[ "$(sender_active "$AUDIO_SENDER_ID")" = "yes" ] || AUDIO_BACK=1
echo "  audio sender transmitting: $(sender_active "$AUDIO_SENDER_ID"), video: $(sender_active "$SENDER_ID")"
check $AUDIO_BACK "enabling the audio sender over IS-05 puts the sound back on the wire, and it reads as active"

note "10. criterion 4 — a controller stops it, and the run says what it did"
patch_sender "$SENDER_ID" false
STOPPED=1
for _ in $(seq 1 30); do
    if grep -q "\[lunalux\] transmission ended" "$WORK/obs.log" && [ ! -f "$PROGRAM_SDP" ]; then
        STOPPED=0
        break
    fi
    sleep 0.5
done
if [ $STOPPED -eq 0 ]; then
    SUMMARY=$(grep "\[lunalux\] transmission ended" "$WORK/obs.log" | tail -1)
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
wait_for_sender 75 "$VIDEO_LABEL" gone
CRASH_RESULT=$?
echo "  video sender gone after $(( $(date +%s) - CRASHED_AT )) s"
check $CRASH_RESULT "a killed OBS loses its lease and its sender, with no ghost left advertising"

# Criterion 11: the lease clears the *attachment*, so both of its senders
# go. Checked separately because "both" is the claim, and one surviving
# ghost is exactly the R-35 failure this rule exists to prevent.
wait_for_sender 20 "$AUDIO_LABEL" gone
check $? "and the audio sender goes with it — no essence left advertising on its own"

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
