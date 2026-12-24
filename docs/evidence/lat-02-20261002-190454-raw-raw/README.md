# LAT-02 — raw in, raw out through OBS (20261002-190454) — OBS-20 trace, room 8

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=8 LUNALUX_LIVE_TRACE=1

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **3 4 3** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080-dirty (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2477, submitted 2477, sent 2425 \| dropped no-buffer 0, queue-full 44, slots skipped 43 \| packets 10476042, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.81 frames (1.26–1.96). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.65 frames (1.37–8.29).
Latency 4 output → sender: 0.04 frames (0.02–0.27).
Latency 5 sender's queue: 0.85 frames.
Latency 6 taken → slot: 0.14 frames.
Latency total on this machine: 4.48 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 4 drawn twice, 4 never drawn, 2 unmatched, 3 without the strip. Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-190454-raw-raw/`.*
