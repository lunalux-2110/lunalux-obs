#!/bin/bash
# The O-02 acceptance run, start to finish, unattended.
#
#   scripts/acceptance.sh [interface]
#
# The brief's four criteria, plus N-02's picker, in one OBS launch of about
# a minute:
#
#   1. A LunaLux source configured from a pasted SDP shows the stream in
#      the OBS canvas, at the right geometry and the right colour.
#   2. Newest-wins holds under a tick/stream rate mismatch: OBS's video
#      pipeline is set to 30 and the stream runs at 60, so half the frames
#      must be collapsed and counted rather than queued or lost.
#   3. A bad SDP fails with a readable message, not a crash — checked by
#      applying one to a live source and finding OBS still there.
#   4. A good SDP after a bad one brings the picture back, because an
#      operator who mistypes once should not have to rebuild the source.
#   5. The interface picker lists every NIC with its address and its state,
#      and marks the ones that cannot carry media (N-02) — asked of the
#      real properties panel, because that is where the operator reads it.
#
# Why not just look at the screen: looking proves it once, on one machine,
# to one person. This says *which bar* was the wrong colour, and it can be
# re-run against a new OBS major — which is not optional, because libobs has
# no stable ABI across major versions and every one of them is a retest.
#
# It touches the user's OBS configuration and puts everything back:
#   - obs-websocket's config (enabled, unauthenticated, for the run only)
#   - global.ini's current scene collection and profile
# Its scene collection and profile are new files with names nothing else
# uses, so no existing collection or profile is read or written. Both
# backups are restored on every exit path, including a failure or an
# interrupt.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
IFACE="${1:-lo0}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
GLOBAL="$OBS_DIR/global.ini"
# OBS 32 keeps the *current* scene collection and profile in user.ini, not
# global.ini. Restoring only global.ini left every machine this ran on
# pointing at a collection this script then deleted, so the next ordinary
# launch of OBS rebuilt it empty — no mic, no desktop audio (OBS-06: the
# 2026-09-23 bench's OBS sent hours of digital silence that way).
USER_INI="$OBS_DIR/user.ini"
NAME="LunaLuxAcceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
SOURCE_NAME="LunaLux Bars"

WORK="$REPO/build/acceptance"
rm -rf "$WORK"
mkdir -p "$WORK"

# Unicast loopback, which is how every other self-interop run in this
# project is wired (lunalux-engine's scripts/g01-loopback.sh). Multicast on
# `lo0` is *not* an equivalent shortcut: a sender that has not asked for
# multicast loopback puts nothing where a receiver on the same host can see
# it, and the reference receiver (`lunalux-probe`) sees exactly as little as
# the plugin does — which is how this script's first version failed, and is
# worth a comment so nobody rediscovers it.
PORT=$((41000 + RANDOM % 2000))
DEST="127.0.0.1:$PORT"
WIDTH=1920
HEIGHT=1080
STREAM_RATE=60
# Deliberately half the stream rate: criterion 2 above.
OBS_FPS=30

# Both tools read this machine's settings file unless told otherwise, and a
# developer whose own config names an interface would be testing something
# nobody else can reproduce. `lunalux-config` never creates a file, so a
# path that is deliberately absent means "built-in defaults, nothing else".
export LUNALUX_CONFIG=/tmp/lunalux-acceptance-deliberately-absent.toml

PATTERN_PID=""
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

