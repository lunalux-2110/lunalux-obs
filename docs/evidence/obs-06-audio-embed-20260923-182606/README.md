# OBS-06 machine half: the sound on the wire, and the resolution change

**prawnstar, OBS Studio 32.2.2, 2026-09-23 18:26, en5 → grandmaster
`7C-2E-0D-FF-FE-1B-A4-74` on domain 127. All steps PASS.** Produced by
`scripts/obs06-acceptance.sh`. `run.txt` is the transcript.

Unlike OBS-05's run, this one checks what is **in** the audio essence,
from a capture on lo0. The scene plays a test tone: 500 Hz left, 1 kHz
right.

| Step | File | Result |
|---|---|---|
| A | `A-embed.sdp`, `A-wire.txt` | SDI embed: `L24/48000/16`, `ptime:0.125`, `ts-refclk:ptp`. Captured: the 500 Hz tone on wire 1, 1 kHz on wire 2, both at −6 dBFS. Wires 3–16 are exact silence. |
| B | `B-every-pair.sdp`, `B-wire.txt` | Every pair: 500 Hz on every odd wire channel, 1 kHz on every even one. |
| C | `run.txt` | At 30 fps the log names the converter's refusal and says to use 60. At 60 it stays quiet. |
| D | `D-after-res-change.sdp`, `obs-lunalux.log` | 720p30 → 1080p60 through obs-websocket (stop, change, start): 20,000 video packets in 3 s, no "Bad scale conversion type", and 1275 frames from OBS by the stop. |
| E | `E-wire-muted.txt`, `obs-lunalux.log` | Muting the only source: the wire goes silent, the log says "digital silence" after 10 s, and says "sound again" when unmuted. |

**About the capture gaps in `A-wire.txt` and `B-wire.txt`.** tcpdump on
lo0 misses about 40% of the audio packets while the video shares the
interface. Every gap is a *sequence-number* gap, and there are zero
timestamp jumps with a continuous sequence. So the capture missed them;
the sender did not skip. The 2026-09-23 capture on en5 shows 8000
packets/s with no gaps. The tone check places each sample at its own RTP
timestamp, so gaps cost precision, not correctness.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-06-audio-embed-20260923-182606/`.*
