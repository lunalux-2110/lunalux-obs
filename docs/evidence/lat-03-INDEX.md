# LAT-03 — the runs (2026-10-02)

Pattern on the-brain, OBS on prawnstar, wall (or reader) on lab-brat,
1920x1080@60. `lat-02-*` folders are `scripts/lat02-budget.sh`; `obs-19-*`
are `scripts/obs19-output-sync.sh`; `obs-15-*` is `scripts/obs15-acceptance.sh`.
"Queued" is this branch's plugin with `LUNALUX_OBS_TAKE=queued`; "live" is
its default. Stages 5 and 6 are OBS's own budget lines (frames of 16.67 ms).

prawnstar was shared all morning: other sessions' gates and test runs, P-09
measuring on it (under the gate lock), the owner's Bench pattern (1080p60
on en5), and Spotlight (`mds_stores`, `mediaanalysisd`, up to a core each).
A run is trusted when OBS's own pipeline did not stall (Latency 3's worst
under ~10 frames) and the sender skipped no more than its take explains.

## lat02-budget.sh — stages 5 + 6

| run | out | take | engine | wall | 5 | 6 | 5+6 | skipped / late pkts | trust it? |
|---|---|---|---|---|---|---|---|---|---|
| `050708-raw-raw` | raw | queued | `1b03b3f` | 3 5 524 | 0.24 | 0.80 | — | 1039 / 2.2 M | no: OBS stalled (Latency 3 worst 470 frames); a stray test binary ran beside it |
| `051116-raw-raw` | raw | queued | `1b03b3f` | 17 189 816 | | | — | 1239 / 1.6 M | no: OBS stalled (844 frames); Spotlight |
| `051636-raw-raw` | raw | live | `1b03b3f` | 2 328 686 | | | — | 1264 / 1.2 M | no: OBS stalled (708) |
| `051901-raw-pyrowave` | PyroWave | queued | `1b03b3f` | 4 32 262 | | | — | 159 / 52 | no: OBS stalled (329) |
| `052737-raw-pyrowave` | PyroWave | live | `1b03b3f` | **5 2 3** | 0.43 | 0.35 | **0.78** | 45 / 380 | yes (grid from the first frame) |
| `053023-raw-raw` | raw | queued | `1b03b3f` | **2 4 4** | 0.60 | 1.00 | **1.60** | 3 / 589 k | yes |
| `053137-raw-raw` | raw | live | `1b03b3f` | 3 5 5 | 0.54 | 0.30 | 0.84 | 642 / 5.9 M | no: 74 % late, cause not found (the next live run was clean) |
| `053906-raw-pyrowave` | PyroWave | queued | `1b03b3f` | **7 5 5** | 0.30 | 0.99 | **1.29** | 0 / 0 | yes |
| `054814-raw-raw` | raw | queued | `05bdeb4` | **4 4 4** | 0.64 | 1.00 | **1.64** | 1 / 0 | yes |
| `054926-raw-raw` | raw | live | `05bdeb4` | **2 2 3** | 0.86 | 0.13 | **0.99** | 46 / 0 | yes (grid from the first frame: sent a slot later) |
| `055038-raw-raw` | raw | queued | `05bdeb4` | **5 7 6** | 0.49 | 1.00 | **1.49** | 2 / 503 k | yes |
| `055152-raw-raw` | raw | live | `05bdeb4` | 9 362 978 | | | — | 1430 / 2.9 M | no: OBS stalled (594) |
| `055712-raw-raw` | raw | live | `75a571a` | **4 3 4** | 0.56 | 0.05 | **0.61** | 27 / 6 | yes (watched start) |
| `055825-raw-raw` | raw | queued | `75a571a` | **6 6 4** | 0.08 | 0.90 | **0.98** | 1 / 0 | yes |
| `055937-raw-raw` | raw | live | `75a571a` | 4 5 80 | | | — | 578 / 2.4 M | no: OBS stalled (208) |
| `060057-raw-pyrowave` | PyroWave | live | `75a571a` | 87 9 3 | | | — | 173 / 750 | no: OBS stalled (99) |
| `060533-raw-pyrowave` | PyroWave | live | `75a571a` | **2 3 10** | 0.43 | 0.44 | **0.87** | 48 / 348 | yes |
| `060651-raw-pyrowave` | PyroWave | queued | `75a571a` | **4 4 5** | 0.31 | 1.00 | **1.31** | 1 / 0 | yes |
| `060812-raw-pyrowave` | PyroWave | live | `75a571a` | **5 4 4** | 0.51 | 0.51 | **1.02** | 57 / 188 | yes |

Every PyroWave run: 0 or 1 slots deferred (MV-25).

## obs19-output-sync.sh — lip-sync, and the picture's wait

| run | build | Low | Normal | High |
|---|---|---|---|---|
| `054252` | **main** (plugin `29b5f09`, engine `bb03f15`) | −14.8 / −12.5 ms, waits 2.8 frames | −14.3 / +0.1, waits 5.0 | −8.9 / +0.7, waits 9.4 |
| `054024` | branch, engine `1b03b3f` | −10.9 / −9.1, waits 2.8 | +72.8 / +79.0, waits 1.1 (OBS's picture 685 ms old) | −3.9 / −0.1, waits 8.5 |
| `060218` | branch, engine `75a571a` (sound half a burst ahead) | −6.3 / −3.0, waits 1.5 | −13.2 / −5.8, waits 3.5 | +8.2 / +1.6, waits 7.4 |
| `062714` | **branch, final engine `cda9c2d`** | **+13.2 / +14.5, waits 1.8** | **−2.2 / −0.5, waits 4.4** | **+4.3 / +6.0, waits 7.9** |

Medians by RTP timestamp / by arrival; positive is sound late. **`062714`
is the clean one**: prawnstar had quietened, every pair of 30 at each
margin within a frame both ways, 0–4 packets late. Every earlier run of the
morning, main's included, had most of its packets late and pairs out
past a frame (yesterday's quiet `obs-19-20261001-220129`: 1,600–3,900 late
of 9.3 M): read the medians and the waits, not the ranges. The main run's
folder is copied here from a throwaway checkout of main.

## obs15-acceptance.sh

`054512` (engine `1b03b3f`) and `060933` (engine `75a571a`): ALL PASS —
the engine refused nothing, nothing lost to the drift loop, the tone
unbroken across the stall in `060933`'s capture.
