#!/bin/bash
# OBS-21: the output's sound through Send video on -> off -> on -> off, on
# the wire, against a converter's own audio as the clock's reference.
#
#   scripts/obs21-sound-alone.sh [--group 239.21.99.21] [--ref auto|none|GROUP:PORT]
#                                [--wall Mac B]
#
# One OBS launch on this Mac, inside the 45 s cap: a tone and bars, the
# output raw at Low with the SDI embed shape, sent on $OBS21_IFACE (en5) to
# a scratch group nothing subscribes to — so no converter or wall is
# touched. Send video is switched through the plugin's test hook, as a
# panel edit while sending. A capture of the output's audio port runs the
# whole time beside a reference: Unit B's SDI 1 audio (read off its NMOS
# node, joined here — never patched), PTP-locked hardware stamping its RTP
# timestamps from the same grandmaster. `obs21_wire.py` then says, for each
# run of the stream between restarts, its SSRC, sequence, cadence, and where
# its timestamps sit against that clock. A pattern started exactly as
# Settings starts a pattern row runs beside it, and a few seconds of each
# picture's and the sound's headers per phase say where their timestamps
# sit against each other.
#
# --wall HOST is the LunaLux receiver: the bench-day arrangement on the
# wall running on HOST (Mac B) — the pattern's picture on Tile 1 and
# OBS's sound on Tile 1/Audio, routed over HOST's own IS-05, the tile's
# sound read off the wall's page twice a second through the toggles, and
# both receivers put back to idle afterwards. It routes only if both are
# idle when the run starts.
#
# It uses this machine's own LunaLux (its PTP and its node), installs this
# branch's plugin for the run and puts back the one that was installed, and
# holds and restores the owner's OBS configuration
# (scripts/lib/owner-obs-config.sh). Takes this machine's gate lock.
# Evidence: docs/evidence/obs-21-sound-alone-<stamp>/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
. "$REPO/scripts/lib/fleet.sh" || exit 1
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
[ -f "$ENGINE/scripts/lib-gate-lock.sh" ] || ENGINE="$REPO/../../lunalux-engine"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
NAME="LunaLuxObs21"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

IFACE="${OBS21_IFACE:-en5}"
GROUP="239.21.99.21"
REF="auto"
WALL=""
CONVERTER_B="${OBS21_CONVERTER:-${LUNALUX_CONVERTER_B}}"
PHASE_SECONDS="${OBS21_PHASE_SECONDS:-8}"
while [ $# -gt 0 ]; do
    case "$1" in
        --group) GROUP="$2"; shift 2 ;;
        --ref) REF="$2"; shift 2 ;;
        --wall) WALL="$2"; shift 2 ;;
        *) echo "obs21: unknown argument $1" >&2; exit 2 ;;
    esac
done
VIDEO_PORT=42242
AUDIO_PORT=$((VIDEO_PORT + 2))
# A picture to put under the sound, started exactly as Settings starts a
# pattern row (`pattern_args` in the engine's demo.rs), to a scratch group.
PATTERN_BIN="${OBS21_PATTERN:-$HOME/Applications/LunaLux/bin/lunalux-pattern}"
PATTERN_DEST="${OBS21_PATTERN_DEST:-239.21.99.22:5004}"

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$REPO/build/obs21-$STAMP"
OUT="$REPO/docs/evidence/obs-21-sound-alone-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
TEST_SETTINGS="$WORK/apply.json"
OBS_LOG="$WORK/obs.log"
mkdir -p "$WORK" "$OUT"

OBS_PID=""
PATTERN_PID=""
CAPTURE_PID=""
JOIN_PID=""
WALL_ROUTED=""
WALL_WATCH_PID=""

