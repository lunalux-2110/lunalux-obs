# OBS-19 — lip-sync through the OBS output (20261001-212648) — after: source on OBS's clock, the picture waits for its sound

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+39.2** (+30.9 to +65.6) **outside** | **+40.2** (+32.5 to +66.9) **outside** | 16 | 14/0 | 0 |
| normal | **+73.1** (+55.8 to +74.4) **outside** | **+74.5** (+56.8 to +75.5) **outside** | 29 | 1/0 | 0 |
| high | **+49.3** (+28.2 to +50.5) **outside** | **+50.6** (+28.3 to +51.7) **outside** | 29 | 1/0 | 0 |

Plugin: loaded version v0.3.1-39-gc71f039-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2166, submitted 2162, sent 2140 | dropped no-buffer 0, queue-full 22, slots skipped 26 | packets 9281027, late 17921 (worst 8999960 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 81.1 ms after OBS made it and waited 23.5 ms more to leave; its picture 28.5 ms, then 16.7 ms in the sender. The picture waited 3.3 frames for its sound (changed 3 times, 0 frames dropped doing it), so the sound left +4.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -74.52 ppm against the media clock (measured over 13 s); the resampler corrects -2000.26 ppm; low-water 0.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 109.9 ms; gaps 1087 (990311 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2143, submitted 2139, sent 2118 | dropped no-buffer 0, queue-full 21, slots skipped 25 | packets 9184380, late 10485 (worst 10999532 ns), blocked 1212
  - Lip-sync: OBS's sound reached this output 25.3 ms after OBS made it and waited 88.9 ms more to leave; its picture 26.8 ms, then 16.2 ms in the sender. The picture waited 3.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +8.4 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -24.84 ppm against the media clock (measured over 13 s); the resampler corrects +1.60 ppm; low-water 60.6 ms, lowest 36.4 ms; OBS's longest wait between blocks 60.4 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2147, submitted 2138, sent 2127 | dropped no-buffer 0, queue-full 11, slots skipped 21 | packets 9224516, late 14431 (worst 8998058 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.3 ms after OBS made it and waited 178.8 ms more to leave; its picture 28.9 ms, then 23.7 ms in the sender. The picture waited 8.5 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +10.0 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +3.65 ppm against the media clock (measured over 13 s); the resampler corrects +17.58 ppm; low-water 150.5 ms, lowest 87.5 ms; OBS's longest wait between blocks 96.0 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-212648/`.*
