#!/bin/bash
# OBS-07's long run — the owner's, not an agent's: OBS's audio held to the
# media clock for as long as you like, with the evidence written down.
#
#   scripts/obs07-soak.sh                 # until you press Enter
#   scripts/obs07-soak.sh --minutes 120   # or for a set time
#   scripts/obs07-soak.sh --test-ppm 77   # OBS made to look 77 ppm fast
#   scripts/obs07-soak.sh --margin high   # the output's audio safety margin
#                                         # for this run: low, normal (the
#                                         # default) or high (OBS-15)
#
# What it is for. The 2026-09-23 bench ran OBS's output for 9.3 hours and
# the log's summary said `dropped 123904` — whole ~21 ms blocks, one every
# few minutes. A 45-second run cannot show that failure or its absence;
# this can. It launches its own OBS (its own scene collection: a bars
# picture and a stereo test tone, 500 Hz left, 1 kHz right) at 1080p60 with
# the SDI embed carve, sends to 127.0.0.1 (nothing reaches the media
# network), and leaves it running. Then, afterwards:
#
#   - the log's audio-clock lines (one every 10 minutes, and one for the
#     whole run at the end): measured drift, correction, gaps, lost;
#   - the loop's own estimate of the offset at the stop, checked against
#     the measured drift. The 45 s acceptance runs only check its sign
#     (TOOL-04); `--test-ppm 77` is the way to see it find a real offset;
#   - the engine's own summary: `dropped` must be 0;
#   - a 20 s capture of the audio every 15 minutes, each tested sample by
#     sample for a break in the tone;
#   - what this machine's PTP service said its clock was doing, beside each.
#
# All of it lands in docs/evidence/obs-07-soak-<stamp>/, with a summary.md
# at the top. Hand that folder to a session to read. The captures
# themselves (about 50 MB each) are analysed and deleted.
#
# Needs: the OBS-07 plugin installed (scripts/dev-install.sh), OBS quit.
# Uses this machine's PTP service if it is running and locked (Bench on),
# and says so; otherwise the run is on the system clock and says that.
# OBS's own configuration is put back on exit, including on Ctrl-C.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"

MINUTES=""
SECONDS_LIMIT=""
FIRST_CAPTURE=$((4 * 60))   # once the loop has settled
TEST_PPM=""
EVERY_MINUTES=15
# The output's Audio safety margin (OBS-15) for this run. Normal is the
# plugin's own default, so a run that does not say gets what an operator
# who never opened the panel gets — and the summary says which it was.
MARGIN="normal"
while [ $# -gt 0 ]; do
    case "$1" in
        --minutes) MINUTES="$2"; shift 2 ;;
        # For checking the script itself: seconds, and the first capture at 10 s.
        --seconds) SECONDS_LIMIT="$2"; FIRST_CAPTURE=10; shift 2 ;;
        --test-ppm) TEST_PPM="$2"; shift 2 ;;
        --every) EVERY_MINUTES="$2"; shift 2 ;;
        --margin) MARGIN="$2"; shift 2 ;;
        -h|--help) sed -n '2,37p' "$0"; exit 0 ;;
        *) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
done

case "$MARGIN" in
    low|normal|high) ;;
    *) echo "--margin is low, normal or high, not '$MARGIN'" >&2; exit 2 ;;
esac

OBS_DIR="$HOME/Library/Application Support/obs-studio"

. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
GLOBAL="$OBS_DIR/global.ini"
USER_INI="$OBS_DIR/user.ini"
NAME="LunaLuxObs07Soak"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"
OUTPUT_NAME="LunaLux 2110 Output"

VIDEO_PORT=5224
AUDIO_PORT=$((VIDEO_PORT + 2))
DESTINATION="127.0.0.1:$VIDEO_PORT"
HZ_LEFT=500
HZ_RIGHT=1000
# The tone file is this long; OBS loops it. A capture is never taken
# across the loop point — that seam is OBS's media source, not the output.
TONE_SECONDS=600
CAPTURE_SECONDS=20

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="docs/evidence/obs-07-soak-$STAMP"
WORK="$REPO/build/obs07-soak-$STAMP"
mkdir -p "$WORK" "$OUT"
LOG="$WORK/obs.log"
FIGURES="$OUT/captures.txt"

obs() { python3 scripts/obs_request.py "$@"; }
say() { echo "[$(date +%H:%M:%S)] $*" | tee -a "$OUT/run.txt"; }

OBS_PID=""
BENCH_PORT=""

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

restore() {
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    rm -f "$WORK/tone.wav"
}

