# OBS-19 — lip-sync through the OBS output (20261002-062714) — LAT-03 final (burst-ahead sound)

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+13.2** (-3.4 to +14.3) | **+14.5** (-2.4 to +15.7) | 30 | 0/0 | 0 |
| normal | **-2.2** (-2.8 to -1.1) | **-0.5** (-1.1 to +0.2) | 30 | 0/0 | 0 |
| high | **+4.3** (+3.4 to +5.1) | **+6.0** (+5.1 to +6.8) | 30 | 0/0 | 0 |

Plugin: loaded version v0.3.1-46-g38320ba, built for OBS 32.2.2, engine v0.3.1-366-gcda9c2d (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2167, submitted 2165, sent 2148 | dropped no-buffer 0, queue-full 9, slots skipped 15 | packets 9315480, late 1 (worst 1001552 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.8 ms after OBS made it and waited 46.3 ms more to leave; its picture 27.7 ms, then 5.9 ms in the sender. The picture waited 1.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +8.0 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -67.22 ppm against the media clock (measured over 13 s); the resampler corrects +17.58 ppm; low-water 19.0 ms, lowest 13.7 ms; OBS's longest wait between blocks 33.8 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2144, submitted 2139, sent 2127 | dropped no-buffer 0, queue-full 4, slots skipped 10 | packets 9223038, late 0 (worst 0 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.2 ms after OBS made it and waited 87.6 ms more to leave; its picture 26.0 ms, then 8.0 ms in the sender. The picture waited 4.4 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +5.2 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -25.57 ppm against the media clock (measured over 13 s); the resampler corrects +6.39 ppm; low-water 60.4 ms, lowest 56.2 ms; OBS's longest wait between blocks 32.8 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2145, submitted 2136, sent 2071 | dropped no-buffer 0, queue-full 57, slots skipped 71 | packets 8982484, late 4 (worst 1010316 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.0 ms after OBS made it and waited 174.8 ms more to leave; its picture 27.8 ms, then 17.1 ms in the sender. The picture waited 7.9 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +22.5 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -13.15 ppm against the media clock (measured over 13 s); the resampler corrects +27.17 ppm; low-water 148.5 ms, lowest 110.9 ms; OBS's longest wait between blocks 66.3 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-062714/`.*
