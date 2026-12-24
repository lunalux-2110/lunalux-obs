#!/bin/bash
# OBS-FIX-03's bisection, as a re-runnable check against a real converter.
#
#   scripts/converter-video-check.sh [--device ADDR] [--receiver "SDI 1"]
#
# The finding: a Blackmagic 2110 converter's SDI receiver refuses any
# transport file with no `a=ts-refclk` — `setRxPeerSDP Failed: SDP parsing`,
# a 400 on the IS-05 patch — and the OBS output used to advertise one with
# no such line. This drives both halves of that bisection at the box:
#
#   1. The OBS output's advertised transport file, **as advertised**,
#      patched to the receiver. This is the one that must now be taken.
#   2. The same file with the `a=ts-refclk` line **cut back out**, patched
#      to the same receiver. This must still be refused, with the parsing
#      complaint — it is what keeps the first result meaningful.
#
# A 400 on step 1 is not automatically this brief's fault: this converter
# also refuses frame rates it does not like (`SDP format refused`, a
# *different* message), which is NMOS-FIX-02's business. The check reads the
# device's own words and says which of the two it got.
#
# What it needs running: LunaLux Bench (which serves this machine's node),
# and OBS with the LunaLux output configured — the file under test is the
# one a controller really reads, not one this script writes.
#
# It puts the receiver back the way it found it, including a stream it was
# already taking. Every request and response is written to a timestamped
# folder under the results directory, so a session on another machine can
# read the whole run without anybody copying text out of a terminal.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
. "$REPO/scripts/lib/fleet.sh" || exit 1

DEVICE=""
RECEIVER="SDI 1"
SENDER="OBS"
NODE="${LUNALUX_NODE:-}"

while [ $# -gt 0 ]; do
    case "$1" in
        --device)   DEVICE="$2"; shift 2 ;;
        --receiver) RECEIVER="$2"; shift 2 ;;
        --sender)   SENDER="$2"; shift 2 ;;
        --node)     NODE="$2"; shift 2 ;;
        -h|--help)  sed -n '2,30p' "$0"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

# This machine's own node, and where to write the evidence: both are in the
# LunaLux settings file, which is the same one Bench and the plugin read.
eval "$(python3 - <<'PY'
import os, pathlib, subprocess

# A short reader rather than a TOML library: the system python here is
# 3.9, which has no tomllib, and the three values wanted are all plain
# scalars in known sections.
path = os.environ.get("LUNALUX_CONFIG") or str(
    pathlib.Path.home() / "Library/Application Support/LunaLux/config.toml")
settings, section = {}, ""
try:
    for line in open(path):
        line = line.strip()
        if line.startswith("["):
            section = line.strip("[]")
        elif "=" in line and not line.startswith("#"):
            key, _, value = line.partition("=")
            settings[section + "." + key.strip()] = value.strip().strip(chr(34))
except OSError:
    pass

port = settings.get("node.port", "7811")
name = settings.get("node.interface") or settings.get("network.interface", "")
host = "127.0.0.1"
if name:
    # The node serves its API on one interface only, so the address of
    # that interface is the only one that answers.
    out = subprocess.run(["ipconfig", "getifaddr", name],
                         capture_output=True, text=True).stdout.strip()
    if out:
        host = out
print("DEFAULT_NODE=" + chr(34) + "http://%s:%s" % (host, port) + chr(34))
print("RESULTS=" + chr(34) + settings.get("bench.results", "") + chr(34))
PY
)"

NODE="${NODE:-$DEFAULT_NODE}"
RESULTS="${LUNALUX_RESULTS:-${RESULTS:-$REPO/build/converter-check}}"

if [ -z "$DEVICE" ]; then
    echo "error: say which converter, as --device <address>" >&2
    echo "       its control API is the one on :8090 (see the bench plan)" >&2
    exit 2
fi

STAMP="$(date +%Y%m%d-%H%M%S)"
WORK="$RESULTS/converter-video-check-$STAMP"
mkdir -p "$WORK" || exit 1

FAILURES=0
note() { printf '\n== %s ==\n' "$1"; }
check() {
    if [ "$1" -eq 0 ]; then
        echo "  PASS: $2"
    else
        echo "  FAIL: $2"
        FAILURES=$((FAILURES + 1))
    fi
}

DEV_CONN="http://$DEVICE:8090/x-nmos/connection/v1.1/single/receivers"
RX_ID=""
RESTORED=0

# Put the receiver back: whatever it was taking before this ran, on the
# enable state it had. A bench receiver is somebody's monitor.
restore() {
    status=$?
    [ -n "$RX_ID" ] && [ "$RESTORED" -eq 0 ] && [ -f "$WORK/receiver-before.json" ] && {
        python3 - "$WORK/receiver-before.json" "$WORK/restore-body.json" <<'PY'
import json, sys
with open(sys.argv[1]) as handle:
    active = json.load(handle)
body = {
    "master_enable": active.get("master_enable", False),
    "sender_id": active.get("sender_id"),
    "activation": {"mode": "activate_immediate"},
}
if active.get("transport_file", {}).get("data"):
    body["transport_file"] = active["transport_file"]
with open(sys.argv[2], "w") as handle:
    json.dump(body, handle)
PY
        code=$(curl -s -o "$WORK/restore-response.json" -w "%{http_code}" --max-time 10 \
            -X PATCH -H "Content-Type: application/json" \
            --data @"$WORK/restore-body.json" "$DEV_CONN/$RX_ID/staged")
        echo "restored $RECEIVER to what it was taking ($code)"
        RESTORED=1
    }
    echo "artifacts: $WORK"
    exit $status
}
# HUP and QUIT as well as INT/TERM: these machines are driven over SSH,
# where a dropped connection sends HUP, and leaving a bench receiver patched
# to this script's test stream is exactly the mess the trap exists to avoid.
trap restore EXIT INT TERM HUP QUIT

