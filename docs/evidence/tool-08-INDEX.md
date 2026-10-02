# TOOL-08 — OBS's stages in a run log, beside a wall's

`scripts/tool08-run-log.sh` on prawnstar, 2026-10-02, everything over lo0:
`pattern latency` → an OBS source → the OBS output → a headless wall, with
the logging switch on in a scratch settings file. Each folder holds OBS's
run log and the wall's under `results/logs/`, as Bench's Timing page lists
them, and OBS's own end-of-run budget in `obs.log`.

| folder | raster, out | what it shows |
|---|---|---|
| `tool-08-20261002-045421-pyrowave` | 1280x720@30, PyroWave | **The clean run.** Every record agrees with OBS's budget for the same run: receive 36.4 ms (1.09 frames), output 38.7 (1.17), handover 0.34 (0.01), queue 12.8 (0.37), slot 33.3 (0.98), encode 1.8 (0.06). |
| `tool-08-20261002-044907-pyrowave` | 1920x1080@60, PyroWave | **A Mac that fell behind, second by second.** Load ~14 (`mediaanalysisd` at 104 %, the owner's Bench pattern at 72 %). `output` (canvas → output) climbs from 30 ms to 5.9 s over the run; OBS's budget says the same (up to 302 frames, 602 canvas frames drawn twice, 264 slots skipped). |
| `tool-08-20261002-045048-raw` | 1920x1080@60, raw | The same, worse: two raw 1080p60 streams through lo0 into a BPF wall beside OBS. `output` reaches 9.9 s. |

The engine's `fixtures/validation/tool08-20261002/` has the clean run's two
logs drawn by a real Bench's Timing page, by the clock.
