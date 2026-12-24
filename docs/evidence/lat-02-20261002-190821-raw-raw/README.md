# LAT-02 — raw in, raw out through OBS (20261002-190821) — OBS-20 trace, median start, room 8

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=8 LUNALUX_LIVE_TRACE=1

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 3 3** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080-dirty (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2478, submitted 2478, sent 2455 \| dropped no-buffer 0, queue-full 7, slots skipped 13 \| packets 10605642, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.13 frames (1.00–2.12). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.60 frames (1.37–2.68).
Latency 4 output → sender: 0.04 frames (0.02–0.12).
Latency 5 sender's queue: 0.40 frames.
Latency 6 taken → slot: 0.04 frames.
Latency total on this machine: 3.21 frames, first packet in to first packet out.
Latency frames: 2475 read on the canvas, 259 drawn twice, 258 never drawn, 1 unmatched, 3 without the strip. Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-190821-raw-raw/`.*
