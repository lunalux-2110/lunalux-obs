#!/bin/bash
# OBS-22: the output's PyroWave twin, and every flow running on across a
# restart — through a real OBS, unattended.
#
#   scripts/obs22-acceptance.sh
#
# One OBS launch on this Mac, sending unicast to loopback (a sink bound on
# every port, so no ICMP unreachable reaches the sockets and nothing touches
# the media network), with its own LunaLux Bench and node on scratch
# settings, as output-acceptance.sh runs. Each phase is a panel edit made
# while sending, through the plugin's test hook:
#
#   A  the picture and its sound, uncompressed
#   B  Also send PyroWave ticked: the twin starts alone, four ports along,
#      as its own NMOS sender; the picture runs straight through
#   C  Audio safety margin Normal: a restart — every flow, the twin's too,
#      runs on from where it was
#   D  Take Smoothest: a restart
#   E  Large packets on: a restart (loopback's MTU carries them)
#   F  Also send PyroWave unticked: the twin stops alone and leaves the
#      node; the picture runs straight through
#
# A capture of the three flows is read by `obs22_wire.py`: at every restart
# each flow's sequence number must run on by one from the same source port.
# The panel, as the test hook logs it after each edit, must say the twin in
# Status and Details. Inside the 45 s cap.
#
# Installs this branch's plugin for the run and puts back the one that was
# installed, and holds and restores the owner's OBS configuration
# (scripts/lib/owner-obs-config.sh). Takes this machine's gate lock.
# Evidence: docs/evidence/obs-22-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
[ -f "$ENGINE/scripts/lib-gate-lock.sh" ] || ENGINE="$REPO/../../lunalux-engine"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
TWIN_SDP="$PLUGIN_CONFIG_DIR/program-pyrowave.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
BENCH="${OBS22_BENCH:-$HOME/Applications/LunaLux/bin/lunalux-bench}"
NAME="LunaLuxObs22"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
LABEL="LunaLux OBS-22"
TWIN_LABEL="$LABEL · PyroWave"
PHASE_SECONDS="${OBS22_PHASE_SECONDS:-5}"
WIDTH=1280
HEIGHT=720
RATE=30

PORT=$((43000 + RANDOM % 1000 * 8))
TWIN_PORT=$((PORT + 4))
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs22-$STAMP"
OUT="$REPO/docs/evidence/obs-22-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
TEST_SETTINGS="$WORK/apply.json"
OBS_LOG="$WORK/obs.log"
mkdir -p "$WORK" "$OUT"
export LUNALUX_CONFIG="$WORK/config.toml"

OBS_PID=""
BENCH_PID=""
SINK_PID=""
CAPTURE_PID=""
FAILURES=0

check() {
    if [ "$1" -eq 0 ]; then echo "PASS: $2"; else echo "FAIL: $2"; FAILURES=$((FAILURES + 1)); fi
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
    trap - EXIT INT TERM HUP QUIT
    [ -n "$CAPTURE_PID" ] && kill "$CAPTURE_PID" 2>/dev/null
    stop_obs
    [ -n "$SINK_PID" ] && kill "$SINK_PID" 2>/dev/null
    [ -n "$BENCH_PID" ] && kill "$BENCH_PID" 2>/dev/null
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$TWIN_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    if [ -d "$PLUGIN_BACKUP" ]; then
        rm -rf "$INSTALLED"
        mv "$PLUGIN_BACKUP" "$INSTALLED"
        echo "put back the plugin that was installed"
    fi
    type gate_lock_release > /dev/null 2>&1 && gate_lock_release
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

if pgrep -xq OBS; then
    echo "obs22: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs22: build the plugin first (scripts/build.sh)" >&2; exit 2; }
[ -x "$BENCH" ] || { echo "obs22: no lunalux-bench at $BENCH (OBS22_BENCH=...)" >&2; exit 2; }

. "$ENGINE/scripts/lib-gate-lock.sh"
gate_lock_acquire
echo "OBS-22 sending through OBS on loopback (obs22-acceptance.sh, pid $$) since $(date '+%H:%M:%S')" > "$GATE_LOCK_INFO"
# Again, after the lock: `gate_lock_acquire` sets its own EXIT trap.
trap cleanup EXIT INT TERM HUP QUIT