note "1. this machine's node"
curl -s --max-time 5 "$NODE/x-nmos/node/v1.3/senders" -o "$WORK/senders.json"
check $? "read the senders at $NODE"
[ $FAILURES -eq 0 ] || exit 1

SENDER_ID=$(python3 - "$WORK/senders.json" "$SENDER" <<'PY'
import json, sys
with open(sys.argv[1]) as handle:
    senders = json.load(handle)
want = sys.argv[2].lower()
# The video essence of the named output, not its audio twin: this brief is
# video interop, and localmac is not enough for audio on a PTP-locked box.
for sender in senders:
    label = sender.get("label", "").lower()
    if want in label and "audio" not in label:
        print(sender["id"])
        break
PY
)
[ -n "$SENDER_ID" ]
check $? "found a video sender whose label contains \"$SENDER\""
[ $FAILURES -eq 0 ] || exit 1
echo "  sender: $SENDER_ID"

note "2. the transport file it advertises"
code=$(curl -s -o "$WORK/advertised.sdp" -w "%{http_code}" --max-time 5 \
    "$NODE/x-nmos/connection/v1.1/single/senders/$SENDER_ID/transportfile")
[ "$code" = "200" ]
check $? "the node serves it (HTTP $code)"
sed 's/^/  /' "$WORK/advertised.sdp"

grep -q "^a=ts-refclk:" "$WORK/advertised.sdp"
check $? "it declares a reference clock (a=ts-refclk) — OBS-FIX-03"

# What that clock is depends on the machine, and either answer is correct:
# a sender following this machine's PTP service declares
# `ptp=<version>:<grandmaster>[:<domain>]` (OBS-05, ADR 0030), a
# free-running one `localmac=<mac>` (RFC 7273). So this checks the line is
# well-formed, not which clock it names — it used to demand localmac and
# printed FAIL against OBS-05's correct `ts-refclk:ptp`, which is a
# misleading thing to read in the middle of a real diagnosis (TOOL-01).
REFCLK="$(grep -m1 "^a=ts-refclk:" "$WORK/advertised.sdp" | tr -d "\r")"
printf '%s\n' "$REFCLK" | grep -Eq '^a=ts-refclk:(ptp=(traceable|[A-Za-z0-9.-]+:[0-9A-Fa-f]{2}([-:][0-9A-Fa-f]{2})+(:[0-9]{1,3})?)|localmac=[0-9A-Fa-f]{2}([-:][0-9A-Fa-f]{2}){5})$'
check $? "and the clock it names is well-formed: ${REFCLK:-(none)}"

# The same file with that one line taken out — the control.
grep -v "^a=ts-refclk:" "$WORK/advertised.sdp" > "$WORK/no-refclk.sdp"

note "3. the converter's receiver"
curl -s --max-time 5 "http://$DEVICE:8090/x-nmos/node/v1.3/receivers" -o "$WORK/device-receivers.json"
RX_ID=$(python3 - "$WORK/device-receivers.json" "$RECEIVER" <<'PY'
import json, sys
with open(sys.argv[1]) as handle:
    receivers = json.load(handle)
for receiver in receivers:
    if receiver.get("label") == sys.argv[2]:
        print(receiver["id"])
        break
PY
)
[ -n "$RX_ID" ]
check $? "found \"$RECEIVER\" on $DEVICE"
[ -n "$RX_ID" ] || exit 1

curl -s --max-time 5 "$DEV_CONN/$RX_ID/active" -o "$WORK/receiver-before.json"
echo "  saved what it was taking, to put back at the end"

# Patch one transport file to the receiver and report what the box said.
# `$1` is the file, `$2` a slug for the artifacts.
patch_file() {
    python3 - "$1" "$WORK/$2-body.json" <<'PY'
import json, sys
with open(sys.argv[1]) as handle:
    sdp = handle.read()
body = {
    "master_enable": True,
    "activation": {"mode": "activate_immediate"},
    "transport_file": {"type": "application/sdp", "data": sdp},
}
with open(sys.argv[2], "w") as handle:
    json.dump(body, handle)
PY
    curl -s -o "$WORK/$2-response.json" -w "%{http_code}" --max-time 10 \
        -X PATCH -H "Content-Type: application/json" \
        --data @"$WORK/$2-body.json" "$DEV_CONN/$RX_ID/staged"
}

note "4. the file as advertised, patched to $RECEIVER"
code=$(patch_file "$WORK/advertised.sdp" "advertised")
echo "  HTTP $code"
sed 's/^/  /' "$WORK/advertised-response.json"; echo
if [ "$code" = "200" ]; then
    check 0 "the converter takes the OBS output's video"
elif grep -qi "SDP parsing" "$WORK/advertised-response.json"; then
    check 1 "the converter still cannot parse it — this is OBS-FIX-03's own fault, unfixed"
else
    echo "  NOTE: refused, but not for parsing — read the message above."
    echo "        This converter also refuses frame rates it does not like"
    echo "        (NMOS-FIX-02). The reference clock is not what it objected to."
fi

note "5. the control: the same file with a=ts-refclk cut out"
code=$(patch_file "$WORK/no-refclk.sdp" "no-refclk")
echo "  HTTP $code"
sed 's/^/  /' "$WORK/no-refclk-response.json"; echo
[ "$code" != "200" ] && grep -qi "SDP parsing" "$WORK/no-refclk-response.json"
check $? "without the line it is refused, and the complaint is about parsing"

note "result"
if [ $FAILURES -eq 0 ]; then
    echo "PASSED — artifacts in $WORK"
else
    echo "$FAILURES check(s) failed — artifacts in $WORK"
fi
exit $FAILURES
