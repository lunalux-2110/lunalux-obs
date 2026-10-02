# shellcheck shell=bash
# OBS-20: turn on OBS's Settings → Advanced → Low-latency audio buffering
# mode for a run. Call after `owner_config_save` (scripts/lib/owner-obs-config.sh),
# which saves both files written here and puts them back on exit.
#
#   obs_low_latency_audio_on "$OBS_DIR"
#
# With it on, libobs fixes its audio buffering at its ceiling when audio
# starts and never grows it; with it off, libobs adds buffering whenever a
# source is late, and never takes it away. Written into the [Audio] section
# of both user.ini and global.ini: the output's log says which libobs read
# ("OBS's audio buffering: fixed at N ms").
obs_low_latency_audio_on() {
    local ini
    for ini in "$1/user.ini" "$1/global.ini"; do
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
}
