# OBS-19 — lip-sync through the OBS output (20261001-204852) — before: main, queue 1

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+92.0** (+44.5 to +94.2) **outside** | **+93.1** (+42.0 to +94.6) **outside** | 30 | 1/0 | 0 |
| normal | **+131.8** (+88.5 to +135.8) **outside** | **+133.2** (+90.1 to +138.4) **outside** | 30 | 0/0 | 0 |
| high | **+222.5** (+199.7 to +223.4) **outside** | **+224.1** (+200.5 to +225.4) **outside** | 30 | 0/0 | 0 |

Plugin: loaded version v0.3.1-37-g7766445, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2169, submitted 2169, sent 2146 | dropped no-buffer 0, queue-full 23, slots skipped 24 | packets 9295692, late 22253 (worst 5999983 ns), blocked 11330
  - audio clock over the run: OBS's sound runs +19.00 ppm against the media clock (measured over 14 s); the resampler corrects -28.20 ppm; low-water 21.1 ms, lowest 0.0 ms; OBS's longest wait between blocks 57.3 ms; gaps 1 (42 frames), lost 0; events set aside 0 (0 frames) [drift_ppm=+18.997 correction_ppm=-28.198 seconds=14 level_ms=21.1 lowest_ms=0.0 obs_wait_ms=57.3 gaps=1 gap_frames=42 lost=0 events=0 loop_ppm=-8.31 test_ppm=+0.0]
- **normal**: transmission ended: frames from OBS 2141, submitted 2141, sent 2119 | dropped no-buffer 0, queue-full 22, slots skipped 22 | packets 9024458, late 29455 (worst 11451794 ns), blocked 165377
  - audio clock over the run: OBS's sound runs +0.73 ppm against the media clock (measured over 13 s); the resampler corrects -38.36 ppm; low-water 60.7 ms, lowest 19.4 ms; OBS's longest wait between blocks 79.5 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames) [drift_ppm=+0.731 correction_ppm=-38.358 seconds=13 level_ms=60.7 lowest_ms=19.4 obs_wait_ms=79.5 gaps=0 gap_frames=0 lost=0 events=0 loop_ppm=-17.80 test_ppm=+0.0]
- **high**: transmission ended: frames from OBS 2145, submitted 2145, sent 2132 | dropped no-buffer 0, queue-full 13, slots skipped 13 | packets 9198362, late 6799 (worst 10970770 ns), blocked 47723
  - audio clock over the run: OBS's sound runs -43.84 ppm against the media clock (measured over 13 s); the resampler corrects +20.78 ppm; low-water 150.1 ms, lowest 125.3 ms; OBS's longest wait between blocks 60.4 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames) [drift_ppm=-43.837 correction_ppm=+20.778 seconds=13 level_ms=150.1 lowest_ms=125.3 obs_wait_ms=60.4 gaps=0 gap_frames=0 lost=0 events=0 loop_ppm=+6.01 test_ppm=+0.0]

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-204852/`.*
