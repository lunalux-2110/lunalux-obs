#!/bin/bash
# OBS-08 on the real media network: N fresh LunaLux sources in one OBS,
# each routed a different converter flow, each on the media NIC — and how
# many this Mac holds before a picture suffers.
#
#   scripts/obs08-multi-source.sh                 # measure N = 1..4, ~2.5 min
#   scripts/obs08-multi-source.sh --max 3 --hold 20
#   scripts/obs08-multi-source.sh --look 3        # the owner's eyes-on:
#                                                 # 3 sources, tiled, held
#                                                 # until Enter
#
# Every source is made the way the "+" button makes one — CreateInput with
# no settings — so what is measured is a *fresh* source's default: NMOS
# mode, on the interface this machine's settings name. Each is routed over
# IS-05 by this run's own node, from the transport file a converter
# publishes for one of its SDI inputs; each step then removes its sources,
# and the plugin's per-source session summary is the measurement (shown,
# damaged, packets lost) alongside OBS's CPU and the NIC's inbound rate.
#
# The bench is reset at the start rather than restored at the end (the
# owner's standing rule): the converters' video senders are switched on, up
# to one per source, and left on. SDI sources are on every converter input
# already. Nothing else on the network is touched.
#
# It needs OBS closed (it launches its own), and restores what it changes
# of OBS's configuration — obs-websocket, global.ini, user.ini and the
# output's saved settings (the output is kept off, so it cannot contend
# with the receivers). Evidence lands in build/obs08-multi-source/.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"

MAX=4
HOLD=20
LOOK=0
while [ $# -gt 0 ]; do
    case "$1" in
        --max) MAX="$2"; shift 2 ;;
        --hold) HOLD="$2"; shift 2 ;;
        --look) LOOK="$2"; shift 2 ;;
        *) echo "usage: $0 [--max N] [--hold SECONDS] [--look N]" >&2; exit 2 ;;
    esac
done

CONVERTERS="${LUNALUX_CONVERTERS:-10.0.0.2:8090 10.0.0.3:8090}"
REAL_CONFIG="$HOME/Library/Application Support/LunaLux/config.toml"

OBS_DIR="$HOME/Library/Application Support/obs-studio"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
GLOBAL="$OBS_DIR/global.ini"
USER_INI="$OBS_DIR/user.ini"
OUTPUT_CONFIG="$OBS_DIR/plugin_config/lunalux-obs/output.json"
NAME="LunaLuxObs08MultiSource"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
KIND="lunalux_2110_source"

STAMP=$(date +%Y-%m-%d-%H%M%S)
WORK="$REPO/build/obs08-multi-source/$STAMP"
mkdir -p "$WORK"
BENCH_PORT=$((7900 + RANDOM % 200))
NODE_PORT=$((8100 + RANDOM % 200))
export LUNALUX_CONFIG="$WORK/config.toml"

BENCH_PID=""
OBS_PID=""

note() { echo; echo "=== $* ==="; }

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
    for pair in "websocket-config.bak:$WS_CONFIG" "global.ini.bak:$GLOBAL" \
                "user.ini.bak:$USER_INI" "output.json.bak:$OUTPUT_CONFIG"; do
        backup="$WORK/${pair%%:*}"
        [ -f "$backup" ] && cp "$backup" "${pair#*:}" && echo "restored ${pair#*:}"
    done
    rm -f "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    echo "evidence: $WORK"
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

obs() { python3 "$REPO/scripts/obs_request.py" "$@"; }

receiver_id() {
    curl -s --max-time 5 "http://127.0.0.1:$NODE_PORT/x-nmos/node/v1.3/receivers" |
        python3 -c '
import json, sys
try:
    for receiver in json.load(sys.stdin):
        if receiver.get("label") == sys.argv[1]:
            print(receiver["id"]); break
except Exception:
    pass' "$1"
}

route() {
    python3 - "$NODE_PORT" "$1" "$2" <<'PY'
import json, sys, urllib.request
port, receiver_id, sdp_path = sys.argv[1:4]
body = json.dumps({
    "sender_id": None, "master_enable": True,
    "transport_file": {"type": "application/sdp", "data": open(sdp_path).read()},
    "activation": {"mode": "activate_immediate"},
}).encode()
url = f"http://127.0.0.1:{port}/x-nmos/connection/v1.1/single/receivers/{receiver_id}/staged"
request = urllib.request.Request(url, data=body, method="PATCH",
                                 headers={"Content-Type": "application/json"})
urllib.request.urlopen(request, timeout=5).read()
PY
}

