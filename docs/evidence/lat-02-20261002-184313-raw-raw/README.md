# LAT-02 — raw in, raw out through OBS (20261002-184313) — OBS-20 live room 3 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=3

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **? 4 4** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2503, submitted 2503, sent 2484 \| dropped no-buffer 0, queue-full 11, slots skipped 15 \| packets 10730922, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.62 frames (0.91–1.84). Of it, the engine's reassembly: 1.28.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.64 frames (1.36–3.92).
Latency 4 output → sender: 0.05 frames (0.02–0.26).
Latency 5 sender's queue: 0.44 frames.
Latency 6 taken → slot: 0.05 frames.
Latency total on this machine: 3.79 frames, first packet in to first packet out.
Latency frames: 2058 read on the canvas, 121 drawn twice, 563 never drawn, 0 unmatched, 445 without the strip. Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-184313-raw-raw/`.*
