# OBS-19 — lip-sync through the OBS output (20261001-210439) — diag: flash and beep inside the output

`pattern sync-test` on local → OBS's LunaLux source on prawnstar → OBS's LunaLux output (raw, 2 ch) → `probe live --sync-test` on lab-brat. 1920x1080@60.
Positive: the sound is late. One frame is 16.7 ms.

| margin | by RTP timestamp, ms | by arrival, ms | pairs | unpaired (flash/beep) | frames not seen |
|---|---|---|---|---|---|
| low | **+83.6** (+17.1 to +84.7) **outside** | **+85.5** (+19.4 to +86.5) **outside** | 15 | 0/0 | 0 |

Plugin: loaded version v0.3.1-37-g7766445-dirty, built for OBS 32.2.2, engine v0.3.1-350-gba201ef (ST 2110-20 source and output, arm64 macOS)

- **low**: transmission ended: frames from OBS 1273, submitted 1273, sent 1253 | dropped no-buffer 0, queue-full 20, slots skipped 20 | packets 5434252, late 10610 (worst 6000189 ns), blocked 0
  - Lip-sync: OBS's sound reached this output 24.4 ms after OBS made it and waited 47.1 ms more to leave; its picture 30.5 ms, then 19.4 ms in the sender. The sound left +21.6 ms against its picture (positive: late)

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-19-20261001-210439/`.*
