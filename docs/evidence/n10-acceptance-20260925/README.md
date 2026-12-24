# N-10 acceptance — 2026-09-25, prawnstar, OBS 32.2.2, loopback

`scripts/n10-acceptance.sh`, 21 checks, **passed**.

- `both.sdp` is what `lunalux-pattern sync-test --channels 16 --ptime-us 125`
  wrote. `video.sdp` and `audio.sdp` are it split in two, the way a converter
  publishes `SDI 1` and `SDI 1/Audio`.
- Each was routed over IS-05 to its own receiver on the source:
  `Camera N10` (video) and `Camera N10/Audio` (IS-04 format audio,
  `audio/L24`, `audio/L16`).
- `sync.txt`: OBS's own recording, beeps against flashes.
  **12 beeps, median +1.0 ms, worst 1.0 ms.** Bound: one frame (16.7 ms)
  median, two worst. OBS-09 measured −3.4 ms through one pasted description.
- `obs-lunalux.log`: every line the plugin logged. The sound started
  "aligned to the picture by measurement" all three times it opened.
  Nothing was lost or filled.
- `run.log`: the whole run, including the Bench restart (N-07), the OBS
  restart (N-08) and the deletion.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/n10-acceptance-20260925/`.*
