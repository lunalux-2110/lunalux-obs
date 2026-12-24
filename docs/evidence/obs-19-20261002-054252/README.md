# OBS-19 — lip-sync through the OBS output (20261002-054252) — LAT-03 before: main

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **-14.8** (-38.5 to +18.6) **outside** | **-12.5** (-33.8 to +19.5) **outside** | 30 | 0/0 | 0 |
| normal | **-14.3** (-39.9 to +17.7) **outside** | **+0.1** (-27.0 to +25.6) **outside** | 15 | 15/0 | 0 |
| high | **-8.9** (-34.0 to -3.9) **outside** | **+0.7** (-25.8 to +6.8) **outside** | 26 | 4/0 | 0 |

Plugin: loaded version v0.3.1-43-g29b5f09, built for OBS 32.2.2, engine v0.3.1-361-gbb03f15 (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2173, submitted 2170, sent 2039 | dropped no-buffer 0, queue-full 130, slots skipped 134 | packets 8836550, late 4035964 (worst 49392701 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.1 ms after OBS made it and waited 72.9 ms more to leave; its picture 30.1 ms, then 19.5 ms in the sender. The picture waited 2.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +1.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +200.70 ppm against the media clock (measured over 14 s); the resampler corrects +1185.75 ppm; low-water 22.4 ms, lowest 5.8 ms; OBS's longest wait between blocks 54.6 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2157, submitted 2151, sent 1446 | dropped no-buffer 0, queue-full 705, slots skipped 711 | packets 6282788, late 6109599 (worst 63429166 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.4 ms after OBS made it and waited 110.6 ms more to leave; its picture 39.2 ms, then 16.5 ms in the sender. The picture waited 5.0 frames for its sound (changed 2 times, 1 frames dropped doing it), so the sound left -2.5 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +82.57 ppm against the media clock (measured over 13 s); the resampler corrects +39.96 ppm; low-water 73.0 ms, lowest 60.7 ms; OBS's longest wait between blocks 57.1 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2154, submitted 2144, sent 1477 | dropped no-buffer 0, queue-full 667, slots skipped 677 | packets 6416664, late 6203002 (worst 63114223 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.2 ms after OBS made it and waited 188.7 ms more to leave; its picture 36.8 ms, then 16.4 ms in the sender. The picture waited 9.4 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +3.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -94.98 ppm against the media clock (measured over 13 s); the resampler corrects +14.38 ppm; low-water 152.0 ms, lowest 138.8 ms; OBS's longest wait between blocks 45.4 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-054252/`.*
