# LAT-02 — the runs (2026-10-01)

Every run: `scripts/lat02-budget.sh`, pattern on the-brain, OBS on
prawnstar, wall on lab-brat, 1920x1080@60. "Wall" is how many frames the OBS
tile was behind the pattern's own tile, read off LAT-01's strip three times,
12 s apart. Each folder's README has OBS's own budget for the same frames.

| run | what | wall | trust it? |
|---|---|---|---|
| `173510-raw-raw` | first light | 8 8 10 | stages yes, wall by the fixed reader (the README's −138k is the old reader taking the "OBS" label for a strip); the pattern skipped ~20 slots/s |
| `173900-raw-raw` | repeat | 7 11 11 | no: the pattern skipped 423 slots (no `--ptp`) |
| `174111-raw-raw` | pattern on PTP | 439 869 1450 | no: another session's build beside OBS; OBS skipped 96 % of its output frames |
| `174302-raw-raw` | **before** | **9 7 8** | yes |
| `174828-pyrowave-raw` | **before** | **13 12 10** | yes |
| `174941-raw-pyrowave` | **before** | **11 12 11** | yes |
| `175139-raw-raw` | **after** | **4 5 5** | yes |
| `175251-pyrowave-raw` | **after** | **6 7 6** | yes |
| `175403-raw-pyrowave` | **after** | **6 5 3** | yes |
| `175615-raw-pyrowave` | after, engine-default queue (3) | 5 5 6 | yes |
| `175731-raw-pyrowave` | after, libobs buffering back | 5 7 6 | yes |
| `175848-raw-pyrowave` | after, picture pulled in `video_tick` | 6 5 7 | yes |

"Before" is this branch's instrumented plugin with the three cuts not yet
made (commit `43a0f02`); "after" is `30b81a4`. Each run's `machine.txt`
says what else prawnstar was doing: the owner's Bench pattern (1080p60 on
en5) and VideoToolbox/avconferenced ran through all of them.
