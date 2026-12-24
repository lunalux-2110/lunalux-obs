# LAT-02 — raw in, raw out through OBS (20261002-185849) — OBS-20 live room 12 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=12

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 3 3** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2477, submitted 2477, sent 2433 \| dropped no-buffer 0, queue-full 36, slots skipped 34 \| packets 10510602, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.42 frames (1.32–2.07). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.65 frames (1.42–8.40).
Latency 4 output → sender: 0.03 frames (0.02–0.37).
Latency 5 sender's queue: 0.45 frames.
Latency 6 taken → slot: 0.16 frames.
Latency total on this machine: 3.71 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 1 drawn twice, 1 never drawn, 3 unmatched, 3 without the strip. Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-185849-raw-raw/`.*