ptp_ppm() {
    [ -n "$BENCH_PORT" ] || { echo ""; return 0; }
    curl -s --max-time 3 "http://127.0.0.1:$BENCH_PORT/node-service/v1/ptp" 2>/dev/null \
        | python3 -c 'import json,sys
try:
    d = json.load(sys.stdin)
    print("%.2f" % d["freq_ppm"] if d.get("locked") else "")
except Exception:
    print("")'
}

# Where OBS is in the tone file, in seconds, or empty.
tone_cursor() {
    obs GetMediaInputStatus '{"inputName": "Tone"}' 2>/dev/null | python3 -c 'import json,sys
try:
    d = json.load(sys.stdin)
    d = d.get("responseData", d)
    print("%.1f" % (d["mediaCursor"] / 1000.0) if d.get("mediaCursor") is not None else "")
except Exception:
    print("")'
}

N_CAPTURES=0
take_capture() {
    # Clear of the loop point: if the file ends inside the capture, wait
    # for it to go round first.
    local cursor; cursor="$(tone_cursor)"
    if [ -n "$cursor" ]; then
        local left
        left="$(python3 -c "print(int($TONE_SECONDS - $cursor))")"
        if [ "$left" -lt $((CAPTURE_SECONDS + 3)) ]; then
            sleep $((left + 3))
        fi
    fi
    N_CAPTURES=$((N_CAPTURES + 1))
    local file="$WORK/capture-$N_CAPTURES.pcap" pid
    local at; at="$(date +%H:%M:%S)"
    local ptp; ptp="$(ptp_ppm)"
    tcpdump -i lo0 -B 65536 -s 512 -w "$file" "udp and dst port $AUDIO_PORT" 2>/dev/null &
    pid=$!
    sleep "$CAPTURE_SECONDS"
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    echo "$N_CAPTURES $at ptp_ppm=${ptp:-none}" >> "$WORK/captures.list"
    say "capture $N_CAPTURES taken (${CAPTURE_SECONDS} s${ptp:+; PTP: media clock vs this Mac $ptp ppm})"
}

finish() {
    status=$?
    trap - EXIT INT TERM HUP QUIT
    echo
    say "stopping"
    if [ -n "$OBS_PID" ]; then
        obs StopOutput "{\"outputName\": \"$OUTPUT_NAME\"}" > /dev/null 2>&1
        sleep 3
    fi
    stop_obs
    restore
    say "OBS's configuration restored (websocket, global.ini, user.ini, output settings)"

    grep -E "\[lunalux\]" "$LOG" > "$OUT/obs-lunalux.log" 2>/dev/null
    echo "analysing $N_CAPTURES captures..."
    : > "$FIGURES"
    if [ -f "$WORK/captures.list" ]; then
        while read -r n at ptp; do
            echo "== capture $n at $at ($ptp)" >> "$FIGURES"
            python3 scripts/wire_probe.py --check-continuity "$WORK/capture-$n.pcap" \
                --channels 16 --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" >> "$FIGURES" 2>&1
            echo "exit $?" >> "$FIGURES"
            rm -f "$WORK/capture-$n.pcap"
        done < "$WORK/captures.list"
    fi
    summarize
    echo
    echo "evidence: $OUT  (summary.md first)"
    exit $status
}
trap finish EXIT INT TERM HUP QUIT

