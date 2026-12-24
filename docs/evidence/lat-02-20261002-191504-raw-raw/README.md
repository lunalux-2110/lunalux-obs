# LAT-02 — raw in, raw out through OBS (20261002-191504) — OBS-20 sweep: live room 3 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=3

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 2 2** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-390-g2080b51 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2482, submitted 2482, sent 2331 \| dropped no-buffer 0, queue-full 135, slots skipped 134 \| packets 10069962, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.70 frames (1.07–1.84). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.60 frames (1.39–4.51).
Latency 4 output → sender: 0.04 frames (0.02–0.32).
Latency 5 sender's queue: 0.82 frames.
Latency 6 taken → slot: 0.05 frames.
Latency total on this machine: 4.21 frames, first packet in to first packet out.
Latency frames: 2479 read on the canvas, 1 drawn twice, 1 never drawn, 1 unmatched, 3 without the strip. Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-191504-raw-raw/`.*
