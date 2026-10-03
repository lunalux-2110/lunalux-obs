# OBS-20 — the runs (2026-10-02, evening)

Pattern on the-brain, OBS on prawnstar, wall or reader on lab-brat,
1920x1080@60. `lat-02-*` is `scripts/lat02-budget.sh` (no sound on its
output); `obs-19-*` is `scripts/obs19-output-sync.sh`; `obs-15-*` is
`scripts/obs15-acceptance.sh`. Every run took the gate locks and waited for a
quiet machine (no build, no test binary, Spotlight settled). Stages 5 and 6
are OBS's own budget lines, in frames of 16.67 ms; "skips" is the sender's
`slots skipped` over its frames.

## The live take's room — `lat02-budget.sh`

**First sweep, invalid** (engine `b01d63e`, grid from the latest of 8 watched
frames). A late start-up frame put the grid on OBS's own cadence, so frames
landed at slot boundaries and every crossing cost a slot; the room hardly
mattered. Kept for the record, not the figures.

| run | out | room | wall | skips / frames | 5 | 6 |
|---|---|---|---|---|---|---|
| `184313-raw-raw` | raw | 3 | ? 4 4 | 15 / 2503 | 0.44 | 0.05 |
| `184430-raw-raw` | raw | 5 | 4 4 3 | 19 / 2477 | 0.70 | 0.05 |
| `184543-raw-raw` | raw | 8 | 2 4 3 | 15 / 2480 | 0.36 | 0.06 |
| `185849-raw-raw` | raw | 12 | 4 3 3 | 34 / 2477 | 0.45 | 0.16 |
| `190002-raw-raw` | raw | 16 | 4 3 3 | 12 / 2481 | 0.85 | 0.05 |
| `184656-raw-pyrowave` | PyroWave | 3 | 5 5 ? | 22 / 2479 | 0.80 | 0.50 |
| `184815-raw-pyrowave` | PyroWave | 5 | 4 3 4 | 222 / 2478 | 0.63 | 0.59 |
| `184953-raw-pyrowave` | PyroWave | 8 | 3 3 4 | 50 / 2464 | 0.82 | 0.36 |
| `190116-raw-pyrowave` | PyroWave | 12 | 1 3 3 | 121 / 2477 | 0.27 | 0.55 |
| `190235-raw-pyrowave` | PyroWave | 16 | 4 4 4 | 12 / 2480 | 0.49 | 0.48 |

**Traced** (`LUNALUX_LIVE_TRACE`, a temporary engine trace, not committed):
`190454` (the cause, above), `190821` (median start: frames land 7 ms before
their slot), `191150` (gradual edges, passes counted at the next frame).

**Corrected sweep** (engine `2080b51`):

| run | out | take / room | wall | skips / frames | per 1,000 | 5 | 6 | 5+6 |
|---|---|---|---|---|---|---|---|---|
| `191504-raw-raw` | raw | live 3 | 2 2 2 | 134 / 2482 | 54 | 0.82 | 0.05 | 0.87 |
| `191618-raw-raw` | raw | live 5 | 3 3 3 | 6 / 2479 | 2.4 | 0.48 | 0.04 | 0.52 |
| `191732-raw-raw` | raw | live 8 | 4 2 5 | 5 / 2479 | 2.0 | 0.75 | 0.04 | 0.79 |
| `191844-raw-raw` | raw | live 12 | 2 4 3 | 9 / 2476 | 3.6 | 0.77 | 0.04 | 0.81 |
| `191957-raw-raw` | raw | **queued** | 6 3 4 | 4 / 2479 | 1.6 | 0.25 | 1.00 | 1.25 |
| `192110-raw-pyrowave` | PyroWave | live 3 | 5 3 5 | 4 / 2475 | 1.6 | 0.44 | 0.42 | 0.86 |
| `192231-raw-pyrowave` | PyroWave | live 5 | 4 4 3 | 15 / 2479 | 6.1 | 0.65 | 0.29 | 0.94 |
| `192352-raw-pyrowave` | PyroWave | live 8 | 3 6 5 | 6 / 2477 | 2.4 | 0.78 | 0.50 | 1.28 |
| `192513-raw-pyrowave` | PyroWave | live 12 | 5 2 3 | 303 / 2475 | 122 | 0.33 | 0.51 | 0.84 |
| `192633-raw-pyrowave` | PyroWave | **queued** | 4 3 5 | 2 / 2477 | 0.8 | 0.16 | 1.00 | 1.16 |

