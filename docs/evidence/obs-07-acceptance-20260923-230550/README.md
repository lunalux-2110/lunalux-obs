# OBS-07 — OBS's audio held to the media clock, through a real OBS

**prawnstar (Apple M2), OBS Studio 32.2.2, 1080p60, SDI embed carve
(L24/48000/16, 125 µs), `ts-refclk:ptp` locked to the house grandmaster
(7C-2E-0D-FF-FE-1B-A4-74, domain 127).** `scripts/obs07-acceptance.sh`
with `LUNALUX_OBS_AUDIO_TRACE=1`, 2026-09-23 23:05. All PASS.

Three runs of 42 s of media each, to 127.0.0.1:

| run | | tone on wire 1-2 | dropped / gaps / lost | the loop's estimate at the end |
|---|---|---|---|---|
| A | OBS made +77 ppm fast | 175,844 triples, **0 breaks** | 0 / 0 / 0 | +52.2 ppm (taking it up) |
| B | OBS made −77 ppm slow | 170,588 triples, **0 breaks** | 0 / 0 / 0 | −52.8 ppm (taking it up) |
| C | the real clocks | 178,876 triples, **0 breaks** | 0 / 0 / 0 | −15.4 ppm (see below) |

The tone check tests every run of three consecutive samples on the RTP
timeline against a sine's recurrence; a dropped block, a gap, or one
dropped sample all break it, and a resampler steering by a few hundred
ppm does not (worst residual here 8.4e-5 of the tone; the threshold is
2e-3). tcpdump on lo0 beside a 1080p60 flow keeps only about half the
audio packets, so each capture checks about half its samples.

## Files

| File | What it shows |
|---|---|
| `X.sdp` | What each run sent. |
| `X-continuity.txt` | The capture's check, 10 s from 22 s into the run. |
| `X-lunalux.log` | Every `[lunalux]` line, including one `audio trace` line per second of the loop: the level's mean against its target, the low-water mark, the integral, the correction applied. |
| `figures.txt` | The whole-run line's figures, one row per run. |

## What 42 s can and cannot show

The integral starts 20 s after priming (the level is settled onto its
target first) and takes up a drift over a minute or two, by design: a
faster loop rang on this machine (±400 ppm on an 11 s cycle — see
`audio-drift.h`). So at 42 s the loop is on its way to ±77, not there,
and the 20 s figures are rough — the sender pulls a video frame of audio
at a time, and the level seen through that staircase is good to tens of
ppm over 20 s. Precise figures, and the correction matching the measured
drift, are the simulation's (`tests/test_audio_drift.c`, within a ppm)
and the owner's long run (`scripts/obs07-soak.sh`).

Run C shows an **event**: 12 s in, still settling, the level dropped
8 ms in about a second (lowest 7.7 ms) — no gap, no sound lost, and the
proportional term brought it back by 18 s. The loop's estimate in C
(−15 ppm) is the tail of that recovery being integrated after 20 s; the
real clocks here differ by about 1 ppm (the PTP service's reading,
−0.3 → 0.0 ppm, is in `figures.txt`). A run this short cannot tell the
two apart; minutes can.

OBS kept the output waiting up to 33–38 ms between its 21.3 ms blocks in
every run: OBS is routinely 12–17 ms late on this machine at 1080p60,
which is what the 20 ms margin is for.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-07-acceptance-20260923-230550/`.*