echo "obs22: $(hostname -s), plugin $(git -C "$REPO" rev-parse --short HEAD), 127.0.0.1:$PORT (twin :$TWIN_PORT)"
echo "       evidence: $OUT"

# ------------------------------------------------------------------ setup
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
text = in_section(text, "bench", "port", bench_port)
text = in_section(text, "bench", "results", f'"{results}"')
text = in_section(text, "node", "port", node_port)
text = in_section(text, "node", "interface", '"lo0"')
open(path, "w").write(text)
PY
"$BENCH" --config "$LUNALUX_CONFIG" > "$WORK/bench.log" 2>&1 &
BENCH_PID=$!
for _ in $(seq 1 40); do
    nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null && break
    sleep 0.25
done
nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null || { echo "obs22: the scratch node never came up" >&2; exit 1; }

# A socket on every port the output and its twin send to, held open and
# never read: loopback then drops what it cannot deliver, silently, rather
# than answering with ICMP that a connected UDP socket reports as refused.
python3 - "$PORT" <<'PY' &
import socket, sys, time
base = int(sys.argv[1])
held = []
for port in range(base, base + 6):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", port))
    held.append(s)
time.sleep(300)
PY
SINK_PID=$!

owner_config_save || exit 1
if [ -d "$INSTALLED" ]; then
    mv "$INSTALLED" "$PLUGIN_BACKUP"
fi
mkdir -p "$(dirname "$INSTALLED")"
cp -R "$BRANCH_PLUGIN" "$INSTALLED"

mkdir -p "$PLUGIN_CONFIG_DIR" "$OBS_DIR/basic/scenes" "$PROFILE_DIR"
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
python3 scripts/wire_probe.py --make-bars "$WORK/bars.png" --size "${WIDTH}x${HEIGHT}" > /dev/null
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds 90 > /dev/null
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size "${WIDTH}x${HEIGHT}" \
    --source-name "Bars" --scene-name "Program" > /dev/null
python3 - "$OUTPUT_CONFIG" "127.0.0.1:$PORT" "$LABEL" <<'PY'
import json, os, sys
path, destination, label = sys.argv[1:4]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": destination, "interface": "lo0", "label": label, "send": True,
    "video": True, "audio": True, "audio_destination": "", "audio_channels": 2,
    "audio_shape": "2110", "codec": "raw", "large_packets": False,
    "audio_margin": "low", "take": "live", "twin": False, "twin_bpp": 1.0,
})
json.dump(settings, open(path, "w"), indent=4)
PY

tcpdump -i lo0 -B 65536 -s 64 -w "$WORK/wire.pcap" \
    "udp and dst host 127.0.0.1 and (dst port $PORT or dst port $((PORT + 2)) or dst port $TWIN_PORT)" \
    2> "$WORK/tcpdump.log" &
CAPTURE_PID=$!

# ------------------------------------------------------------------ run
phase() { echo "$(python3 -c 'import time; print(f"{time.time():.3f}")') $1" >> "$WORK/phases.txt"; echo "  $(date +%T) $1"; }
apply() { printf '%s' "$1" > "$WORK/apply.tmp" && mv "$WORK/apply.tmp" "$TEST_SETTINGS"; }
# The node leads every label with the machine's name (N-28), so the twin is
# "<host> · LunaLux OBS-22 · PyroWave" there. Its labels are kept for the
# evidence.
twin_on_node() {
    curl -s -m 3 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/senders" | python3 -c '
import json, sys
found = [s["label"] for s in json.load(sys.stdin) if s.get("label", "").endswith(sys.argv[1])]
open(sys.argv[2], "a").write(repr(found) + "\n")
print(len(found))' "· $TWIN_LABEL" "$OUT/node-twin.txt"
}
# The panel the test hook logged after the last edit.
last_panel() {
    awk '/TEST: the panel says:/{block=""; on=1; next} /\[end of panel\]/{on=0; last=block} on{block=block $0 "\n"} END{printf "%s", last}' "$OBS_LOG"
}

rm -f "$PROGRAM_SDP" "$TWIN_SDP"
rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
LUNALUX_OBS_TEST_SETTINGS="$TEST_SETTINGS" /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$OBS_LOG" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 90); do
    [ -s "$PROGRAM_SDP" ] && break
    kill -0 "$OBS_PID" 2>/dev/null || break
    sleep 0.5