en5_in_bytes() { netstat -I "$MEDIA" -b | awk 'NR==2 {print $7}'; }

# ------------------------------------------------------------------ setup

note "preconditions"
[ -d "$OBS_DIR/plugins/lunalux-obs.plugin" ] || { echo "error: plugin not installed (scripts/dev-install.sh)" >&2; exit 1; }
if pgrep -x OBS > /dev/null; then
    echo "error: OBS is running. Quit it first; this run launches its own." >&2
    trap - EXIT; exit 1
fi
MEDIA="${MEDIA_INTERFACE:-$(sed -n '/^\[network\]/,/^\[/{s/^interface = "\(.*\)"/\1/p;}' "$REAL_CONFIG" | head -1)}"
[ -n "$MEDIA" ] || { echo "error: no media interface in $REAL_CONFIG; set MEDIA_INTERFACE" >&2; exit 1; }
ifconfig "$MEDIA" | grep -E "media:" | sed "s/^/  $MEDIA /"
echo "  this machine: $(sysctl -n hw.model), $(sysctl -n hw.ncpu) cores"

note "this run's settings (media interface $MEDIA; node on loopback :$NODE_PORT)"
(cd "$ENGINE" && cargo build --release -q -p lunalux-bench) || exit 1
BENCH="$ENGINE/target/release/lunalux-bench"
"$BENCH" --config "$LUNALUX_CONFIG" --check > /dev/null || exit 1
python3 - "$LUNALUX_CONFIG" "$MEDIA" "$BENCH_PORT" "$NODE_PORT" "$WORK/results" <<'PY'
import re, sys
path, media, bench_port, node_port, results = sys.argv[1:6]
text = open(path).read()
def in_section(text, section, key, value):
    start = text.index(f"[{section}]")
    end = text.find("\n[", start + 1)
    end = len(text) if end == -1 else end
    body = re.sub(rf"(?m)^{key} = .*$", f"{key} = {value}", text[start:end], count=1)
    return text[:start] + body + text[end:]
text = in_section(text, "network", "interface", f'"{media}"')
text = in_section(text, "bench", "port", bench_port)
text = in_section(text, "bench", "results", f'"{results}"')
text = in_section(text, "node", "port", node_port)
# The node's API on loopback, not advertised on the plant: this run is
# its own controller, and a second LunaLux node on the network would be
# noise for anything else watching it.
text = in_section(text, "node", "interface", '"lo0"')
open(path, "w").write(text)
PY

WANT=$MAX
[ "$LOOK" -gt "$WANT" ] && WANT=$LOOK
note "reset: the converters' video senders on (up to $WANT), and their stream descriptions"
python3 - "$WORK" "$WANT" $CONVERTERS <<'PY'
import json, sys, urllib.request
work, want, converters = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
def get(url):
    with urllib.request.urlopen(url, timeout=5) as r:
        return r.read().decode()
flows = []
for host in converters:
    base = f"http://{host}/x-nmos"
    video = {f["id"] for f in json.loads(get(f"{base}/node/v1.3/flows"))
             if f.get("format") == "urn:x-nmos:format:video"}
    senders = sorted((s for s in json.loads(get(f"{base}/node/v1.3/senders"))
                      if s.get("flow_id") in video), key=lambda s: s["label"])
    for sender in senders:
        flows.append((host, sender))
# Interleave the converters, so two sources are two boxes' flows.
by_host = {}
for host, sender in flows:
    by_host.setdefault(host, []).append(sender)
order = []
while any(by_host.values()):
    for host in list(by_host):
        if by_host[host]:
            order.append((host, by_host[host].pop(0)))
