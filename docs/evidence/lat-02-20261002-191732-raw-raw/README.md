# LAT-02 — raw in, raw out through OBS (20261002-191732) — OBS-20 sweep: live room 8 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=8

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 2 5** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-390-g2080b51 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2479, submitted 2479, sent 2457 \| dropped no-buffer 0, queue-full 6, slots skipped 5 \| packets 10614282, late 4 (worst 1001467 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.49 frames (1.11–1.83). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.71 frames (1.57–4.46).
Latency 4 output → sender: 0.03 frames (0.02–0.36).
Latency 5 sender's queue: 0.75 frames.
Latency 6 taken → slot: 0.04 frames.
Latency total on this machine: 4.03 frames, first packet in to first packet out.
Latency frames: 2475 read on the canvas, 1 drawn twice, 1 never drawn, 3 unmatched, 4 without the strip. Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-191732-raw-raw/`.*
