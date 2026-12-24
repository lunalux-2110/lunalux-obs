# OBS-09 — the source hears audio, in OBS's own recording (2026-09-24)

prawnstar, OBS 32.2.2, loopback. `scripts/obs09-acceptance.sh`, one OBS
launch under the 45 s cap. The stream is `lunalux-pattern` at 1280x720@60
with its audio in the converter's native shape: 16 channels, L24, 125 µs.

| check | result |
|---|---|
| OBS's mixer shows the source | peak 0.500, **−6.0 dBFS** — the pattern's own amplitude |
| audio started on a measured alignment | yes, both sessions (engine skew 0.07 / 0.28 ms) |
| lost / filled on loopback | 0 / 0 |
| tone in OBS's recording, 7 s judged | **unbroken**: no gap, no splice (worst waveform step 0.0086 against a 0.051 limit) |
| beep against flash in OBS's recording | **all 12 at −3.4 ms** (sound early) |

`run.log` is the passing run. `earlier-run-sync.txt` is the run before it
(same code, different bound): median **−8.9 ms**, with 4 of 12 beeps at
**−25.5 ms** — one frame further, where OBS's render tick showed the flash
frame a tick late. The two runs differ because the residual depends on
where the stream's frames land against OBS's render tick; the bound the
script now holds (median within one frame, worst within two) is written
beside it with the reason.

Both are inside EBU R37's broadcast tolerance (sound at most 40 ms early)
and ITU-R BT.1359's detectability (45 ms early).

The recordings themselves (QuickTime, x264 + 24-bit PCM) are not kept here;
they are rebuilt by the script in `build/obs09-acceptance/recordings/`.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-09-acceptance-20260924/`.*
