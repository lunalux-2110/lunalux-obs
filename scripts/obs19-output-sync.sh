#!/bin/bash
# OBS-19: lip-sync through the OBS output, measured by content, machine to
# machine, unattended.
#
#   scripts/obs19-output-sync.sh [--margins "low normal high"] [--seconds 30]
#                                [--out raw|pyrowave] [--low-latency-audio]
#                                [--pattern-on HOST] [--reader-on HOST]
#                                [--label TEXT] [--env NAME=VALUE ...]
#
#   HOST (the-brain): lunalux-pattern sync-test ──▶ this Mac's OBS source
#                     (a circle lights on the       ─▶ canvas + mix
#                      frame its beep starts)        ─▶ OBS output (raw + audio)
#                                                    ─▶ READER (lab-brat):
#                                                       probe live --sync-test
#
# One OBS launch per audio safety margin, the output carrying both essences;
# the reader joins OBS's `program.sdp` (both essences in one description)
# for `--seconds` and pairs every flash in the picture with its beep in the
# sound, two ways: by RTP timestamp (what a receiver that aligns by
# timestamp — the wall — plays) and by arrival (what a receiver that plays
# on arrival plays). Positive: the sound is late. EBU R37 allows sound at
# most 60 ms late and 40 ms early; this brief's bar is one frame.
#
# The skew output-acceptance.sh reports is stamps against stamps; this is
# the content. The end-to-end figure includes the OBS *source*'s own
# placement of its sound (obs09-acceptance.sh: a few ms), because that is
# what an operator gets.
#
# Like lat02-budget.sh: this Mac's gate lock is taken and a quiet Mac is
# waited for (a build beside OBS wrecks the numbers), the pattern host's
# gate lock is held for the run too, and nothing is installed anywhere. The
# pattern is the host's installed one; the reader is this worktree's own
# `lunalux-probe` (`LUNALUX_ENGINE`'s release build, which has
# `--sync-test`), copied into a scratch folder on the reader host and
# removed afterwards. On this Mac the branch's plugin is put in place for
# the run and whatever was installed is put back, with the owner's OBS
# configuration (TOOL-03).
#
# `--pattern-on local` runs the pattern on this Mac instead, to OBS over
# loopback unicast (OBS-09's arrangement): what a networked, PTP-referenced
# source adds is then the difference between the two.
#
# `--env NAME=VALUE` sets a variable in OBS's environment for every run (an
# experiment's switch: LUNALUX_OBS_FRAME_QUEUE=4 is OBS-15's video queue,
# LUNALUX_OBS_AUDIO_FROM_RAW=1 is the sound through libobs's raw output as
# before OBS-20).
#
# `--out pyrowave` sends the picture compressed (OBS-20): the reader decodes
# it and reads the flash off the decoded frame (`probe live --sync-test` on
# a compressed description). `--low-latency-audio` turns on OBS's
# Settings → Advanced → Low-latency audio buffering mode for the run (put
# back with the rest of the owner's configuration); the output's log says
# what libobs reported.
# Evidence: docs/evidence/obs-19-<stamp>/, a README.md with the table.
set -u

cd "$(dirname "$0")/.."
REPO="$PWD"
ENGINE="${LUNALUX_ENGINE:-$REPO/../lunalux-engine}"
MARGINS="low normal high"
SECONDS_EACH=30
PATTERN_HOST=the-brain
READER_HOST=lab-brat
LABEL=""
OUT_CODEC=raw
LOW_LATENCY_AUDIO=""
OBS_ENV=()
while [ $# -gt 0 ]; do
    case "$1" in
        --margins) MARGINS="$2"; shift 2 ;;
        --seconds) SECONDS_EACH="$2"; shift 2 ;;
        --pattern-on) PATTERN_HOST="$2"; shift 2 ;;
        --reader-on) READER_HOST="$2"; shift 2 ;;
        --label) LABEL="$2"; shift 2 ;;
        --out) OUT_CODEC="$2"; shift 2 ;;
        --low-latency-audio) LOW_LATENCY_AUDIO=1; shift ;;
        --env)
            case "$2" in
                [A-Z_]*=*) OBS_ENV+=("$2") ;;
                *) echo "obs19: --env takes NAME=VALUE" >&2; exit 2 ;;
            esac
            shift 2 ;;
        *) echo "obs19: unknown argument $1" >&2; exit 2 ;;
    esac
