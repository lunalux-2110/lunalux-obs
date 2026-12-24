# OBS-19 — lip-sync through the OBS output (20261001-211400) — diag: both ends inside OBS

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+45.6** (-329.4 to +218.0) **outside** | **+48.1** (-328.1 to +219.7) **outside** | 3 | 1/16 | 0 |

Plugin: loaded version v0.3.1-37-g7766445-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 1282, submitted 1282, sent 1203 | dropped no-buffer 0, queue-full 79, slots skipped 383 | packets 5208917, late 339940 (worst 10997021 ns), blocked 14546
  - Lip-sync: OBS's sound reached this output 26.6 ms after OBS made it and waited 53.6 ms more to leave; its picture 2703.0 ms, then 15.7 ms in the sender. The sound left -2638.4 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -863.62 ppm against the media clock (measured over 4 s); the resampler corrects +197.43 ppm; low-water 17.3 ms, lowest 0.0 ms; OBS's longest wait between blocks 100.8 ms; gaps 10 (6396 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-211400/`.*
