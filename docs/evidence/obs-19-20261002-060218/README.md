# OBS-19 — lip-sync through the OBS output (20261002-060218) — LAT-03 after (watched start)

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **-6.3** (-83.5 to +3.8) **outside** | **-3.0** (-73.7 to +23.3) **outside** | 28 | 2/0 | 0 |
| normal | **-13.2** (-20.3 to +4.0) **outside** | **-5.8** (-8.7 to +16.1) | 17 | 13/0 | 0 |
| high | **+8.2** (-337.3 to +161.5) **outside** | **+1.6** (-328.5 to +166.9) **outside** | 29 | 0/1 | 0 |

Plugin: loaded version v0.3.1-45-ge45261f, built for OBS 32.2.2, engine v0.3.1-365-g75a571a (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2196, submitted 2194, sent 1830 | dropped no-buffer 0, queue-full 356, slots skipped 363 | packets 7941542, late 4264451 (worst 66952203 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.5 ms after OBS made it and waited 46.1 ms more to leave; its picture 37.6 ms, then 14.6 ms in the sender. The picture waited 1.5 frames for its sound (changed 3 times, 2 frames dropped doing it), so the sound left -5.9 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -70.05 ppm against the media clock (measured over 14 s); the resampler corrects -29.68 ppm; low-water 20.5 ms, lowest 0.0 ms; OBS's longest wait between blocks 75.0 ms; gaps 3 (1484 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2174, submitted 2170, sent 1416 | dropped no-buffer 0, queue-full 746, slots skipped 754 | packets 6153349, late 6003803 (worst 62959590 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.5 ms after OBS made it and waited 87.2 ms more to leave; its picture 42.6 ms, then 16.8 ms in the sender. The picture waited 3.5 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left -5.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +44.57 ppm against the media clock (measured over 13 s); the resampler corrects +36.76 ppm; low-water 61.4 ms, lowest 53.2 ms; OBS's longest wait between blocks 38.9 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2159, submitted 2141, sent 1467 | dropped no-buffer 0, queue-full 666, slots skipped 687 | packets 6371917, late 6117837 (worst 70109642 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.6 ms after OBS made it and waited 177.5 ms more to leave; its picture 64.7 ms, then 16.2 ms in the sender. The picture waited 7.4 frames for its sound (changed 3 times, 9 frames dropped doing it), so the sound left -0.9 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -32.88 ppm against the media clock (measured over 13 s); the resampler corrects -215.72 ppm; low-water 153.5 ms, lowest 96.8 ms; OBS's longest wait between blocks 80.0 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-060218/`.*