done
for margin in $MARGINS; do
    case "$margin" in low|normal|high) ;; *) echo "obs19: --margins takes low, normal, high" >&2; exit 2 ;; esac
done
case "$OUT_CODEC" in raw|pyrowave) ;; *) echo "obs19: --out raw|pyrowave" >&2; exit 2 ;; esac
CODEC_DIR="${LUNALUX_CODEC_DIR:-$HOME/Library/Application Support/LunaLux/codecs}"
# One run per margin of --seconds is the brief's own allowance; longer is a
# person's run, not a session's (the bench-run rule).
[ "$SECONDS_EACH" -le 45 ] 2>/dev/null || { echo "obs19: --seconds is at most 45" >&2; exit 2; }

IFACE=en5
. "$REPO/scripts/lib/lat02-remote.sh"
SSH=("${LAT02_SSH[@]}")
# Groups nothing else uses: the pattern, and OBS's output (its sound takes
# the port two past the picture's).
PATTERN_DEST=239.21.103.1:5004
OBS_DEST=239.21.103.3:5004

OBS_DIR="$HOME/Library/Application Support/obs-studio"
. "$REPO/scripts/lib/owner-obs-config.sh"
WS_CONFIG="$OBS_DIR/plugin_config/obs-websocket/config.json"
PLUGIN_CONFIG_DIR="$OBS_DIR/plugin_config/lunalux-obs"
OUTPUT_CONFIG="$PLUGIN_CONFIG_DIR/output.json"
PROGRAM_SDP="$PLUGIN_CONFIG_DIR/program.sdp"
INSTALLED="$OBS_DIR/plugins/lunalux-obs.plugin"
BRANCH_PLUGIN="$REPO/build/cmake/lunalux-obs.plugin"
PROBE="$ENGINE/target/release/lunalux-probe"
NAME="LunaLuxObs19"
SCENE_FILE="$OBS_DIR/basic/scenes/$NAME.json"
PROFILE_DIR="$OBS_DIR/basic/profiles/$NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="$REPO/docs/evidence/obs-19-$STAMP$([ "$OUT_CODEC" = raw ] || echo "-$OUT_CODEC")$([ -n "$LOW_LATENCY_AUDIO" ] && echo "-lowlatency")"
WORK="$REPO/build/obs19-$STAMP"
PLUGIN_BACKUP="$WORK/installed-before.plugin"
REMOTE="obs19-$STAMP"
export LUNALUX_CONFIG="$WORK/config.toml"

if pgrep -xq OBS; then
    echo "obs19: OBS is running. Quit it first; this run launches its own." >&2
    exit 2
fi
[ -d "$BRANCH_PLUGIN" ] || { echo "obs19: build the plugin first (scripts/build.sh)" >&2; exit 2; }
"$PROBE" live --help 2>/dev/null | grep -q -- --sync-test ||
    { echo "obs19: $PROBE has no --sync-test (cargo build --release -p lunalux-probe in LUNALUX_ENGINE)" >&2; exit 2; }
LOCAL_PATTERN=""
[ "$PATTERN_HOST" = local ] && LOCAL_PATTERN=1
for host in $([ -z "$LOCAL_PATTERN" ] && echo "$PATTERN_HOST") "$READER_HOST"; do
    "${SSH[@]}" "$host" true || { echo "obs19: cannot reach $host" >&2; exit 2; }
done
[ "$(lat02_os "$READER_HOST")" = Darwin ] && [ "$(uname -m)" = "$("${SSH[@]}" "$READER_HOST" uname -m)" ] ||
    { echo "obs19: the reader host must be a Mac like this one (the probe is copied, not built there)" >&2; exit 2; }

# This machine's gate lock, then a quiet machine.
. "$ENGINE/scripts/lib-gate-lock.sh"
gate_lock_acquire
echo "OBS-19 measuring through OBS (obs19-output-sync.sh, pid $$) since $(date '+%H:%M:%S')" > "$GATE_LOCK_INFO"
# A quiet machine: no build, no test binary, Spotlight settled (OBS-20,
# the engine's lib-quiet-mac.sh). Says what it waits for every 30 s.
. "$ENGINE/scripts/lib-quiet-mac.sh"
quiet_mac_wait obs19 20 || exit $?
mkdir -p "$OUT" "$WORK"