chosen = order[:want]
groups = set()
for index, (host, sender) in enumerate(chosen, start=1):
    base = f"http://{host}/x-nmos/connection/v1.1/single/senders/{sender['id']}"
    body = json.dumps({"master_enable": True,
                       "activation": {"mode": "activate_immediate"}}).encode()
    request = urllib.request.Request(f"{base}/staged", data=body, method="PATCH",
                                     headers={"Content-Type": "application/json"})
    urllib.request.urlopen(request, timeout=5).read()
    sdp = get(f"{base}/transportfile")
    group = next((l.split()[2].split("/")[0] for l in sdp.splitlines() if l.startswith("c=")), "?")
    rate = next((p.split("=")[1] for l in sdp.splitlines() if "exactframerate" in l
                 for p in l.replace(";", " ").split() if p.startswith("exactframerate")), "?")
    groups.add(group)
    open(f"{work}/flow{index}.sdp", "w").write(sdp)
    print(f"  flow {index}: {host} {sender['label']:<9} -> {group} @ {rate}")
if len(groups) < len(chosen):
    print("error: two chosen senders share a group; the converters' destinations need fixing",
          file=sys.stderr)
    sys.exit(1)
if len(chosen) < want:
    print(f"  (only {len(chosen)} video senders on the converters)")
PY
[ $? -eq 0 ] || exit 1
FLOWS=$(ls "$WORK"/flow*.sdp | wc -l | tr -d ' ')

note "OBS configuration (backed up, restored on exit)"
cp "$WS_CONFIG" "$WORK/websocket-config.bak"
cp "$GLOBAL" "$WORK/global.ini.bak"
[ -f "$USER_INI" ] && cp "$USER_INI" "$WORK/user.ini.bak"
if [ -f "$OUTPUT_CONFIG" ]; then
    cp "$OUTPUT_CONFIG" "$WORK/output.json.bak"
    python3 -c 'import json,sys; p=sys.argv[1]; c=json.load(open(p)); c["send"]=False; json.dump(c,open(p,"w"))' "$OUTPUT_CONFIG"
fi
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
config = json.load(open(path))
config.update(server_enabled=True, auth_required=False, server_port=4455)
json.dump(config, open(path, "w"), indent=2)
PY
mkdir -p "$PROFILE_DIR"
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
python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
    --image /dev/null --source-name "Backdrop" --size 1920x1080 --scene-name Program || exit 1

"$BENCH" --config "$LUNALUX_CONFIG" > "$WORK/bench.log" 2>&1 &
BENCH_PID=$!
for _ in $(seq 1 40); do nc -z 127.0.0.1 "$NODE_PORT" 2>/dev/null && break; sleep 0.25; done

rm -f "$OBS_DIR/.sentinel/"run_* 2>/dev/null
/Applications/OBS.app/Contents/MacOS/OBS --collection "$NAME" --profile "$NAME" \
    --scene Program --disable-updater --disable-shutdown-check >> "$WORK/obs.log" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 60); do nc -z 127.0.0.1 4455 2>/dev/null && break; sleep 0.5; done
nc -z 127.0.0.1 4455 2>/dev/null || { echo "error: obs-websocket never came up" >&2; exit 1; }
sleep 2

# Adds N fresh sources, tiled on the canvas, and routes source k flow k.
add_and_route() {
    local n="$1" cols=2
    [ "$n" -gt 4 ] && cols=3
    for k in $(seq 1 "$n"); do
        local name="Source $k" flow=$(( (k - 1) % FLOWS + 1 ))
        local item
        item=$(obs CreateInput "{\"sceneName\": \"Program\", \"inputName\": \"$name\", \"inputKind\": \"$KIND\", \"inputSettings\": {}}" |
            python3 -c 'import json,sys; print(json.load(sys.stdin)["sceneItemId"])')
        local scale x y
        scale=$(python3 -c "print(1/$cols)")
        x=$(python3 -c "print(((($k-1) % $cols)) * 1920 / $cols)")
        y=$(python3 -c "print(((($k-1) // $cols)) * 1080 / $cols)")
        obs SetSceneItemTransform "{\"sceneName\": \"Program\", \"sceneItemId\": $item, \"sceneItemTransform\": {\"positionX\": $x, \"positionY\": $y, \"scaleX\": $scale, \"scaleY\": $scale}}" > /dev/null
        local id=""
        for _ in $(seq 1 20); do id=$(receiver_id "$name"); [ -n "$id" ] && break; sleep 0.5; done
        [ -n "$id" ] || { echo "  $name never reached the node" >&2; continue; }
        route "$id" "$WORK/flow$flow.sdp"
    done
}