done
[ -s "$PROGRAM_SDP" ] || { echo "obs22: the output never started (see $OBS_LOG)"; exit 1; }
phase "A picture and sound"
sleep 2
check "$([ "$(twin_on_node)" = 0 ] && echo 0 || echo 1)" "A: no twin on the node while its box is unticked"
check "$([ ! -e "$TWIN_SDP" ] && echo 0 || echo 1)" "A: no twin description written"
sleep $((PHASE_SECONDS - 2))

phase "B twin on"
apply '{"twin": true}'
for _ in $(seq 1 20); do [ -s "$TWIN_SDP" ] && break; sleep 0.25; done
cp "$TWIN_SDP" "$OUT/twin.sdp" 2>/dev/null
cp "$PROGRAM_SDP" "$OUT/program.sdp"
check "$(grep -q "^m=video $TWIN_PORT " "$TWIN_SDP" 2>/dev/null && grep -qi 'pyrowave' "$TWIN_SDP" && echo 0 || echo 1)" \
    "B: the twin describes PyroWave on port $TWIN_PORT, four past the picture"
sleep 1.5
check "$([ "$(twin_on_node)" = 1 ] && echo 0 || echo 1)" "B: the twin is on the node as \"$(hostname -s) · $TWIN_LABEL\""
last_panel > "$OUT/panel-B.txt"
check "$(grep -q '+ PyroWave at 1.0 bpp' "$OUT/panel-B.txt" && echo 0 || echo 1)" "B: Status says the twin beside the picture"
check "$(grep -q '^PyroWave twin: 1.0 bpp to 127.0.0.1:'"$TWIN_PORT" "$OUT/panel-B.txt" && echo 0 || echo 1)" "B: Details says the twin"
sleep $((PHASE_SECONDS - 2))

for step in 'C margin restart:{"audio_margin": "normal"}' 'D take restart:{"take": "queued"}' 'E packet-size restart:{"large_packets": true}'; do
    phase "${step%%:*}"
    apply "${step#*:}"
    sleep "$PHASE_SECONDS"
done

phase "F twin off"
apply '{"twin": false}'
sleep 1.5
check "$([ "$(twin_on_node)" = 0 ] && echo 0 || echo 1)" "F: the twin left the node"
check "$([ ! -e "$TWIN_SDP" ] && echo 0 || echo 1)" "F: its description is gone"
last_panel > "$OUT/panel-F.txt"
check "$(! grep -q 'PyroWave' "$OUT/panel-F.txt" && echo 0 || echo 1)" "F: the panel no longer says the twin"
sleep $((PHASE_SECONDS - 1))
phase "end"
kill "$CAPTURE_PID" 2>/dev/null; wait "$CAPTURE_PID" 2>/dev/null; CAPTURE_PID=""
stop_obs

# ------------------------------------------------------------------ read
cp "$WORK/phases.txt" "$WORK/tcpdump.log" "$OUT/"
grep -E "\[lunalux\]" "$OBS_LOG" > "$OUT/obs-lunalux.log"
echo
echo "obs22: what the log says each restart went on from:"
grep -E "the stream (ended at|goes on from)|PyroWave twin(:| ended)" "$OUT/obs-lunalux.log" \
    | sed 's/^.*\[lunalux\] /  /' | tee "$OUT/continuity-log.txt"
echo
python3 scripts/obs22_wire.py "$WORK/wire.pcap" \
    --flow "picture=127.0.0.1:$PORT" --flow "sound=127.0.0.1:$((PORT + 2))" \
    --flow "twin=127.0.0.1:$TWIN_PORT" --phases "$WORK/phases.txt" --keep picture,sound \
    | tee "$OUT/wire.txt"
check "${PIPESTATUS[0]}" "the wire: every flow ran on across every restart, from the same port, and the picture and sound were not cut when the twin started or stopped"
check "$(grep -c 'runs on' "$OUT/wire.txt" | awk '{print ($1 >= 9) ? 0 : 1}')" \
    "the wire: the three restarts were seen on all three flows ($(grep -c 'runs on' "$OUT/wire.txt") cuts ran on)"
echo
echo "obs22: $FAILURES failure(s). evidence: $OUT"
[ "$FAILURES" -eq 0 ]
