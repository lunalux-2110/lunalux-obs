# OBS-19 — lip-sync through the OBS output (20261001-214209) — after: + the source's sound on its own thread

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+21.9** (-236.2 to +319.0) **outside** | **+28.8** (-229.0 to +309.4) **outside** | 24 | 2/6 | 0 |
| normal | **+42.7** (-274.7 to +120.9) **outside** | **+49.0** (-263.2 to +126.6) **outside** | 19 | 6/3 | 0 |
| high | **-285.5** (-285.5 to -285.5) **outside** | **-272.3** (-272.3 to -272.3) **outside** | 1 | 1/12 | 0 |

Plugin: loaded version v0.3.1-39-gc71f039-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef-dirty (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2247, submitted 2244, sent 1696 | dropped no-buffer 0, queue-full 548, slots skipped 554 | packets 7356072, late 6002450 (worst 66016392 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 26.8 ms after OBS made it and waited 66.8 ms more to leave; its picture 222.0 ms, then 15.6 ms in the sender. The picture waited 0.7 frames for its sound (changed 3 times, 1 frames dropped doing it), so the sound left -155.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -160.82 ppm against the media clock (measured over 15 s); the resampler corrects -8.31 ppm; low-water 19.6 ms, lowest 0.0 ms; OBS's longest wait between blocks 146.4 ms; gaps 16 (12779 frames), lost 0; events set aside 1 (-336 frames)
- **normal**: transmission ended: frames from OBS 1953, submitted 1945, sent 1254 | dropped no-buffer 0, queue-full 691, slots skipped 929 | packets 5451246, late 5149586 (worst 73329592 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 29.1 ms after OBS made it and waited 97.6 ms more to leave; its picture 299.5 ms, then 15.8 ms in the sender. The picture waited 2.1 frames for its sound (changed 4 times, 8 frames dropped doing it), so the sound left -223.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +29.68 ppm against the media clock (measured over 14 s); the resampler corrects +329.59 ppm; low-water 14.8 ms, lowest 0.0 ms; OBS's longest wait between blocks 131.7 ms; gaps 24 (20287 frames), lost 0; events set aside 3 (496 frames)
- **high**: transmission ended: frames from OBS 1673, submitted 1673, sent 1181 | dropped no-buffer 0, queue-full 492, slots skipped 1058 | packets 5133010, late 4529050 (worst 67032389 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 29.1 ms after OBS made it and waited 202.7 ms more to leave; its picture 5378.1 ms, then 13.9 ms in the sender. The picture waited 0.0 frames for its sound (changed 0 times, 0 frames dropped doing it), so the sound left -5160.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -523.82 ppm against the media clock (measured over 15 s); the resampler corrects -762.66 ppm; low-water 157.4 ms, lowest 20.7 ms; OBS's longest wait between blocks 165.7 ms; gaps 0 (0 frames), lost 0; events set aside 9 (-704 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-214209/`.*
