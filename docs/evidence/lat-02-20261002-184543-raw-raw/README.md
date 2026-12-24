# LAT-02 — raw in, raw out through OBS (20261002-184543) — OBS-20 live room 8 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=8

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 4 3** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2480, submitted 2480, sent 2462 \| dropped no-buffer 0, queue-full 10, slots skipped 15 \| packets 10635882, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.70 frames (1.20–1.84). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.61 frames (1.32–3.59).
Latency 4 output → sender: 0.04 frames (0.02–0.20).
Latency 5 sender's queue: 0.36 frames.
Latency 6 taken → slot: 0.06 frames.
Latency total on this machine: 3.76 frames, first packet in to first packet out.
Latency frames: 2477 read on the canvas, 1 drawn twice, 1 never drawn, 3 unmatched, 3 without the strip. Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-184543-raw-raw/`.*
