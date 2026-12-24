# OBS-19 — lip-sync through the OBS output (20261001-214602) — after: robust hold

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **-2.2** (-18.4 to -0.7) **outside** | **-0.4** (-16.4 to +0.2) | 29 | 1/0 | 0 |
| normal | **+0.4** (-1.2 to +2.1) | **+2.4** (+1.6 to +2.9) | 9 | 1/7 | 0 |
| high | — | — | 0 | 0/21 | 0 |

Plugin: loaded version v0.3.1-39-gc71f039-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef-dirty (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2168, submitted 2165, sent 2163 | dropped no-buffer 0, queue-full 2, slots skipped 6 | packets 9380396, late 2172 (worst 3997922 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.1 ms after OBS made it and waited 70.8 ms more to leave; its picture 26.2 ms, then 25.5 ms in the sender. The picture waited 2.8 frames for its sound (changed 2 times, 0 frames dropped doing it), so the sound left -1.8 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +3.56 ppm against the media clock (measured over 14 s); the resampler corrects +10.39 ppm; low-water 21.1 ms, lowest 5.5 ms; OBS's longest wait between blocks 55.1 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 1210, submitted 1205, sent 1137 | dropped no-buffer 0, queue-full 68, slots skipped 1088 | packets 4775561, late 810924 (worst 189316203 ns), blocked 173499
  - Lip-sync: OBS's sound reached this output 216.6 ms after OBS made it and waited 76.7 ms more to leave; its picture 2368.7 ms, then 21.1 ms in the sender. The picture waited 3.6 frames for its sound (changed 2 times, 5 frames dropped doing it), so the sound left -2156.1 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -0.00 ppm against the media clock (measured over 14 s); the resampler corrects +96902.33 ppm; low-water 0.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 1209.6 ms; gaps 387 (663356 frames), lost 0; events set aside 13 (43472 frames)
- **high**: transmission ended: frames from OBS 865, submitted 865, sent 795 | dropped no-buffer 0, queue-full 70, slots skipped 1518 | packets 3456332, late 2717416 (worst 72161892 ns), blocked 16763
  - Lip-sync: OBS's sound reached this output 107.6 ms after OBS made it and waited 236.2 ms more to leave; its picture 17591.7 ms, then 12.0 ms in the sender. The picture waited 0.0 frames for its sound (changed 0 times, 0 frames dropped doing it), so the sound left -17259.9 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +816.30 ppm against the media clock (measured over 16 s); the resampler corrects +2857.31 ppm; low-water 181.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 354.1 ms; gaps 9 (19560 frames), lost 0; events set aside 2 (800 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-214602/`.*
