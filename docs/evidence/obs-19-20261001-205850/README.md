# OBS-19 — lip-sync through the OBS output (20261001-205850) — probe: the source's first audio block

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+66.9** (+66.2 to +67.7) **outside** | **+68.4** (+67.5 to +69.5) **outside** | 20 | 0/0 | 0 |

Plugin: loaded version v0.3.1-37-g7766445-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 1558, submitted 1558, sent 1555 | dropped no-buffer 0, queue-full 3, slots skipped 4 | packets 6743718, late 3887 (worst 8998563 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 25.0 ms after OBS made it and waited 48.1 ms more to leave; its picture 27.4 ms, then 25.4 ms in the sender. The sound left +20.3 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs -498.42 ppm against the media clock (measured over 3 s); the resampler corrects +76.19 ppm; low-water 19.1 ms, lowest 0.0 ms; OBS's longest wait between blocks 60.1 ms; gaps 1 (44 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-205850/`.*
