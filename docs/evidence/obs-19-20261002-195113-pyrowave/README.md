# OBS-19 — lip-sync through the OBS output (20261002-195113) — OBS-20: PyroWave, sound through libobs's raw output

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (PyroWave at 4 bpp, decoded by the reader, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

OBS environment: `LUNALUX_OBS_AUDIO_FROM_RAW=1`

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+7.6** (-10.2 to +9.6) | **+8.6** (-9.2 to +10.6) | 29 | 1/0 | 0 |
| normal | **-2.7** (-35.4 to -1.8) **outside** | **-1.3** (-34.0 to -0.4) **outside** | 29 | 0/1 | 0 |
| high | **+100.3** (-364.1 to +133.0) **outside** | **+101.8** (-362.5 to +134.5) **outside** | 3 | 1/27 | 0 |

Plugin: loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2176, submitted 2174, sent 1937 | dropped no-buffer 0, queue-full 221, slots skipped 218 | packets 349465, late 2303 (worst 7726205 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.6 ms after OBS made it and waited 50.3 ms more to leave; its picture 28.6 ms, then 12.4 ms in the sender. The picture waited 1.9 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +2.4 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -3.56 ppm against the media clock (measured over 14 s); the resampler corrects -4.45 ppm; low-water 25.0 ms, lowest 21.7 ms; OBS's longest wait between blocks 47.0 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2135, submitted 2131, sent 2008 | dropped no-buffer 0, queue-full 107, slots skipped 128 | packets 361984, late 71 (worst 3454215 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.8 ms after OBS made it and waited 85.9 ms more to leave; its picture 32.3 ms, then 16.9 ms in the sender. The picture waited 3.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left -1.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +32.15 ppm against the media clock (measured over 13 s); the resampler corrects +0.00 ppm; low-water 60.8 ms, lowest 53.1 ms; OBS's longest wait between blocks 33.9 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 1899, submitted 1891, sent 1812 | dropped no-buffer 0, queue-full 63, slots skipped 318 | packets 326316, late 1614 (worst 9088518 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 47.6 ms after OBS made it and waited 179.2 ms more to leave; its picture 3196.0 ms, then 16.4 ms in the sender. The picture waited 0.5 frames for its sound (changed 2 times, 8 frames dropped doing it), so the sound left -2994.0 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +24.84 ppm against the media clock (measured over 13 s); the resampler corrects +209.42 ppm; low-water 153.4 ms, lowest 42.8 ms; OBS's longest wait between blocks 135.5 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
  - adding 21 milliseconds of audio buffering, total audio buffering is now 21 milliseconds

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-195113-pyrowave/`.*
