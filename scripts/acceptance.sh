#!/bin/bash
# The O-02 acceptance run, start to finish, unattended.
#
#   scripts/acceptance.sh [interface]
#
# Sends a known colour-bar stream with `lunalux-pattern`, starts OBS with a
# scene collection of its own containing a LunaLux source configured from
# that stream's SDP, asks OBS over obs-websocket what the source actually
# renders, and checks the bars are the colours they should be.
#
# Why not just look at the screen: looking proves it once, on one machine,
# to one person. This says *which bar* was the wrong colour, and it can be
# re-run against a new OBS major — which is not optional, because libobs has
# no stable ABI across major versions and every one of them is a retest.
#
# It touches the user's OBS configuration and puts everything back:
#   - obs-websocket's config (enabled, unauthenticated, for the run only)
#   - global.ini's current scene collection
# Its own scene collection is a new file with a name nothing else uses, so
# no existing collection is read or written. Both backups are restored on
# every exit path, including a failure or an interrupt.
#
# About 30 seconds, well inside the project's 45 s cap on unattended runs.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
IFACE="${1:-lo0}"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
GLOBAL="$OBS_DIR/global.ini"
COLLECTION="LunaLuxAcceptance"
SCENE_FILE="$OBS_DIR/basic/scenes/$COLLECTION.json"

WORK="$REPO/build/acceptance"
rm -rf "$WORK"
mkdir -p "$WORK"

# Unicast loopback, which is how every other self-interop run in this
# project is wired (lunalux-engine's scripts/g01-loopback.sh). Multicast on
# `lo0` is *not* an equivalent shortcut: a sender that has not asked for
# multicast loopback puts nothing where a receiver on the same host can see
# it, and the reference receiver (`lunalux-probe`) sees exactly as little as
# the plugin does. A random high port so two runs, or a run and something
# else, cannot collide.
PORT=$((41000 + RANDOM % 2000))
DEST="127.0.0.1:$PORT"
SIZE="1280x720"
RATE=60

# Both tools read this machine's settings file unless told otherwise, and a
# developer whose own config names an interface would be testing something
# nobody else can reproduce. `lunalux-config` never creates a file, so a
# path that is deliberately absent means "built-in defaults, nothing else".
export LUNALUX_CONFIG=/tmp/lunalux-acceptance-deliberately-absent.toml

PATTERN_PID=""
OBS_PID=""

cleanup() {
    status=$?
    echo
    echo "--- cleaning up ---"
    [ -n "$OBS_PID" ] && kill "$OBS_PID" 2>/dev/null
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    # OBS writes its config on quit, so give it a moment before restoring.
    sleep 2
    [ -n "$OBS_PID" ] && kill -9 "$OBS_PID" 2>/dev/null
    if [ -f "$WORK/websocket-config.bak" ]; then
        cp "$WORK/websocket-config.bak" "$WS_CONFIG"
        echo "restored obs-websocket config"
    fi
    if [ -f "$WORK/global.ini.bak" ]; then
        cp "$WORK/global.ini.bak" "$GLOBAL"
        echo "restored global.ini"
    fi
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    echo "removed the acceptance scene collection"
    exit $status
}
trap cleanup EXIT INT TERM

echo "=== 1. the plugin ==="
if [ ! -d "$HOME/Library/Application Support/obs-studio/plugins/lunalux-obs.plugin" ]; then
    echo "error: the plugin is not installed. Run scripts/dev-install.sh first." >&2
    exit 1
fi

echo
echo "=== 2. the stream: $SIZE @ ${RATE} -> $DEST, received on $IFACE ==="
(cd "$ENGINE" && cargo build --release -q -p lunalux-pattern) || exit 1
"$ENGINE/target/release/lunalux-pattern" bars \
    --size "$SIZE" --rate "$RATE" --dest "$DEST" \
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
echo "SDP:"
sed 's/^/  /' "$WORK/stream.sdp"

echo
echo "=== 3. OBS configuration (backed up, restored on exit) ==="
cp "$WS_CONFIG" "$WORK/websocket-config.bak"
cp "$GLOBAL" "$WORK/global.ini.bak"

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

python3 "$REPO/scripts/make_scene.py" \
    --out "$SCENE_FILE" \
    --collection "$COLLECTION" \
    --sdp-file "$WORK/stream.sdp" \
    --interface "$IFACE" \
    --size "$SIZE" || exit 1

echo
echo "=== 4. OBS ==="
/Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$COLLECTION" --scene "Bars" \
    --disable-updater --disable-shutdown-check \
    > "$WORK/obs.log" 2>&1 &
OBS_PID=$!

echo "waiting for obs-websocket..."
for _ in $(seq 1 60); do
    if nc -z 127.0.0.1 4455 2>/dev/null; then
        break
    fi
    sleep 0.5
done
if ! nc -z 127.0.0.1 4455 2>/dev/null; then
    echo "error: obs-websocket never came up" >&2
    tail -40 "$WORK/obs.log" >&2
    exit 1
fi

# The source opens its receiver at create, but the group join, the first
# frames and OBS's own async buffering take a moment. Three seconds is
# generous and costs nothing.
sleep 3

echo
echo "=== 5. what the source actually renders ==="
python3 "$REPO/scripts/obs_probe.py" \
    --source "LunaLux Bars" --expect bars --save "$WORK/source.bmp"
RESULT=$?

echo
echo "=== 6. what OBS logged ==="
grep -i "lunalux" "$WORK/obs.log" | sed 's/^/  /' || echo "  (nothing)"

echo
if [ $RESULT -eq 0 ]; then
    echo "ACCEPTANCE PASSED — artifacts in $WORK"
else
    echo "ACCEPTANCE FAILED — artifacts in $WORK"
fi
exit $RESULT
