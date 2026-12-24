# OBS-19 — lip-sync through the OBS output (20261001-214853) — comparison: the hold off

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

OBS environment: `LUNALUX_OBS_LIPSYNC_HOLD=0`

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| normal | **+107.1** (+30.1 to +126.5) **outside** | **+108.2** (+40.5 to +128.4) **outside** | 30 | 0/0 | 0 |
| high | **+171.7** (-170.5 to +219.8) **outside** | **+167.0** (-176.5 to +235.7) **outside** | 14 | 4/7 | 0 |

Plugin: loaded version v0.3.1-39-gc71f039-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef-dirty (ST 2110-20 source and output, arm64 macOS)

- **normal**: transmission ended: frames from OBS 2143, submitted 2143, sent 2086 | dropped no-buffer 0, queue-full 57, slots skipped 118 | packets 9048397, late 2804615 (worst 43118742 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.8 ms after OBS made it and waited 112.9 ms more to leave; its picture 35.4 ms, then 23.6 ms in the sender (the wait is off). The picture waited 0.0 frames for its sound (changed 0 times, 0 frames dropped doing it), so the sound left +79.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +182.88 ppm against the media clock (measured over 14 s); the resampler corrects -206.25 ppm; low-water 58.7 ms, lowest 0.0 ms; OBS's longest wait between blocks 93.8 ms; gaps 3 (600 frames), lost 0; events set aside 2 (-320 frames)
- **high**: transmission ended: frames from OBS 1682, submitted 1682, sent 1228 | dropped no-buffer 0, queue-full 454, slots skipped 1020 | packets 5337997, late 4860899 (worst 71115915 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 30.1 ms after OBS made it and waited 193.4 ms more to leave; its picture 1495.2 ms, then 15.2 ms in the sender (the wait is off). The picture waited 0.0 frames for its sound (changed 0 times, 0 frames dropped doing it), so the sound left -1286.8 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -689.35 ppm against the media clock (measured over 15 s); the resampler corrects -675.52 ppm; low-water 148.0 ms, lowest 5.1 ms; OBS's longest wait between blocks 171.5 ms; gaps 1 (44 frames), lost 0; events set aside 9 (-320 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-214853/`.*
