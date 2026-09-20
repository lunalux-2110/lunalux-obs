#!/bin/bash
# OBS-FIX-02's first acceptance line, on its own:
#
#   scripts/defaults-acceptance.sh
#
#   "Fresh plugin, never configured: enabling the output sends a stream a
#    receiver on the same machine displays, with zero field edits."
#
# This does not launch OBS. `output_defaults()` in src/lunalux-output.c
# hands `config_from()` exactly two strings — S_DESTINATION and S_INTERFACE
# — and everything from there is the engine's own sender/receiver path
# (M4-02), which is what the plugin is a thin wrapper over. Proving the
# *pair* of default values is viable is therefore a fact about the engine,
# not about OBS, and is cheap to check directly with the engine's own CLI
# tools: seconds, not the minute-plus a real OBS launch costs. The full
# settings-panel-to-FFI wiring for an *explicit* destination is already
# proven, every run, by scripts/output-acceptance.sh; this script exists
# to isolate the one new fact that changed here — that the specific pair
# `output_defaults()` now ships is a working one — not to duplicate that
# wiring test.
#
# The two defaults, kept here as plain literals rather than derived, the
# same way output-acceptance.sh hardcodes its own test values: if
# output_defaults() changes, this must change with it.
DESTINATION="127.0.0.1:5004"

set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

WORK="$REPO/build/defaults-acceptance"
rm -rf "$WORK"
mkdir -p "$WORK/received"

PATTERN_PID=""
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
    [ -n "$PATTERN_PID" ] && kill "$PATTERN_PID" 2>/dev/null
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

note "1. the engine's sender and probe tools"
(cd "$ENGINE" && cargo build --release -q -p lunalux-pattern -p lunalux-probe) || exit 1
PATTERN="$ENGINE/target/release/lunalux-pattern"
PROBE="$ENGINE/target/release/lunalux-probe"

note "2. a sender opened exactly as the plugin's defaults would open it"
# `--config` points at a file that does not exist, so `lunalux-pattern`
# reads pure built-in defaults rather than whatever interface this
# machine's own settings file (if any) happens to name — the plugin's own
# S_INTERFACE default is "", which the FFI reads as the same "no interface
# chosen" (config_from() in lunalux-output.c). `--dest` is the one flag
# overridden, to the plugin's S_DESTINATION default above.
"$PATTERN" --config "$WORK/no-such-config.toml" bars --size 64x4 --rate 30 \
    --dest "$DESTINATION" --duration 8 --sdp-out "$WORK/pattern.sdp" \
    > "$WORK/pattern.log" 2>&1 &
PATTERN_PID=$!
sleep 1
if [ ! -s "$WORK/pattern.sdp" ]; then
    echo "  the sender never wrote an SDP — see $WORK/pattern.log"
    cat "$WORK/pattern.log"
    check 1 "the default destination and interface open a sender"
    exit 1
fi
check 0 "the default destination and interface open a sender"

note "3. a receiver on this machine sees it"
# lunalux-probe's own interface default is *not* "let the kernel route" —
# it discovers a real NIC when nothing is asked for, which for a loopback
# destination is the wrong NIC to listen on (found while writing this
# script: omitting --iface here binds a live wire interface's BPF tap and
# reports zero packets, on a stream that is sending fine). `--iface lo0`
# is not a workaround for a bug here, it is the receiver naming the
# interface a loopback stream actually arrives on — the same thing every
# other acceptance script in this repo already does.
"$PROBE" live "$WORK/pattern.sdp" --iface lo0 --duration 5 \
    --png-every 30 --png-dir "$WORK/received" > "$WORK/probe.log" 2>&1
RECEIVED=$(find "$WORK/received" -name '*.png' | sort | tail -1)
RESULT=1
if [ -n "$RECEIVED" ]; then
    RESULT=0
else
    echo "  the receiver got no whole frame off the wire — see $WORK/probe.log"
    tail -5 "$WORK/probe.log" | sed 's/^/  /'
fi
check "$RESULT" "a receiver on this machine displays what the default destination sends, with nothing typed"

wait "$PATTERN_PID" 2>/dev/null
PATTERN_PID=""

echo
if [ "$FAILURES" -eq 0 ]; then
    echo "defaults-acceptance: PASS — $DESTINATION with no interface chosen is a working first-run default"
else
    echo "defaults-acceptance: $FAILURES check(s) failed"
fi
exit "$FAILURES"
