# OBS-19 — lip-sync through the OBS output (20261001-220129) — after: all fixes, Spotlight quiet

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+7.9** (-9.1 to +9.2) | **+9.6** (-7.8 to +10.6) | 30 | 0/0 | 0 |
| normal | **-1.6** (-2.7 to +4.6) | **-0.2** (-1.2 to +5.4) | 30 | 0/0 | 0 |
| high | **+4.1** (-11.6 to +10.1) | **+5.6** (-11.0 to +11.1) | 30 | 0/0 | 0 |

Plugin: loaded version v0.3.1-39-gc71f039-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef-dirty (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2177, submitted 2174, sent 2169 | dropped no-buffer 0, queue-full 5, slots skipped 8 | packets 9406535, late 3887 (worst 7000087 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.0 ms after OBS made it and waited 72.7 ms more to leave; its picture 26.8 ms, then 17.9 ms in the sender. The picture waited 2.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +5.7 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -99.72 ppm against the media clock (measured over 14 s); the resampler corrects -10.39 ppm; low-water 20.2 ms, lowest 3.7 ms; OBS's longest wait between blocks 55.7 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2144, submitted 2138, sent 2138 | dropped no-buffer 0, queue-full 0, slots skipped 6 | packets 9271983, late 1630 (worst 1999789 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.2 ms after OBS made it and waited 110.5 ms more to leave; its picture 26.4 ms, then 11.4 ms in the sender. The picture waited 5.6 frames for its sound (changed 2 times, 0 frames dropped doing it), so the sound left +5.1 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +8.04 ppm against the media clock (measured over 13 s); the resampler corrects +44.75 ppm; low-water 61.5 ms, lowest 54.2 ms; OBS's longest wait between blocks 33.6 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2148, submitted 2137, sent 2137 | dropped no-buffer 0, queue-full 0, slots skipped 11 | packets 9267716, late 1900 (worst 3998136 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.1 ms after OBS made it and waited 197.7 ms more to leave; its picture 26.5 ms, then 9.3 ms in the sender. The picture waited 10.3 frames for its sound (changed 2 times, 0 frames dropped doing it), so the sound left +15.4 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -22.65 ppm against the media clock (measured over 13 s); the resampler corrects +76.72 ppm; low-water 152.2 ms, lowest 144.1 ms; OBS's longest wait between blocks 33.6 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-220129/`.*
