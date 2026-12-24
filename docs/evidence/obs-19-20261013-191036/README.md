# OBS-19 — lip-sync through the OBS output (20261013-191036)

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+3.0** (-13.8 to +4.0) | **+4.8** (-13.1 to +5.5) | 30 | 0/0 | 0 |
| normal | **-6.5** (-39.6 to -5.7) **outside** | **-5.0** (-38.8 to -4.0) **outside** | 30 | 0/0 | 0 |
| high | **+7.0** (+6.4 to +7.7) | **+8.8** (+8.1 to +9.5) | 30 | 0/0 | 0 |

Plugin: loaded version v0.3.1-65-g9e1d105-dirty, built for OBS 32.2.2, engine v0.3.1-479-gda71bfa-dirty (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2175, submitted 2175, sent 2166 | dropped no-buffer 0, queue-full 9, slots skipped 10 | packets 9393472, late 0 (worst 0 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 4.0 ms after OBS made it and waited 46.1 ms more to leave; its picture 26.0 ms, then 22.9 ms in the sender. The picture waited 0.0 frames for its sound (changed 0 times, 0 frames dropped doing it), so the sound left +1.2 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -21.37 ppm against the media clock (measured over 14 s); the resampler corrects -28.20 ppm; low-water 20.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 82.4 ms; gaps 4 (3339 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2151, submitted 2148, sent 2138 | dropped no-buffer 0, queue-full 10, slots skipped 14 | packets 9272110, late 2 (worst 1002720 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 3.9 ms after OBS made it and waited 85.9 ms more to leave; its picture 25.8 ms, then 21.5 ms in the sender. The picture waited 2.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left -4.7 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +15.34 ppm against the media clock (measured over 13 s); the resampler corrects -3.20 ppm; low-water 59.6 ms, lowest 15.1 ms; OBS's longest wait between blocks 70.3 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2146, submitted 2138, sent 2138 | dropped no-buffer 0, queue-full 0, slots skipped 8 | packets 9272030, late 7950 (worst 4996708 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 4.0 ms after OBS made it and waited 176.3 ms more to leave; its picture 26.2 ms, then 16.3 ms in the sender. The picture waited 7.1 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +19.5 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +7.31 ppm against the media clock (measured over 13 s); the resampler corrects -3.20 ppm; low-water 150.1 ms, lowest 144.7 ms; OBS's longest wait between blocks 34.6 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261013-191036/`.*
