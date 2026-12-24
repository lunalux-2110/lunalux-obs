# LAT-02 — raw in, pyrowave out through OBS (20261002-190235) — OBS-20 live room 16 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=16

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 4 4** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2480, submitted 2480, sent 2464 \| dropped no-buffer 0, queue-full 8, slots skipped 12 \| packets 821389, late 3610 (worst 4328303 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.31 frames (1.20–1.50). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.68 frames (1.40–3.27).
Latency 4 output → sender: 0.05 frames (0.03–0.24).
Latency 5 sender's queue: 0.49 frames.
Latency 6 taken → slot: 0.48 frames. Of it, encode 0.35 and unpack 0.00.
Latency total on this machine: 4.01 frames, first packet in to first packet out.
Latency frames: 2476 read on the canvas, 0 drawn twice, 0 never drawn, 0 unmatched, 4 without the strip. Slots deferred 0 of 2464 sent (MV-25). Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-190235-raw-pyrowave/`.*
