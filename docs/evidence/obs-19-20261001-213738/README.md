# OBS-19 — lip-sync through the OBS output (20261001-213738) — after: + the sender's audio lead

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+21.7** (-69.5 to +70.6) **outside** | **+23.0** (-67.1 to +68.3) **outside** | 29 | 1/0 | 0 |
| normal | **+42.8** (-2.8 to +69.7) **outside** | **+45.2** (-0.9 to +77.3) **outside** | 29 | 1/0 | 0 |
| high | **-45.3** (-278.6 to +90.7) **outside** | **-31.1** (-262.8 to +93.6) **outside** | 5 | 11/11 | 0 |

Plugin: loaded version v0.3.1-39-gc71f039-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef-dirty (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2170, submitted 2167, sent 2143 | dropped no-buffer 0, queue-full 24, slots skipped 28 | packets 9294065, late 14188 (worst 9000106 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.1 ms after OBS made it and waited 71.4 ms more to leave; its picture 27.9 ms, then 21.7 ms in the sender. The picture waited 2.8 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left -0.2 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +16.62 ppm against the media clock (measured over 14 s); the resampler corrects -31.17 ppm; low-water 20.8 ms, lowest 0.0 ms; OBS's longest wait between blocks 77.9 ms; gaps 7 (2287 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2146, submitted 2140, sent 2043 | dropped no-buffer 0, queue-full 97, slots skipped 116 | packets 8853578, late 3400060 (worst 41438836 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.4 ms after OBS made it and waited 109.5 ms more to leave; its picture 33.6 ms, then 15.9 ms in the sender. The picture waited 5.0 frames for its sound (changed 3 times, 1 frames dropped doing it), so the sound left +2.4 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +225.09 ppm against the media clock (measured over 13 s); the resampler corrects -313.17 ppm; low-water 65.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 93.2 ms; gaps 2 (1352 frames), lost 0; events set aside 2 (-768 frames)
- **high**: transmission ended: frames from OBS 1861, submitted 1849, sent 1147 | dropped no-buffer 0, queue-full 702, slots skipped 1225 | packets 4994652, late 4727655 (worst 80353833 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 34.4 ms after OBS made it and waited 184.3 ms more to leave; its picture 1142.4 ms, then 16.5 ms in the sender. The picture waited 2.9 frames for its sound (changed 5 times, 12 frames dropped doing it), so the sound left -987.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +163.68 ppm against the media clock (measured over 17 s); the resampler corrects +2741.63 ppm; low-water 0.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 386.3 ms; gaps 11 (22627 frames), lost 0; events set aside 9 (1488 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-213738/`.*