# IS-05 on the wall's node, for the tile's two receivers.
wall_node() {
    echo "http://$(ssh -o BatchMode=yes "$WALL" 'ipconfig getifaddr en0' 2>/dev/null):7811"
}
wall_receiver() {
    curl -s -m 3 "$WALL_NODE/x-nmos/node/v1.3/receivers" | python3 -c '
import json, sys
for r in json.load(sys.stdin):
    if r["label"] == sys.argv[1]:
        print(r["id"], "busy" if r["subscription"]["active"] else "idle")' "$1"
}
# wall_patch ID [SDP]: route the receiver to the file, or with none, idle.
wall_patch() {
    local body
    if [ -n "${2:-}" ]; then
        body="$(python3 -c 'import json, sys
print(json.dumps({"sender_id": None, "master_enable": True,
                  "activation": {"mode": "activate_immediate"},
                  "transport_file": {"data": open(sys.argv[1]).read(), "type": "application/sdp"}}))' "$2")"
    else
        body='{"sender_id": null, "master_enable": false, "activation": {"mode": "activate_immediate"}}'
    fi
    curl -s -o /dev/null -w '%{http_code}' -m 5 -X PATCH -H 'Content-Type: application/json' \
        -d "$body" "$WALL_NODE/x-nmos/connection/v1.1/single/receivers/$1/staged"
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
    [ -n "$JOIN_PID" ] && kill "$JOIN_PID" 2>/dev/null
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    [ -n "$WALL_WATCH_PID" ] && kill "$WALL_WATCH_PID" 2>/dev/null
    if [ -n "$WALL_ROUTED" ]; then
        echo "put Tile 1 and Tile 1/Audio on $WALL back to idle:" \
            "$(wall_patch "$VIDEO_RX") $(wall_patch "$AUDIO_RX")"
    fi
    stop_obs
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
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
    echo "obs21: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs21: build the plugin first (scripts/build.sh)" >&2; exit 2; }

# ------------------------------------------------------------------ setup
REF_SDP=""
if [ "$REF" = auto ]; then
    REF="$(python3 - "$CONVERTER_B" "$WORK/ref.sdp" <<'PY'
import json, sys, urllib.request
host, out = sys.argv[1:3]
try:
    senders = json.load(urllib.request.urlopen(
        f"http://{host}:8090/x-nmos/node/v1.3/senders/", timeout=3))
except Exception:
    sys.exit(0)
for sender in sorted(senders, key=lambda s: s["label"]):
    try:
        sdp = urllib.request.urlopen(sender["manifest_href"], timeout=3).read().decode()
    except Exception:
        continue
    if "m=audio" in sdp and "L24/48000" in sdp:
        group = next(l.split()[2].split("/")[0] for l in sdp.splitlines() if l.startswith("c="))
        port = next(l.split()[1] for l in sdp.splitlines() if l.startswith("m=audio"))
        open(out, "w").write(sdp)
        print(f"{group}:{port}")
        break
PY
)"
    [ -n "$REF" ] && REF_SDP="$WORK/ref.sdp"
fi
[ "$REF" = none ] && REF=""

. "$ENGINE/scripts/lib-gate-lock.sh"
gate_lock_acquire
echo "OBS-21 sending through OBS (obs21-sound-alone.sh, pid $$) since $(date '+%H:%M:%S')" > "$GATE_LOCK_INFO"
# Again, after the lock: `gate_lock_acquire` sets its own EXIT trap, which
# replaced this one — and the first runs of this script left the owner's
# OBS settings, plugin and a wall tile changed. `cleanup` releases the lock.
trap cleanup EXIT INT TERM HUP QUIT

echo "obs21: $(hostname -s), plugin $(git -C "$REPO" rev-parse --short HEAD), OBS on $IFACE to $GROUP"
echo "       reference: ${REF:-none}${REF_SDP:+ (Unit B at $CONVERTER_B)}"
echo "       evidence: $OUT"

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
BaseCX=1920
BaseCY=1080
OutputCX=1920
OutputCY=1080
FPSType=0
FPSCommon=60
EOF
python3 scripts/wire_probe.py --make-bars "$WORK/bars.png" --size 1920x1080 > /dev/null
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds 90 --hz 500 --hz-right 1000 > /dev/null
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size 1920x1080 \
    --source-name "Bars" --scene-name "Program" > /dev/null
python3 - "$OUTPUT_CONFIG" "$GROUP:$VIDEO_PORT" "$IFACE" <<'PY'
import json, os, sys
path, destination, iface = sys.argv[1:4]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({
    "destination": destination, "interface": iface,
    "label": "LunaLux OBS-21 Sound alone", "send": True,
    "video": True, "audio": True, "audio_destination": "", "audio_channels": 2,
    "audio_shape": "sdi-embed-every-pair", "codec": "", "large_packets": False,
    "audio_margin": "low", "take": "live",
})
json.dump(settings, open(path, "w"), indent=4)
PY

# The reference is joined here for the length of the run; the output's own
# packets leave on this interface and are seen without a join.
if [ -n "$REF" ]; then
    python3 - "${REF%:*}" "${REF#*:}" "$IFACE" <<'PY' &
import socket, struct, subprocess, sys, time
group, port, iface = sys.argv[1], int(sys.argv[2]), sys.argv[3]
local = subprocess.run(["ipconfig", "getifaddr", iface], capture_output=True, text=True).stdout.strip()
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(("", port))
s.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
             socket.inet_aton(group) + socket.inet_aton(local))
