# OBS-19 — lip-sync through the OBS output (20261002-054024) — LAT-03 after

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **-10.9** (-35.0 to +8.4) **outside** | **-9.1** (-31.6 to +9.6) **outside** | 29 | 1/0 | 0 |
| normal | **+72.8** (-10.4 to +360.6) **outside** | **+79.0** (+1.2 to +366.3) **outside** | 7 | 7/9 | 0 |
| high | **-3.9** (-40.7 to +7.3) **outside** | **-0.1** (-32.2 to +19.4) **outside** | 17 | 13/0 | 0 |

Plugin: loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2180, submitted 2177, sent 2031 | dropped no-buffer 0, queue-full 145, slots skipped 148 | packets 8802696, late 3360687 (worst 55570588 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.0 ms after OBS made it and waited 65.5 ms more to leave; its picture 30.0 ms, then 9.8 ms in the sender. The picture waited 2.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +3.5 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +24.93 ppm against the media clock (measured over 14 s); the resampler corrects -20.78 ppm; low-water 37.6 ms, lowest 31.2 ms; OBS's longest wait between blocks 67.0 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2460, submitted 2453, sent 1450 | dropped no-buffer 0, queue-full 1003, slots skipped 1014 | packets 6305133, late 6088608 (worst 75355972 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.6 ms after OBS made it and waited 86.4 ms more to leave; its picture 684.7 ms, then 16.8 ms in the sender. The picture waited 1.1 frames for its sound (changed 4 times, 3 frames dropped doing it), so the sound left -608.7 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +58.33 ppm against the media clock (measured over 18 s); the resampler corrects +31.17 ppm; low-water 59.9 ms, lowest 38.5 ms; OBS's longest wait between blocks 50.5 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2236, submitted 2227, sent 1486 | dropped no-buffer 0, queue-full 741, slots skipped 750 | packets 6450161, late 6278786 (worst 63345107 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.4 ms after OBS made it and waited 175.8 ms more to leave; its picture 36.6 ms, then 15.7 ms in the sender. The picture waited 8.5 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +7.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +15.64 ppm against the media clock (measured over 15 s); the resampler corrects +34.63 ppm; low-water 150.1 ms, lowest 142.5 ms; OBS's longest wait between blocks 35.6 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-054024/`.*