if [ -n "$LOCAL_PATTERN" ]; then
    P_DIR="$WORK"; P_IFACE=lo0; IFACE_SOURCE=lo0; PATTERN_DEST=127.0.0.1:5204
    LOCAL_PATTERN_BIN="$ENGINE/target/release/lunalux-pattern"
    [ -x "$LOCAL_PATTERN_BIN" ] || LOCAL_PATTERN_BIN="$HOME/Applications/LunaLux/bin/lunalux-pattern"
else
    P_DIR=$(lat02_remote_dir "$PATTERN_HOST" "$REMOTE"); P_BIN=$(lat02_remote_bin "$PATTERN_HOST")
    P_IFACE=$(lat02_remote_iface "$PATTERN_HOST"); IFACE_SOURCE="$IFACE"
fi
R_DIR=$(lat02_remote_dir "$READER_HOST" "$REMOTE")
R_IFACE=$(lat02_remote_iface "$READER_HOST")
[ -n "$P_IFACE" ] && [ -n "$R_IFACE" ] ||
    { echo "obs19: no 10.0.0.x interface on $PATTERN_HOST or $READER_HOST" >&2; exit 2; }

OBS_PID=""
PATTERN_SSH=""
HOLD_SSH=""
HOLD_TAG="600.$$"
cleanup() {
    status=$?
    if [ -n "$OBS_PID" ]; then
        kill "$OBS_PID" 2>/dev/null
        for _ in $(seq 1 30); do kill -0 "$OBS_PID" 2>/dev/null || break; sleep 0.5; done
        kill -9 "$OBS_PID" 2>/dev/null
    fi
    if [ -n "$PATTERN_SSH" ] && [ -n "$LOCAL_PATTERN" ]; then
        kill "$PATTERN_SSH" 2>/dev/null
    elif [ -n "$PATTERN_SSH" ]; then
        "${SSH[@]}" "$PATTERN_HOST" "pkill -f '$P_DIR/pattern.sdp' 2>/dev/null; true"
        kill "$PATTERN_SSH" 2>/dev/null
    fi
    "${SSH[@]}" "$READER_HOST" "pkill -f '$R_DIR/probe' 2>/dev/null; rm -rf ~/$R_DIR" 2>/dev/null
    [ -z "$LOCAL_PATTERN" ] && "${SSH[@]}" "$PATTERN_HOST" "rm -rf ~/$P_DIR" 2>/dev/null
    if [ -n "$HOLD_SSH" ]; then
        "${SSH[@]}" "$PATTERN_HOST" "pkill -f 'sleep $HOLD_TAG' 2>/dev/null; true"
        kill "$HOLD_SSH" 2>/dev/null
    fi
    owner_config_restore
    rm -f "$PROGRAM_SDP" "$SCENE_FILE" "$SCENE_FILE.bak"
    rm -rf "$PROFILE_DIR"
    if [ -d "$PLUGIN_BACKUP" ]; then
        rm -rf "$INSTALLED"
        mv "$PLUGIN_BACKUP" "$INSTALLED"
    elif [ -n "${PLUGIN_SWAPPED:-}" ]; then
        rm -rf "$INSTALLED"
    fi
    rm -rf "$WORK"
    gate_lock_release
    exit $status
}
trap cleanup EXIT INT TERM HUP QUIT

# The pattern host's own gate lock, held in an ssh session for the run: a
# gate or a measurement there would move the pattern's timing, and ours
# would move theirs. Linux has flock(1); a Mac pattern host is not locked.
if [ -z "$LOCAL_PATTERN" ] && [ "$(lat02_os "$PATTERN_HOST")" = Linux ]; then
    echo "=== holding $PATTERN_HOST's gate lock ==="
    "${SSH[@]}" "$PATTERN_HOST" "flock -w 900 /tmp/lunalux-gate.lock sh -c \
        'echo \"OBS-19 measuring from $(hostname -s) (obs19-output-sync.sh) since \$(date +%H:%M:%S)\" \
         > /tmp/lunalux-gate.lock.info; echo held; exec sleep $HOLD_TAG'" > "$WORK/hold.log" 2>&1 &
    HOLD_SSH=$!
    for _ in $(seq 1 900); do
        grep -q held "$WORK/hold.log" 2>/dev/null && break
        kill -0 "$HOLD_SSH" 2>/dev/null || break
        sleep 1
    done
    grep -q held "$WORK/hold.log" ||
        { echo "obs19: could not take $PATTERN_HOST's gate lock in 15 min" >&2; exit 75; }
