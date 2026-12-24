# OBS-19 — lip-sync through the OBS output (20261002-193457) — OBS-20: raw, sound from the mix

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+7.2** (+6.4 to +24.1) **outside** | **+9.0** (+8.4 to +25.5) **outside** | 30 | 0/0 | 0 |
| normal | **+0.5** (-0.2 to +1.5) | **+2.2** (+1.3 to +3.6) | 30 | 0/0 | 0 |
| high | **+4.0** (+3.5 to +4.6) | **+5.3** (+4.2 to +6.0) | 30 | 0/0 | 0 |

Plugin: loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2174, submitted 2174, sent 2051 | dropped no-buffer 0, queue-full 107, slots skipped 104 | packets 8896388, late 0 (worst 0 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 2.8 ms after OBS made it and waited 46.7 ms more to leave; its picture 27.1 ms, then 15.8 ms in the sender. The picture waited 0.0 frames for its sound (changed 0 times, 0 frames dropped doing it), so the sound left +6.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -29.23 ppm against the media clock (measured over 13 s); the resampler corrects +7.99 ppm; low-water 22.3 ms, lowest 17.0 ms; OBS's longest wait between blocks 66.0 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **normal**: transmission ended: frames from OBS 2141, submitted 2138, sent 2112 | dropped no-buffer 0, queue-full 10, slots skipped 13 | packets 9159332, late 17 (worst 1060610 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 2.9 ms after OBS made it and waited 84.2 ms more to leave; its picture 28.8 ms, then 8.3 ms in the sender. The picture waited 2.6 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +6.1 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +38.73 ppm against the media clock (measured over 13 s); the resampler corrects +15.98 ppm; low-water 60.2 ms, lowest 16.8 ms; OBS's longest wait between blocks 65.7 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)
- **high**: transmission ended: frames from OBS 2143, submitted 2135, sent 2117 | dropped no-buffer 0, queue-full 2, slots skipped 9 | packets 9181005, late 0 (worst 0 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 2.7 ms after OBS made it and waited 172.9 ms more to leave; its picture 27.1 ms, then 13.0 ms in the sender. The picture waited 7.0 frames for its sound (changed 1 times, 0 frames dropped doing it), so the sound left +18.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +20.46 ppm against the media clock (measured over 13 s); the resampler corrects +7.99 ppm; low-water 149.9 ms, lowest 146.6 ms; OBS's longest wait between blocks 29.3 ms; gaps 0 (0 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261002-193457/`.*