summarize() {
    python3 - "$OUT" "$LOG" "$FIGURES" "${TEST_PPM:-0}" "$MARGIN" <<'PY'
import re, sys
out, log, figures, test_ppm = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
margin = sys.argv[5]
lines = open(log, errors="replace").read().splitlines() if log else []
lunalux = [l[l.index("[lunalux]"):] for l in lines if "[lunalux]" in l]
clock = [l for l in lunalux if l.startswith("[lunalux] audio clock")]
run = [l for l in clock if "over the run" in l]
ended = [l for l in lunalux if l.startswith("[lunalux] audio ended")]
tx = [l for l in lunalux if l.startswith("[lunalux] transmission ended")]

def field(line, name):
    m = re.search(rf"\b{name}=([-+0-9.]+)", line)
    return float(m.group(1)) if m else None

md = ["# OBS-07 soak — summary", ""]
verdict = []
# The margin asked for, and what the plugin says it ran with — two
# sources, so a build that ignored the setting shows as a mismatch rather
# than as a figure quietly measured at the wrong margin.
said = [l for l in lunalux if l.startswith("[lunalux] audio safety margin:")]
if said:
    md += [f"**Audio safety margin:** {margin} asked for; the output logged "
           f"`{said[-1][len('[lunalux] '):]}`", ""]
    verdict.append((f"the output ran at the {margin} margin asked for",
                    said[-1].startswith(f"[lunalux] audio safety margin: {margin} ")))
else:
    md += [f"**Audio safety margin:** {margin} asked for; the output never said which "
           f"margin it ran with (a build older than OBS-15?).", ""]
if run:
    r = run[-1]
    drift, corr = field(r, "drift_ppm"), field(r, "correction_ppm")
    secs, gaps, lost = field(r, "seconds"), field(r, "gaps"), field(r, "lost")
    events = field(r, "events") or 0
    md += [f"**Over the run ({secs / 60:.0f} min measured):** OBS's sound ran "
           f"**{drift:+.3f} ppm** against the media clock; the resampler corrected "
           f"**{corr:+.3f} ppm** (difference {corr - drift:+.3f}). "
           f"Gaps {gaps:.0f}, lost {lost:.0f}. Events set aside from the figures "
           f"(level steps that were not the clocks): {events:.0f}."
           + (f" Test offset {test_ppm:+.1f} ppm was in force." if test_ppm else ""), ""]
    # They differ by however far the level moved between the run's ends:
    # the priming second sets it to within ~70 frames, and the loop takes a
    # minute or so to settle it. 120 frames over the run, plus 0.2 ppm.
    tol = 120 / (secs * 48000) * 1e6 + 0.2
    verdict.append((f"correction matches drift (within {tol:.2f} ppm)", abs(corr - drift) < tol))
    # The loop's own estimate of the offset (its integral), as the stop
    # found it — the figure obs07-acceptance.sh's 45 s runs are too short
    # to check (TOOL-04). It is a value at one instant, not an average: in
    # the simulation's 10-minute runs it ends within 4.7 ppm of the run's
    # drift (worst: -82.2 against -77.5), so twice that is the bar. Under
    # five minutes the integral has not had enough periods to be judged.
    loop = field(r, "loop_ppm")
    if loop is not None:
        md += [f"**The loop's estimate at the stop:** **{loop:+.2f} ppm**, against the "
               f"measured drift {drift:+.3f} (difference {loop - drift:+.2f})."
               + (f" With the {test_ppm:+.1f} ppm test offset, the drift is the offset "
                  f"plus the real clocks' difference." if test_ppm else ""), ""]
        if secs >= 300:
            verdict.append(("the loop's estimate matches the measured drift (within 10 ppm)",
                            abs(loop - drift) < 10.0))
        else:
            md += [f"(Not judged: {secs:.0f} s measured is too short for the loop's "
                   f"estimate. It needs five minutes or more.)", ""]
    verdict.append(("no gaps, nothing lost", gaps == 0 and lost == 0))
else:
    md += ["**No whole-run audio-clock line in the log** — the output may not have "
           "stopped cleanly. The periodic lines below are what there is.", ""]
if ended:
    m = re.search(r"dropped (\d+), silence (\d+)", ended[-1])
    if m:
        md += [f"**Engine:** dropped {m.group(1)} (whole blocks refused by the ring — "
               f"the bench's failure), silence {m.group(2)} (includes the ~1 s before "
               f"the first sample; a gap would also be counted above).", ""]
        verdict.append(("engine dropped 0", m.group(1) == "0"))
if tx:
    md += ["```", tx[-1], "```", ""]

caps = open(figures).read() if figures else ""
blocks = [b for b in caps.split("== capture ") if b.strip()]
clean = sum(1 for b in blocks if "exit 0" in b)
md += [f"**Captures:** {clean} of {len(blocks)} unbroken (each 20 s of wire 1-2, "
       f"every sample tested for a break in the tone).", ""]
verdict.append(("every capture unbroken", clean == len(blocks) and len(blocks) > 0))

md += ["## Verdict", ""]
for what, ok in verdict:
    md.append(f"- [{'X' if ok else ' '}] {what}")
md += ["", "## The audio-clock lines, as logged", "", "```"] + clock + ["```", "",
       "## Captures", "", "```", caps.strip(), "```", ""]
open(f"{out}/summary.md", "w").write("\n".join(md))
print("\n".join(md[: md.index("## The audio-clock lines, as logged")]))
PY
}

# ----------------------------------------------------------------- checks
if [ ! -d "$OBS_DIR/plugins/lunalux-obs.plugin" ] || ! strings \
    "$OBS_DIR/plugins/lunalux-obs.plugin/Contents/MacOS/lunalux-obs" \
    | grep -q LUNALUX_OBS_AUDIO_TEST_PPM; then
    trap - EXIT
    echo "The OBS-07 plugin is not installed. Run scripts/dev-install.sh first." >&2
    exit 1
fi
if pgrep -x OBS > /dev/null; then
    trap - EXIT
    echo "OBS is running. It allows one instance — quit it, then run this again." >&2
    exit 1
fi
for port in ${OBS07_BENCH_PORT:-} 7810 7840 7800; do
    if curl -s --max-time 2 "http://127.0.0.1:$port/node-service/v1/ptp" 2>/dev/null \
        | grep -q '"locked":true'; then
        BENCH_PORT=$port
        break
    fi
