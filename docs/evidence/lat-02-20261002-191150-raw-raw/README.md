# LAT-02 — raw in, raw out through OBS (20261002-191150) — OBS-20 trace 3, room 8

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=8 LUNALUX_LIVE_TRACE=1

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 4 4** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080-dirty (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2480, submitted 2480, sent 2458 \| dropped no-buffer 0, queue-full 6, slots skipped 6 \| packets 10618602, late 51 (worst 1071608 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.64 frames (1.11–1.80). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.70 frames (1.33–4.39).
Latency 4 output → sender: 0.03 frames (0.02–0.38).
Latency 5 sender's queue: 0.68 frames.
Latency 6 taken → slot: 0.04 frames.
Latency total on this machine: 4.09 frames, first packet in to first packet out.
Latency frames: 2478 read on the canvas, 2 drawn twice, 2 never drawn, 2 unmatched, 2 without the strip. Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-191150-raw-raw/`.*
