# OBS-19 — lip-sync through the OBS output (20261002-195338) — OBS-20: raw, sound from the mix, Low-latency audio buffering mode

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
OBS's Low-latency audio buffering mode: on for these runs.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+5.8** (+5.3 to +6.8) | **+7.4** (+6.4 to +8.3) | 29 | 1/0 | 0 |
| normal | **+2.7** (-30.2 to +9.1) **outside** | **+0.6** (-21.8 to +14.5) **outside** | 29 | 0/0 | 0 |
| high | **-1.8** (-32.5 to +18.7) **outside** | **+1.8** (-21.0 to +25.4) **outside** | 25 | 5/0 | 0 |

Plugin: loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2168, submitted 2166, sent 2149 | dropped no-buffer 0, queue-full 1, slots skipped 3 | packets 9319648, late 7 (worst 1004943 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.0 ms after OBS made it and waited 46.9 ms more to leave; its picture 27.0 ms, then 8.8 ms in the sender. The picture waited 1.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +6.7 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +19.73 ppm against the media clock (measured over 13 s); the resampler corrects +22.38 ppm; low-water 21.4 ms, lowest 17.0 ms; OBS's longest wait between blocks 53.8 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2142, submitted 2138, sent 1719 | dropped no-buffer 0, queue-full 403, slots skipped 407 | packets 7461686, late 6746500 (worst 56943546 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.1 ms after OBS made it and waited 86.2 ms more to leave; its picture 33.6 ms, then 10.2 ms in the sender. The picture waited 3.5 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +8.9 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +28.50 ppm against the media clock (measured over 13 s); the resampler corrects -3.20 ppm; low-water 60.8 ms, lowest 48.9 ms; OBS's longest wait between blocks 38.1 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2161, submitted 2152, sent 1666 | dropped no-buffer 0, queue-full 470, slots skipped 478 | packets 7232990, late 6726738 (worst 58096108 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.2 ms after OBS made it and waited 178.9 ms more to leave; its picture 34.4 ms, then 14.5 ms in the sender. The picture waited 7.9 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +23.0 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +136.65 ppm against the media clock (measured over 13 s); the resampler corrects +75.13 ppm; low-water 153.7 ms, lowest 147.7 ms; OBS's longest wait between blocks 46.9 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-195338-lowlatency/`.*