cleanup() {
    status=$?
    note "cleaning up"
    if [ -n "$OBS_PID" ]; then
        kill "$OBS_PID" 2>/dev/null
        # OBS writes its config on quit; let it, then restore over the top.
        for _ in $(seq 1 20); do
            kill -0 "$OBS_PID" 2>/dev/null || break
            sleep 0.5
        done
        kill -9 "$OBS_PID" 2>/dev/null
    fi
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

note "1. the plugin"
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/dev-install.sh first." >&2
    exit 1
fi
echo "installed: $OBS_DIR/plugins/lunalux-obs.plugin"

note "2. the stream: ${WIDTH}x${HEIGHT} @ $STREAM_RATE -> $DEST, received on $IFACE"
(cd "$ENGINE" && cargo build --release -q -p lunalux-pattern) || exit 1
"$ENGINE/target/release/lunalux-pattern" bars \
    --size "${WIDTH}x${HEIGHT}" --rate "$STREAM_RATE" --dest "$DEST" \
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
sed 's/^/  /' "$WORK/stream.sdp"

note "3. OBS configuration (backed up, restored on exit)"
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

# A profile of our own, so the canvas size and the deliberately mismatched
# frame rate are this run's and not the developer's.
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
FPSCommon=$OBS_FPS
EOF
echo "profile: $NAME — ${WIDTH}x${HEIGHT} canvas at $OBS_FPS fps (stream is $STREAM_RATE)"

python3 "$REPO/scripts/make_scene.py" \
    --out "$SCENE_FILE" --collection "$NAME" \
    --sdp-file "$WORK/stream.sdp" --interface "$IFACE" \
    --size "${WIDTH}x${HEIGHT}" --source-name "$SOURCE_NAME" || exit 1

note "4. OBS"
/Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Bars" \
    --disable-updater --disable-shutdown-check \
    > "$WORK/obs.log" 2>&1 &
OBS_PID=$!

echo "waiting for obs-websocket..."
for _ in $(seq 1 60); do
    nc -z 127.0.0.1 4455 2>/dev/null && break
    sleep 0.5
done
if ! nc -z 127.0.0.1 4455 2>/dev/null; then
    echo "error: obs-websocket never came up" >&2
    tail -40 "$WORK/obs.log" >&2
    exit 1
fi

# The source opens its receiver at create, but the join, the first frames
# and OBS's own async buffering take a moment. Long enough here that the
# rate-mismatch counters below have hundreds of frames behind them rather
# than a handful; still a fraction of the project's 45 s cap.
sleep 10

note "5. criterion 1 — the picture, its colour and its geometry"
python3 "$REPO/scripts/obs_probe.py" \
    --source "$SOURCE_NAME" --expect bars --save "$WORK/source.bmp"
check $? "the source renders correct bars at the stream's geometry"

note "6. the NIC picker says which network each interface is (N-02)"
python3 "$REPO/scripts/obs_probe.py" --source "$SOURCE_NAME" --interfaces
check $? "every interface is listed with an address or a reason it has none"

note "7. criterion 3 — a bad SDP is a message, not a crash"
python3 "$REPO/scripts/obs_probe.py" --source "$SOURCE_NAME" --expect alive \
    --settings '{"sdp": "this is not an SDP at all"}'
check $? "OBS survives a bad SDP applied to a live source"

note "8. criterion 4 — a good SDP after a bad one brings the picture back"
python3 "$REPO/scripts/obs_probe.py" --source "$SOURCE_NAME" --expect alive \
    --settings "$(python3 -c "
import json,sys
print(json.dumps({'sdp': open(sys.argv[1]).read()}))" "$WORK/stream.sdp")"
sleep 5
python3 "$REPO/scripts/obs_probe.py" \
    --source "$SOURCE_NAME" --expect bars --save "$WORK/source-recovered.bmp"
check $? "the picture returns after a good SDP replaces the bad one"

note "9. criterion 2 — newest-wins under a ${OBS_FPS}/${STREAM_RATE} mismatch"
# Quitting OBS closes the source, which logs the session's counters. That
# line is the evidence: a 30 Hz tick against a 60 Hz stream must show about
# half the frames and collapse the rest, and must never fail to get a frame
# buffer back — `dropped-no-buffer` is how a leaked token would show itself.
kill "$OBS_PID" 2>/dev/null
for _ in $(seq 1 30); do
    kill -0 "$OBS_PID" 2>/dev/null || break
    sleep 0.5
done
OBS_PID=""

python3 - "$WORK/obs.log" "$OBS_FPS" "$STREAM_RATE" <<'PY'
import re, sys

log, obs_fps, stream_rate = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
with open(log, errors="replace") as handle:
    lines = [line for line in handle if "session ended" in line]

if not lines:
    print("FAIL: the plugin logged no session summary")
    sys.exit(1)

# The last one: the run reopens the receiver twice on the way through the
# bad-SDP checks, and the final session is the one that ran to the end.
summary = lines[-1].strip()
print(f"  {summary}")
shown = int(re.search(r"shown (\d+)", summary).group(1))
skipped = int(re.search(r"skipped by newest-wins (\d+)", summary).group(1))
no_buffer = int(re.search(r"dropped-no-buffer (\d+)", summary).group(1))
lost = int(re.search(r"lost (\d+)", summary).group(1))

problems = []
if shown < 30:
    problems.append(f"only {shown} frames were shown; the tick was not running")
if skipped == 0:
    problems.append(
        f"nothing was collapsed: a {obs_fps} Hz tick against a {stream_rate} Hz "
        "stream must discard about half the frames"
    )
if no_buffer:
    problems.append(
        f"{no_buffer} frames found no pool buffer — a frame token was not released"
    )
if lost:
    problems.append(f"{lost} packets lost on a loopback stream")

for problem in problems:
    print(f"  - {problem}")
sys.exit(1 if problems else 0)
PY
check $? "newest-wins collapses the excess frames, loses no packets, leaks no buffers"

note "10. what OBS logged"
grep -i "lunalux" "$WORK/obs.log" | sed 's/^/  /' || echo "  (nothing)"

note "result"
if [ $FAILURES -eq 0 ]; then
    echo "ACCEPTANCE PASSED — artifacts in $WORK"
else
    echo "ACCEPTANCE FAILED ($FAILURES of 5) — artifacts in $WORK"
fi
exit $FAILURES
