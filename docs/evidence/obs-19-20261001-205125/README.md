# OBS-19 — lip-sync through the OBS output (20261001-205125) — before: main, queue 4 (OBS-15's depth)

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

OBS environment: `LUNALUX_OBS_FRAME_QUEUE=4`

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+14.9** (-1.6 to +17.4) **outside** | **+14.5** (-2.7 to +20.1) **outside** | 30 | 1/0 | 0 |
| normal | **+72.5** (-89.3 to +94.2) **outside** | **+73.7** (-87.0 to +95.3) **outside** | 30 | 0/0 | 3 |
| high | **+130.9** (+29.5 to +166.8) **outside** | **+135.7** (+39.0 to +170.1) **outside** | 28 | 2/0 | 0 |

Plugin: loaded version v0.3.1-37-g7766445, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2177, submitted 2177, sent 2175 | dropped no-buffer 0, queue-full 1, slots skipped 5 | packets 8808195, late 936642 (worst 4999620 ns), blocked 619860
  - audio clock over the run: OBS's sound runs -26.12 ppm against the media clock (measured over 14 s); the resampler corrects -62.33 ppm; low-water 22.6 ms, lowest 12.3 ms; OBS's longest wait between blocks 34.6 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2162, submitted 2162, sent 2072 | dropped no-buffer 0, queue-full 88, slots skipped 87 | packets 8595087, late 6117629 (worst 41442841 ns), blocked 383798
  - audio clock over the run: OBS's sound runs -46.76 ppm against the media clock (measured over 13 s); the resampler corrects -648.49 ppm; low-water 68.9 ms, lowest 23.8 ms; OBS's longest wait between blocks 67.1 ms; gaps 0 (0 frames), lost 0; events set aside 3 (-560 frames)
- **high**: transmission ended: frames from OBS 2146, submitted 2146, sent 1573 | dropped no-buffer 0, queue-full 570, slots skipped 573 | packets 6822999, late 6490330 (worst 56822793 ns), blocked 0
  - audio clock over the run: OBS's sound runs +65.76 ppm against the media clock (measured over 13 s); the resampler corrects -2000.26 ppm; low-water 102.1 ms, lowest 36.8 ms; OBS's longest wait between blocks 99.3 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-205125/`.*
