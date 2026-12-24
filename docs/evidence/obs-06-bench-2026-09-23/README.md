# OBS-06 — what the 2026-09-23 bench's OBS actually sent

**prawnstar, OBS Studio 32.2.2, the plugin as merged by OBS-05.** Read back
from the OBS logs and a passive capture after the bench pass. Nothing
here was re-run.

The bench recorded "OBS audio still 2ch/1 ms: the SDI embed shape is not
applied" and "no audio on any SDI channel". The logs and the wire say
something different.

| File | What it shows |
|---|---|
| `obs-log-morning.txt` | 08:41–08:58. Every start in this OBS sends `L24/48000/2` at `ptime:1`. The embed carve was **not selected** yet. After the 720p30 → 1080p60 change: `video_input_init: Bad scale conversion type`, then `frames from OBS 0`, and a stop/start does not clear it. |
| `obs-log-afternoon.txt` | 08:58 relaunch: auto-starts at 2ch/1 ms, as saved. **09:00:41: the owner's stop/start sends `L24/48000/16`, `a=ptime:0.125`, `ts-refclk:ptp=…7C-2E-0D-FF-FE-1B-A4-74:127`** and holds it until 18:18. So the carve *did* take. The "2ch/1 ms" readings came from the earlier starts. |
| `wire-capture-18h05.txt` | 2 s of that same transmission, captured passively on en5 at 18:05. 16 ch, 288-byte payloads, timestamp step 6, 8000 packets/s, no gaps: exactly the converter's shape. **Every sample on all sixteen channels is zero.** |
| `bench-obs-scene-sources.txt` | Why it was zero. That OBS was running `LunaLuxOutputAcceptance`, a collection an acceptance script had deleted. OBS 32 had rebuilt it empty from `user.ini`, which the scripts never restored. It contains a macOS Screen Capture (audible only while the Mac plays something), and has **no desktop-audio or mic device**. |

Whether anything was playing during the bench listen cannot be known
after the fact. That ambiguity is the finding: nothing in the output said
"you are sending silence". OBS-06 makes it say so, and makes the ears
check bring its own tone.

The afternoon log's final summary also records a **clock-domain drift**:

```
audio ended: sample frames from OBS 1606039552, dropped 123904, silence 131760
             | buffer peak 4800 frames (100.0 ms)
```

Over ~9.3 h, OBS (on this Mac's clock) produced sound about 77 ppm faster
than the wire took it (the PTP grandmaster is a free-running converter,
class 248). The buffer pinned at 100 ms and whole blocks were dropped:
a ~21 ms gap every few minutes. This is not a silence cause. It is a
follow-up (asynchronous resampling or drift trimming at the push), noted
in OBS-06's SESSION-NOTES.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-06-bench-2026-09-23/`.*