time.sleep(120)
PY
    JOIN_PID=$!
fi
FILTER="udp and dst host $GROUP and dst port $AUDIO_PORT"
[ -n "$REF" ] && FILTER="($FILTER) or (udp and dst host ${REF%:*} and dst port ${REF#*:})"
tcpdump -i "$IFACE" -B 65536 -s 96 -w "$WORK/wire.pcap" "$FILTER" 2> "$WORK/tcpdump.log" &
CAPTURE_PID=$!


if [ -n "$WALL" ]; then
    WALL_NODE="$(wall_node)"
    read -r VIDEO_RX video_state <<< "$(wall_receiver "multiview.Tile 1")"
    read -r AUDIO_RX audio_state <<< "$(wall_receiver "multiview.Tile 1/Audio")"
    if [ -z "$VIDEO_RX" ] || [ -z "$AUDIO_RX" ] || [ "$video_state" != idle ] || [ "$audio_state" != idle ]; then
        echo "obs21: $WALL's Tile 1 is not two idle receivers (${video_state:-?}/${audio_state:-?}); not touching it" >&2
        exit 2
    fi
fi
if [ -x "$PATTERN_BIN" ]; then
    "$PATTERN_BIN" bars --level 100 --ptp --ptp-wait 2 --no-nmos --size 1920x1080 --rate 60 \
        --dest "$PATTERN_DEST" --iface "$IFACE" --sdp-out "$WORK/pattern.sdp" > "$WORK/pattern.log" 2>&1 &
    PATTERN_PID=$!
fi

# A moment of every stream's headers, once per phase: the two pictures'
# timestamps against the sound's (`obs21_wire.py --clock`). Longer than
# BPF's 1 s read timeout, or a light phase is never handed over.
clock_capture() {
    tcpdump -i "$IFACE" -B 65536 -s 96 -c 150000 -w "$WORK/clock-$1.pcap" \
        "udp and ((dst host $GROUP and (dst port $VIDEO_PORT or dst port $AUDIO_PORT)) or (dst host ${PATTERN_DEST%:*} and dst port ${PATTERN_DEST#*:}))" \
        2>> "$WORK/tcpdump.log" &
    local pid=$!
    sleep 2.5
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
}

# ------------------------------------------------------------------ run
# Each mark is written before the change it names, so a restart is never
# filed under the phase before it.
phase() { echo "$(python3 -c 'import time; print(f"{time.time():.3f}")') $1" >> "$WORK/phases.txt"; echo "  $(date +%T) $1"; }
apply() {
    printf '%s' "$1" > "$WORK/apply.tmp" && mv "$WORK/apply.tmp" "$TEST_SETTINGS"
}
# The panel as it stands, Details included, into the log: an edit with no
# setting in it changes nothing. Done at the end of a phase, because the
# panel logged after a change is the new transmission's, still measuring.
read_panel() {
    apply '{"test_dump_panel": true}'
    sleep 1
}

rm -f "$PROGRAM_SDP"
LUNALUX_OBS_TEST_SETTINGS="$TEST_SETTINGS" /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$OBS_LOG" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 90); do
    [ -s "$PROGRAM_SDP" ] && break
    kill -0 "$OBS_PID" 2>/dev/null || break
    sleep 0.5
done
[ -s "$PROGRAM_SDP" ] || { echo "obs21: the output never started (see $OBS_LOG)"; exit 1; }
phase "A picture and sound"
cp "$PROGRAM_SDP" "$OUT/A.sdp"
if [ -n "$WALL" ]; then
    # The sound's own description, as a controller is given it: the
    # session lines and the m=audio section.
    awk '/^m=/{media=1} /^m=audio/{keep=1} /^m=video/{keep=0} !media||keep' "$OUT/A.sdp" > "$WORK/sound.sdp"
    echo "  wall: Tile 1 <- the pattern $(wall_patch "$VIDEO_RX" "$WORK/pattern.sdp")," \
        "Tile 1/Audio <- OBS's sound $(wall_patch "$AUDIO_RX" "$WORK/sound.sdp")"
    WALL_ROUTED=1
    # Stamped here, on this Mac's clock, the one the phase marks use.
    ssh -o BatchMode=yes "$WALL" 'while :; do
        curl -s -m 1 http://127.0.0.1:7820/api/v1/wall | tr -d "\n"; echo; sleep 0.5; done' 2>/dev/null \
        | perl -MTime::HiRes=time -ne '$| = 1; printf "%.3f %s", time, $_' > "$WORK/wall.jsonl" &
    WALL_WATCH_PID=$!