fi

# What every machine was doing: a sender sharing the GPU or the NIC moves
# the numbers, and the reader of the evidence should see it.
{
    echo "## $(hostname -s)"; uptime; ps -Ao pcpu,comm -r | head -8
    for host in $([ -z "$LOCAL_PATTERN" ] && echo "$PATTERN_HOST") "$READER_HOST"; do
        echo; echo "## $host"; "${SSH[@]}" "$host" "uptime; ps -eo pcpu,comm --sort=-pcpu 2>/dev/null | head -6 || ps -Ao pcpu,comm -r | head -6"
    done
} > "$OUT/machines.txt" 2>&1

echo "=== the reader, to $READER_HOST ($R_IFACE) ==="
"${SSH[@]}" "$READER_HOST" "mkdir -p ~/$R_DIR" || exit 1
scp -q "$PROBE" "$READER_HOST:$R_DIR/probe" || exit 1
"$PROBE" --version > "$OUT/probe-version.txt" 2>&1
git -C "$ENGINE" rev-parse --short HEAD >> "$OUT/probe-version.txt" 2>&1

echo "=== the sync-test, on $PATTERN_HOST ($P_IFACE) ==="
RUN_SECONDS=$(( $(echo "$MARGINS" | wc -w) * (SECONDS_EACH + 30) + 30 ))
if [ -n "$LOCAL_PATTERN" ]; then
    { "$LOCAL_PATTERN_BIN" --version; "$LOCAL_PATTERN_BIN" sync-test --size 1920x1080 --rate 60 \
        --dest $PATTERN_DEST --iface lo0 --no-nmos --duration $RUN_SECONDS \
        --sdp-out "$OUT/pattern.sdp"; } > "$OUT/pattern.log" 2>&1 &
    PATTERN_SSH=$!
    for _ in $(seq 1 40); do [ -s "$OUT/pattern.sdp" ] && break; sleep 0.5; done
    [ -s "$OUT/pattern.sdp" ] || { echo "obs19: the pattern did not start; see $OUT/pattern.log" >&2; exit 1; }
else
    "${SSH[@]}" "$PATTERN_HOST" "mkdir -p ~/$P_DIR"
    "${SSH[@]}" "$PATTERN_HOST" "~/$P_BIN/lunalux-pattern --version; ~/$P_BIN/lunalux-pattern sync-test \
        --size 1920x1080 --rate 60 --dest $PATTERN_DEST --iface $P_IFACE --no-nmos --ptp --ptp-wait 2 \
        --duration $RUN_SECONDS --sdp-out ~/$P_DIR/pattern.sdp" > "$OUT/pattern.log" 2>&1 &
    PATTERN_SSH=$!
    for _ in $(seq 1 40); do
        "${SSH[@]}" "$PATTERN_HOST" "test -s ~/$P_DIR/pattern.sdp" && break
        sleep 0.5
    done
    scp -q "$PATTERN_HOST:$P_DIR/pattern.sdp" "$OUT/pattern.sdp" ||
        { echo "obs19: the pattern did not start; see $OUT/pattern.log" >&2; exit 1; }
fi

echo "=== OBS: the sync-test on the canvas and in the mix ==="
owner_config_save || exit 1
python3 - "$WS_CONFIG" <<'PY'
import json, sys
config = json.load(open(sys.argv[1]))
config.update(server_enabled=True, auth_required=False, server_port=4455)
json.dump(config, open(sys.argv[1], "w"), indent=2)
PY
# OBS-20: OBS's Low-latency audio buffering mode, in both of the files OBS
# keeps settings in (owner_config_save has them; restored on exit).
if [ -n "$LOW_LATENCY_AUDIO" ]; then
    for ini in "$OBS_DIR/user.ini" "$OBS_DIR/global.ini"; do
        python3 - "$ini" <<'PY'
