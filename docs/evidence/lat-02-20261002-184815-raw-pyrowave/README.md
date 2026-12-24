# LAT-02 — raw in, pyrowave out through OBS (20261002-184815) — OBS-20 live room 5 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=5

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 3 4** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2478, submitted 2478, sent 2248 \| dropped no-buffer 0, queue-full 222, slots skipped 222 \| packets 749687, late 1811 (worst 3963695 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.90 frames (1.10–2.08). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.74 frames (1.30–9.93).
Latency 4 output → sender: 0.05 frames (0.03–1.65).
Latency 5 sender's queue: 0.63 frames.
Latency 6 taken → slot: 0.59 frames. Of it, encode 0.22 and unpack 0.00.
Latency total on this machine: 4.90 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 10 drawn twice, 10 never drawn, 5 unmatched, 4 without the strip. Slots deferred 0 of 2248 sent (MV-25). Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-184815-raw-pyrowave/`.*