fi
sleep 3
clock_capture A
sleep $((PHASE_SECONDS - 7))
read_panel
for step in "B sound alone:false" "C picture and sound:true" "D sound alone:false"; do
    label="${step%%:*}"
    rm -f "$PROGRAM_SDP"
    phase "$label"
    apply "{\"video\": ${step##*:}}"
    for _ in $(seq 1 20); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
    cp "$PROGRAM_SDP" "$OUT/${label%% *}.sdp" 2>/dev/null
    sleep 3
    clock_capture "${label%% *}"
    sleep $((PHASE_SECONDS - 7))
    read_panel
done
phase "end"
kill "$CAPTURE_PID" 2>/dev/null; wait "$CAPTURE_PID" 2>/dev/null; CAPTURE_PID=""
[ -n "$WALL_WATCH_PID" ] && kill "$WALL_WATCH_PID" 2>/dev/null; WALL_WATCH_PID=""
stop_obs

# ------------------------------------------------------------------ read
cp "$WORK/phases.txt" "$OUT/"
[ -n "$REF_SDP" ] && cp "$REF_SDP" "$OUT/reference.sdp"
[ -f "$WORK/pattern.sdp" ] && cp "$WORK/pattern.sdp" "$OUT/"
cp "$WORK/tcpdump.log" "$OUT/" 2>/dev/null
grep -E "\[lunalux\]" "$OBS_LOG" > "$OUT/obs-lunalux.log"
# Details' Lip-sync lines, as the panel said them at the end of each phase.
grep -A3 "^Lip-sync: " "$OBS_LOG" > "$OUT/details-lipsync.txt"
python3 scripts/obs21_wire.py "$WORK/wire.pcap" --obs "$GROUP:$AUDIO_PORT" \
    ${REF:+--ref "$REF"} --phases "$WORK/phases.txt" | tee "$OUT/wire.txt"
echo
echo "obs21: each picture's and the sound's timestamps, on the PTP timescale, per phase:"
for p in A B C D; do
    echo " $(sed -n "s/^[0-9.]* \($p .*\)/\1/p" "$WORK/phases.txt")"
    python3 scripts/obs21_wire.py "$WORK/clock-$p.pcap" --obs "$GROUP:$AUDIO_PORT" \
        --clock "OBS sound=$GROUP:$AUDIO_PORT:48000" \
        --clock "OBS picture=$GROUP:$VIDEO_PORT:90000" \
        --clock "pattern picture=$PATTERN_DEST:90000"
done | tee "$OUT/clocks.txt"
if [ -n "$WALL" ]; then
    cp "$WORK/wall.jsonl" "$OUT/"
    echo
    echo "obs21: the LunaLux receiver ($WALL's Tile 1: the pattern's picture, OBS's sound), as it changed:"
    python3 - "$WORK/wall.jsonl" "$WORK/phases.txt" <<'PY' | tee "$OUT/wall.txt"
import json, sys
phases = [(float(l.split()[0]), l.split(None, 1)[1].strip()) for l in open(sys.argv[2])]
last = None
for line in open(sys.argv[1]):
    stamp, _, body = line.partition(" ")
    try:
        t, wall = float(stamp), json.loads(body)
    except ValueError:
        continue
    tile = next((x for x in wall.get("tiles", []) if x.get("key") == "1"), {})
    phase = next((p for s, p in reversed(phases) if t >= s), "before")
    said = json.dumps(tile.get("sound"), sort_keys=True)
    if said != last:
        print(f"  {phase:22} picture packets {tile.get('packets')}, sound {said}")
        last = said
PY
fi
for sdp in A B C D; do
    [ -f "$OUT/$sdp.sdp" ] && { echo "--- $sdp.sdp, its audio"; sed -n '/^m=audio/,$p' "$OUT/$sdp.sdp"; }
done > "$OUT/sdp-audio.txt"
echo
diff -q <(sed -n '/^m=audio/,$p' "$OUT/A.sdp") <(sed -n '/^m=audio/,$p' "$OUT/B.sdp") > /dev/null \
    && echo "obs21: A and B describe the sound identically" \
    || echo "obs21: A and B describe the sound DIFFERENTLY (see $OUT/sdp-audio.txt)"
echo
echo "obs21: Details' Lip-sync line at the end of each phase with a picture:"
grep -v "^--$" "$OUT/details-lipsync.txt" | sed 's/^/  /'
echo "evidence: $OUT"