import os, sys
path = sys.argv[1]
lines = open(path).read().splitlines() if os.path.exists(path) else []
out, in_audio, done = [], False, False
for line in lines:
    if line.startswith("["):
        if in_audio and not done:
            out.append("LowLatencyAudioBuffering=true")
            done = True
        in_audio = line.strip() == "[Audio]"
    if in_audio and line.startswith("LowLatencyAudioBuffering="):
        line, done = "LowLatencyAudioBuffering=true", True
    out.append(line)
if in_audio and not done:
    out.append("LowLatencyAudioBuffering=true")
    done = True
if not done:
    out += ["", "[Audio]", "LowLatencyAudioBuffering=true"]
open(path, "w").write("\n".join(out) + "\n")
PY
    done
fi
if [ -d "$INSTALLED" ]; then mv "$INSTALLED" "$PLUGIN_BACKUP"; fi
PLUGIN_SWAPPED=1
mkdir -p "$(dirname "$INSTALLED")" "$PROFILE_DIR" "$PLUGIN_CONFIG_DIR"
cp -R "$BRANCH_PLUGIN" "$INSTALLED"
printf '[General]\nName=%s\n\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\nFPSType=0\nFPSCommon=60\n\n[Audio]\nSampleRate=48000\nChannelSetup=Stereo\n' \
    "$NAME" > "$PROFILE_DIR/basic.ini"
python3 "$REPO/scripts/make_scene.py" --out "$SCENE_FILE" --collection "$NAME" \
    --size 1920x1080 --scene-name Program --sdp-file "$OUT/pattern.sdp" \
    --interface "$IFACE_SOURCE" --hear --source-name "Sync test" > /dev/null || exit 1

for margin in $MARGINS; do
    echo "=== margin $margin: OBS's output with its sound to $OBS_DEST ==="
    python3 - "$OUTPUT_CONFIG" "$OBS_DEST" "$IFACE" "$margin" "$OUT_CODEC" <<'PY'
import json, os, sys
path, destination, iface, margin, codec = sys.argv[1:6]
settings = {}
if os.path.exists(path):
    try:
        settings = json.load(open(path))
    except Exception:
        settings = {}
settings.update({"destination": destination, "interface": iface, "send": True,
                 "video": True, "codec": codec, "bpp": 4.0, "audio": True,
                 "audio_destination": "",
                 "audio_channels": 2, "audio_shape": "2110", "audio_margin": margin,
                 "large_packets": False,
                 "label": "LunaLux OBS-19"})
json.dump(settings, open(path, "w"), indent=4)
PY
    rm -f "$OBS_DIR/.sentinel/"run_* "$PROGRAM_SDP" 2>/dev/null
    env ${OBS_ENV[@]+"${OBS_ENV[@]}"} LUNALUX_CODEC_DIR="$CODEC_DIR" \
        /Applications/OBS.app/Contents/MacOS/OBS --collection "$NAME" --profile "$NAME" \
        --scene Program --disable-updater --disable-shutdown-check > "$OUT/obs-$margin.log" 2>&1 &
    OBS_PID=$!
    for _ in $(seq 1 80); do [ -s "$PROGRAM_SDP" ] && break; sleep 0.25; done
    [ -s "$PROGRAM_SDP" ] || { echo "obs19: the OBS output did not start; see $OUT/obs-$margin.log" >&2; exit 1; }
    cp "$PROGRAM_SDP" "$OUT/obs-output-$margin.sdp"
    # The source's sound waits up to 2 s for its measured alignment, the
    # drift loop primes in about one more: the far end starts after the
    # near end says it is going (R-50).
    sleep 5
    scp -q "$OUT/obs-output-$margin.sdp" "$READER_HOST:$R_DIR/" || exit 1
    # Held: lab-brat refuses multicast to a process whose session is gone.
    "${SSH[@]}" "$READER_HOST" "~/$R_DIR/probe live ~/$R_DIR/obs-output-$margin.sdp --iface $R_IFACE \
        --duration $SECONDS_EACH --interval 5 --sync-test --sync-out ~/$R_DIR/sync-$margin.jsonl" \
        > "$OUT/reader-$margin.log" 2>&1
    scp -q "$READER_HOST:$R_DIR/sync-$margin.jsonl" "$OUT/" 2>/dev/null
    kill "$OBS_PID" 2>/dev/null
    for _ in $(seq 1 30); do kill -0 "$OBS_PID" 2>/dev/null || break; sleep 0.5; done
    kill -9 "$OBS_PID" 2>/dev/null
    OBS_PID=""
    # OBS's own log file too: libobs's "adding N milliseconds of audio
    # buffering" is written there (OBS-19), not always to stdout.
    newest=$(ls -t "$OBS_DIR/logs/"*.txt 2>/dev/null | head -1)
    [ -n "$newest" ] && cp "$newest" "$OUT/obs-$margin-file.log"
