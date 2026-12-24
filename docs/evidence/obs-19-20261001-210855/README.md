# OBS-19 — lip-sync through the OBS output (20261001-210855) — source fix: audio on OBS's clock at show time

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+51.7** (+51.1 to +72.2) **outside** | **+52.8** (+52.2 to +74.7) **outside** | 29 | 0/0 | 0 |

Plugin: loaded version v0.3.1-37-g7766445-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 2159, submitted 2159, sent 2152 | dropped no-buffer 0, queue-full 7, slots skipped 6 | packets 9332753, late 3348 (worst 6999484 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.8 ms after OBS made it and waited 49.0 ms more to leave; its picture 27.3 ms, then 21.0 ms in the sender. The sound left +25.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +32.15 ppm against the media clock (measured over 13 s); the resampler corrects +35.16 ppm; low-water 19.6 ms, lowest 0.0 ms; OBS's longest wait between blocks 63.5 ms; gaps 1 (151 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-210855/`.*