done

# ----------------------------------------------------------------- setup
owner_config_save || exit 1
mkdir -p "$PLUGIN_CONFIG_DIR" "$OBS_DIR/basic/scenes" "$PROFILE_DIR"
python3 - "$WS_CONFIG" <<'PY'
import json, sys
path = sys.argv[1]
config = json.load(open(path))
config.update({"server_enabled": True, "auth_required": False, "server_port": 4455})
json.dump(config, open(path, "w"), indent=2)
PY
python3 - "$OUTPUT_CONFIG" "$DESTINATION" "$MARGIN" <<'PY'
import json, os, sys
path, destination, margin = sys.argv[1:4]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({"destination": destination, "interface": "lo0",
                 "label": "LunaLux OBS-07 Soak", "send": True, "audio": True,
                 "audio_destination": "", "audio_channels": 2, "audio_shape": "sdi-embed",
                 "audio_margin": margin})
json.dump(settings, open(path, "w"), indent=4)
PY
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
python3 scripts/wire_probe.py --make-tone "$WORK/tone.wav" --seconds "$TONE_SECONDS" \
    --hz "$HZ_LEFT" --hz-right "$HZ_RIGHT" > /dev/null
python3 scripts/make_scene.py --out "$SCENE_FILE" --collection "$NAME" \
    --image "$WORK/bars.png" --audio "$WORK/tone.wav" --size 1920x1080 \
    --source-name "Bars" --scene-name "Program" > /dev/null

say "OBS-07 soak: 1080p60, SDI embed, tone 500/1000 Hz, to 127.0.0.1, audio margin $MARGIN"
say "plugin: $(stat -f '%Sm' "$OBS_DIR/plugins/lunalux-obs.plugin/Contents/MacOS/lunalux-obs")"
if [ -n "$BENCH_PORT" ]; then
    say "PTP: this machine's service is locked (Bench on :$BENCH_PORT) — media clock vs this Mac $(ptp_ppm) ppm"
else
    say "PTP: no locked service found — this run is on the system clock (localmac)"
fi
[ -n "$TEST_PPM" ] && say "TEST: OBS made to look $TEST_PPM ppm fast (LUNALUX_OBS_AUDIO_TEST_PPM)"

LUNALUX_OBS_AUDIO_TEST_PPM="$TEST_PPM" /Applications/OBS.app/Contents/MacOS/OBS \
    --collection "$NAME" --profile "$NAME" --scene "Program" \
    --disable-updater --disable-shutdown-check > "$LOG" 2>&1 &
OBS_PID=$!
for _ in $(seq 1 90); do
    [ -s "$PROGRAM_SDP" ] && break
    kill -0 "$OBS_PID" 2>/dev/null || break
    sleep 0.5
done
if [ ! -s "$PROGRAM_SDP" ]; then
    say "the output never started — see $LOG"
    exit 1
fi
cp "$PROGRAM_SDP" "$OUT/program.sdp"
say "sending. $(grep -m1 -o 'ts-refclk:[^ ]*' "$PROGRAM_SDP")"
if [ -n "$SECONDS_LIMIT" ]; then
    say "running for $SECONDS_LIMIT s — a check of this script, not a soak"
elif [ -n "$MINUTES" ]; then
    say "running for $MINUTES minutes (Enter stops it sooner)"
else
    say "running until you press Enter"
fi

# ----------------------------------------------------------------- run
START=$SECONDS
NEXT_CAPTURE=$((START + FIRST_CAPTURE))
while :; do
    if [ -t 0 ]; then
        read -r -t 5 _ && break
    else
        sleep 5   # no terminal to press Enter in: --minutes or Ctrl-C ends it
    fi
    kill -0 "$OBS_PID" 2>/dev/null || { say "OBS exited on its own — see $LOG"; break; }
    NOW=$SECONDS
    if [ -n "$MINUTES" ] && [ $((NOW - START)) -ge $((MINUTES * 60)) ]; then
        break
    fi
    if [ -n "$SECONDS_LIMIT" ] && [ $((NOW - START)) -ge "$SECONDS_LIMIT" ]; then
        break
    fi
    if [ "$NOW" -ge "$NEXT_CAPTURE" ]; then
        take_capture
        NEXT_CAPTURE=$((SECONDS + EVERY_MINUTES * 60))
    fi
    LAST="$(grep '\[lunalux\] audio clock: ' "$LOG" | tail -1)"
    if [ -n "$LAST" ] && [ "$LAST" != "${SHOWN:-}" ]; then
        SHOWN="$LAST"
        say "$(echo "$LAST" | sed 's/^.*\[lunalux\] //; s/ \[drift_ppm.*//')"
    fi
done
# `finish` runs on exit: stop, restore, analyse, summarise.