done

echo "=== reading ==="
BUILD=$(grep -ho "\[lunalux\] loaded version .*" "$OUT"/obs-*.log | head -1 | sed 's/\[lunalux\] //')
python3 - "$OUT" "$MARGINS" "$STAMP" "$LABEL" "${OBS_ENV[*]:-}" "$PATTERN_HOST" "$READER_HOST" "$(hostname -s)" "${BUILD:-}" "$OUT_CODEC" "${LOW_LATENCY_AUDIO:-}" <<'PY' > "$OUT/README.md"
import json, os, re, sys
out, margins, stamp, label, env, pattern_host, reader_host, here, build, codec, lowlat = sys.argv[1:12]

def summary(margin):
    path = os.path.join(out, f"sync-{margin}.jsonl")
    if not os.path.exists(path):
        return None
    rows = [json.loads(line) for line in open(path) if line.strip()]
    return next((r for r in rows if r.get("kind") == "sync_summary"), None)

def cell(spread):
    if not spread:
        return "—"
    mark = "" if spread["within_one_frame"] else " **outside**"
    return (f"**{spread['median_ms']:+.1f}** ({spread['min_ms']:+.1f} to "
            f"{spread['max_ms']:+.1f}){mark}")

def obs_line(margin, pattern):
    text = ""
    for name in (f"obs-{margin}.log", f"obs-{margin}-file.log"):
        try:
            text += open(os.path.join(out, name), errors="replace").read()
        except OSError:
            pass
    found = re.findall(pattern, text)
    return found[-1] if found else ""

print(f"# OBS-19 — lip-sync through the OBS output ({stamp}){' — ' + label if label else ''}")
print()
print(f"`pattern sync-test` on {pattern_host} → OBS's LunaLux source on {here} → OBS's "
      f"LunaLux output ({'PyroWave at 4 bpp, decoded by the reader' if codec == 'pyrowave' else 'raw'}, 2 ch) "
      f"→ `probe live --sync-test` on {reader_host}. 1920x1080@60.")
if lowlat:
    print("OBS's Low-latency audio buffering mode: on for these runs.")
print("Positive: the sound is late. One frame is 16.7 ms.")
if env:
    print(f"\nOBS environment: `{env}`")
print()
print("| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |")
print("|---|---|---|---|---|---|")
for margin in margins.split():
    s = summary(margin)
    if not s:
        print(f"| {margin} | no reading | | | | |")
        continue
    print(f"| {margin} | {cell(s['by_rtp'])} | {cell(s['by_arrival'])} | {s['pairs']} | "
          f"{s['unpaired_flashes']}/{s['unpaired_beeps']} | {s['frames_missed']} |")
print()
print(f"Plugin: {build or '—'}")
print()
for margin in margins.split():
    print(f"- **{margin}**: {obs_line(margin, r'transmission ended: .*') or '—'}")
    for pattern in (r'Lip-sync: .*?(?= \[|$)', r'audio clock over the run: .*?(?= \[|$)',
                    r'sound: .*?(?= \[|$)', r"OBS's audio buffering: .*?(?= \[|$)",
                    r'take: .*?(?= \[|$)', r'adding \d+ milliseconds of audio buffering.*?(?= \(source|$)'):
        line = obs_line(margin, pattern)
        if line:
            print(f"  - {line}")
PY
cat "$OUT/README.md"
echo "=== written: $OUT ==="
