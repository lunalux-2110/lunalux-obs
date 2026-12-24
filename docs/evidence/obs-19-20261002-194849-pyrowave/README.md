# OBS-19 — lip-sync through the OBS output (20261002-194849) — OBS-20: PyroWave, sound from the mix

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (PyroWave at 4 bpp, decoded by the reader, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+4.3** (+2.8 to +5.8) | **+5.6** (+4.2 to +7.1) | 30 | 0/0 | 0 |
| normal | **+5.0** (-6.5 to +30.2) **outside** | **+2.9** (-8.7 to +29.2) **outside** | 30 | 0/0 | 0 |
| high | **+0.3** (-1.0 to +1.5) | **+0.7** (-0.6 to +1.9) | 30 | 0/0 | 0 |

Plugin: loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2186, submitted 2186, sent 2145 | dropped no-buffer 0, queue-full 25, slots skipped 24 | packets 387123, late 266 (worst 4731974 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 3.3 ms after OBS made it and waited 46.9 ms more to leave; its picture 27.5 ms, then 18.5 ms in the sender. The picture waited 0.0 frames for its sound (changed 0 times, 0 frames dropped doing it), so the sound left +4.1 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -26.12 ppm against the media clock (measured over 14 s); the resampler corrects -4.45 ppm; low-water 22.8 ms, lowest 18.7 ms; OBS's longest wait between blocks 31.7 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2148, submitted 2146, sent 1971 | dropped no-buffer 0, queue-full 159, slots skipped 155 | packets 354977, late 4096 (worst 7864338 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 3.5 ms after OBS made it and waited 87.3 ms more to leave; its picture 37.4 ms, then 17.8 ms in the sender. The picture waited 1.8 frames for its sound (changed 2 times, 0 frames dropped doing it), so the sound left +5.4 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -26.30 ppm against the media clock (measured over 13 s); the resampler corrects -23.97 ppm; low-water 61.9 ms, lowest 56.3 ms; OBS's longest wait between blocks 31.2 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2154, submitted 2146, sent 2109 | dropped no-buffer 0, queue-full 21, slots skipped 17 | packets 379266, late 315 (worst 11647672 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 3.3 ms after OBS made it and waited 177.7 ms more to leave; its picture 41.5 ms, then 15.1 ms in the sender. The picture waited 7.5 frames for its sound (changed 2 times, 0 frames dropped doing it), so the sound left -0.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -33.61 ppm against the media clock (measured over 13 s); the resampler corrects -1.60 ppm; low-water 152.5 ms, lowest 148.4 ms; OBS's longest wait between blocks 47.0 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-194849-pyrowave/`.*