remove_sources() {
    for k in $(seq 1 "$1"); do
        obs RemoveInput "{\"inputName\": \"Source $k\"}" > /dev/null 2>&1
    done
    sleep 2
}

# ------------------------------------------------------------------ the eyes-on hold

if [ "$LOOK" -gt 0 ]; then
    note "$LOOK fresh sources, each routed a different flow — look at OBS"
    add_and_route "$LOOK"
    sleep 5
    grep -F "': receiving" "$WORK/obs.log" | sed 's/ — receive path.*//; s/^/  /'
    echo
    echo "OBS is showing $LOOK sources, tiled. Each should be its own picture."
    echo "Nothing was typed into any of them."
    printf "Press Enter when you have looked (and say what you saw)... "
    read -r _
    remove_sources "$LOOK"
    grep -F "session ended" "$WORK/obs.log" | sed 's/^/  /'
    exit 0
fi

# ------------------------------------------------------------------ the measurement

SUMMARY="$WORK/summary.txt"
: > "$SUMMARY"
for n in $(seq 1 "$MAX"); do
    note "N = $n: $n fresh sources, $n flows, ${HOLD} s"
    : > "$WORK/step.log"
    START_LINE=$(( $(wc -l < "$WORK/obs.log" | tr -d " ") + 1 ))
    add_and_route "$n"
    sleep 4
    before=$(en5_in_bytes); t0=$(date +%s)
    cpu_total=0; samples=0
    while [ $(( $(date +%s) - t0 )) -lt "$HOLD" ]; do
        cpu=$(ps -o %cpu= -p "$OBS_PID" | tr -d ' ')
        cpu_total=$(python3 -c "print($cpu_total + ${cpu:-0})"); samples=$((samples + 1))
        sleep 2
    done
    after=$(en5_in_bytes); t1=$(date +%s)
    mbps=$(( (after - before) * 8 / (t1 - t0) / 1000000 ))
    cpu_avg=$(python3 -c "print(round($cpu_total / max($samples, 1)))")
    pictures=0
    for k in $(seq 1 "$n"); do
        python3 "$REPO/scripts/obs_probe.py" --source "Source $k" --expect picture \
            --save "$WORK/n${n}-source$k.bmp" > "$WORK/n${n}-probe$k.txt" 2>&1 && pictures=$((pictures + 1))
    done
    remove_sources "$n"
    tail -n +"$START_LINE" "$WORK/obs.log" > "$WORK/n$n.log"
    python3 - "$WORK/n$n.log" "$n" "$mbps" "$cpu_avg" "$pictures" "$SUMMARY" <<'PY'
import re, sys
log, n, mbps, cpu, pictures, summary = sys.argv[1], int(sys.argv[2]), *sys.argv[3:5], int(sys.argv[5]), sys.argv[6]
rows = []
for line in open(log, errors="replace"):
    m = re.search(r"'(Source \d+)': session ended: shown (\d+), skipped by newest-wins (\d+) \| "
                  r"complete (\d+), damaged (\d+), .* packets placed (\d+), lost (\d+) in (\d+) gaps", line)
    if m:
        rows.append(m.groups())
iface = sorted(set(re.findall(r"': receiving \S+ @ \S+ \S+ on (\S+)", open(log, errors="replace").read())))
bad = 0
for name, shown, skipped, complete, damaged, placed, lost, gaps in sorted(rows):
    loss = int(lost) / max(int(placed) + int(lost), 1)
    print(f"  {name}: complete {complete}, damaged {damaged}, packets lost {lost} "
          f"({loss:.4%}) in {gaps} gaps; shown {shown}, skipped by OBS's tick {skipped}")
    if int(damaged) > 0 or int(lost) > 0:
        bad += 1
verdict = "clean" if bad == 0 and pictures == n and len(rows) == n else \
          f"{bad} source(s) lost packets" + ("" if pictures == n else f", {n - pictures} blank")
line = (f"N={n}: {verdict} | {mbps} Mb/s in on the media NIC | OBS {cpu}% CPU | "
        f"pictures {pictures}/{n} | joined on {', '.join(iface) or '?'}")
print(f"  {line}")
open(summary, "a").write(line + "\n")
PY
done

note "summary"
cat "$SUMMARY"
