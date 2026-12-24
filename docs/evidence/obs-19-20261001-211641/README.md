# OBS-19 — lip-sync through the OBS output (20261001-211641) — diag: the mix tapped directly

`pattern sync-test` on the-brain → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+81.6** (+64.9 to +120.1) **outside** | **+83.5** (+66.3 to +121.6) **outside** | 16 | 4/0 | 0 |

Plugin: loaded version v0.3.1-37-g7766445-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 1568, submitted 1568, sent 1556 | dropped no-buffer 0, queue-full 12, slots skipped 13 | packets 6748124, late 7344 (worst 7999642 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 73.4 ms after OBS made it and waited 18.8 ms more to leave; its picture 27.3 ms, then 21.2 ms in the sender. The sound left +43.6 ms against its picture (positive: late)
  - audio clock over the run: OBS's sound runs +598.76 ppm against the media clock (measured over 4 s); the resampler corrects -1995.88 ppm; low-water 0.0 ms, lowest 0.0 ms; OBS's longest wait between blocks 86.0 ms; gaps 808 (602969 frames), lost 0; events set aside 0 (0 frames)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-211641/`.*