Room 3 left OBS's late frames past the deadline (raw); room 12 put the coded
grid past a whole period (now capped at a period less 2 ms).

**At the chosen room, 6 ms** (engine `64510ae`):

| run | out | wall | skips / frames | per 1,000 | 5 | 6 | 5+6 |
|---|---|---|---|---|---|---|---|
| `192951-raw-raw` | raw | 2 2 2 | 40 / 2480 | 16 | 0.34 | 0.05 | **0.39** |
| `193223-raw-raw` | raw | 4 4 4 | 4 / 2477 | 1.6 | 0.60 | 0.04 | **0.64** |
| `193104-raw-pyrowave` | PyroWave | 5 3 5 | 3 / 2474 | 1.2 | 0.55 | 0.51 | **1.06** |
| `193338-raw-pyrowave` | PyroWave | 6 4 4 | 5 / 2475 | 2.0 | 0.82 | 0.26 | **1.08** |

`192951` had a 235 ms stall on OBS's own canvas → output stage (Latency 3's
worst 14.1 frames) in the run; the other three had none over 4.6.

## Lip-sync and the picture's wait — `obs19-output-sync.sh` (engine `64510ae`)

| run | out | sound | Low | Normal | High |
|---|---|---|---|---|---|
| `193457` | raw | **from the mix** | +7.2 / +9.0 ms, waits **0.0** | +0.5 / +2.2, waits **2.6** | +4.0 / +5.3, waits **7.0** |
| `194628` | raw | raw output (`LUNALUX_OBS_AUDIO_FROM_RAW=1`) | −5.4 / −3.9, waits 1.8 | +4.3 / +5.6, waits 3.5 | −5.3 / +1.4, waits 7.6 (OBS stalled: 609 skips) |
| `194849-pyrowave` | PyroWave | **from the mix** | +4.3 / +5.6, waits **0.0** | +5.0 / +2.9, waits **1.8** | +0.3 / +0.7, waits **7.5** |
| `195113-pyrowave` | PyroWave | raw output | +7.6 / +8.6, waits 1.9 | −2.7 / −1.3, waits 3.8 | disturbed: OBS's picture 3.2 s old |
| `195338-lowlatency` | raw | from the mix, Low-latency audio buffering on | +5.8 / +7.4, waits 1.8 | +2.7 / +0.6, waits 3.5 | −1.8 / +1.8, waits 7.9 |

Medians by RTP timestamp / by arrival; positive is sound late. **How old
OBS's sound is when the output gets it**: 2.7–3.5 ms from the mix, 24.1–24.8 ms
through the raw output, 25.0–25.2 ms from the mix with Low-latency audio
buffering on (it fixes ~21 ms of buffering at start; libobs, left to grow it,
added none in these runs). Pairs past a frame: 1 of 30 at raw Low (`193457`),
2 of 30 at PyroWave Normal (`194849`); none elsewhere in the two "from the mix"
runs. PyroWave is read off the decoded picture (`probe live --sync-test` on a
compressed description, new in this brief).

## Acceptances, branch plugin

- `obs-15-acceptance-20261002-195727` — **Low**: ALL PASS. The 300 ms stall
  (OBS waited 317 ms between blocks) cost 275 ms of silence in 14 counted
  gaps; 0 lost, 0 refused; the tone unbroken in the capture where it could
  see.
- `obs-15-acceptance-20261002-195818` — Low with Low-latency audio buffering:
  ALL PASS, but the tone broke twice in the capture (it did not without it).
- `obs09-acceptance.sh`, `output-acceptance.sh` (14 criteria), `n08-acceptance.sh`:
  PASS (artifacts in `build/`, not kept).
