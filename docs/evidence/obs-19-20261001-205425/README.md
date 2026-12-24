# OBS-19 — lip-sync through the OBS output (20261001-205425) — attribution: instrumented, queue 1

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+81.8** (+80.2 to +88.2) **outside** | **+83.1** (+81.6 to +85.6) **outside** | 29 | 0/0 | 0 |
| normal | **+82.8** (+71.5 to +90.4) **outside** | **+84.3** (+71.3 to +98.2) **outside** | 19 | 2/5 | 0 |

Plugin: loaded version v0.3.1-37-g7766445-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2170, submitted 2170, sent 2153 | dropped no-buffer 0, queue-full 17, slots skipped 17 | packets 9337200, late 23386 (worst 9889355 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.3 ms after OBS made it and waited 47.8 ms more to leave; its picture 28.4 ms, then 29.6 ms in the sender. The sound left +15.1 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -45.12 ppm against the media clock (measured over 14 s); the resampler corrects +14.84 ppm; low-water 20.3 ms, lowest 0.0 ms; OBS's longest wait between blocks 89.7 ms; gaps 4 (2162 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 1748, submitted 1748, sent 1657 | dropped no-buffer 0, queue-full 91, slots skipped 559 | packets 7190183, late 1777747 (worst 208435429 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 52.0 ms after OBS made it and waited 84.5 ms more to leave; its picture 299.1 ms, then 23.6 ms in the sender. The sound left -186.2 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +48.68 ppm against the media clock (measured over 14 s); the resampler corrects +10910.40 ppm; low-water 0.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 443.9 ms; gaps 56 (96206 frames), lost 0; events set aside 6 (-192 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-205425/`.*
