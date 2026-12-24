# OBS-19 — lip-sync through the OBS output (20261002-194628) — OBS-20: raw, sound through libobs's raw output

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

OBS environment: `LUNALUX_OBS_AUDIO_FROM_RAW=1`

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **-5.4** (-27.5 to +11.3) **outside** | **-3.9** (-26.6 to +12.9) **outside** | 29 | 1/0 | 0 |
| normal | **+4.3** (-17.4 to +5.3) **outside** | **+5.6** (-16.0 to +6.5) | 29 | 1/0 | 0 |
| high | **-5.3** (-64.6 to +17.0) **outside** | **+1.4** (-51.9 to +28.7) **outside** | 22 | 6/1 | 0 |

Plugin: loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2168, submitted 2166, sent 2013 | dropped no-buffer 0, queue-full 137, slots skipped 138 | packets 8732161, late 0 (worst 0 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.1 ms after OBS made it and waited 45.4 ms more to leave; its picture 27.2 ms, then 14.5 ms in the sender. The picture waited 1.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left -1.5 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -9.50 ppm against the media clock (measured over 13 s); the resampler corrects +6.39 ppm; low-water 20.8 ms, lowest 0.0 ms; OBS's longest wait between blocks 57.5 ms; gaps 3 (655 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2150, submitted 2146, sent 2126 | dropped no-buffer 0, queue-full 4, slots skipped 8 | packets 9220046, late 594580 (worst 14998021 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.1 ms after OBS made it and waited 85.1 ms more to leave; its picture 29.0 ms, then 10.9 ms in the sender. The picture waited 3.5 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +10.7 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -36.53 ppm against the media clock (measured over 13 s); the resampler corrects -15.98 ppm; low-water 61.2 ms, lowest 57.7 ms; OBS's longest wait between blocks 29.0 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2144, submitted 2135, sent 1560 | dropped no-buffer 0, queue-full 559, slots skipped 609 | packets 6775468, late 6219592 (worst 65113081 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.6 ms after OBS made it and waited 177.5 ms more to leave; its picture 95.5 ms, then 15.3 ms in the sender. The picture waited 7.6 frames for its sound (changed 3 times, 9 frames dropped doing it), so the sound left -34.7 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -67.67 ppm against the media clock (measured over 14 s); the resampler corrects -31.17 ppm; low-water 152.4 ms, lowest 103.8 ms; OBS's longest wait between blocks 70.2 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-194628/`.*
