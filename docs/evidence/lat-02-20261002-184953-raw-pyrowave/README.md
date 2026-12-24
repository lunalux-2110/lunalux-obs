# LAT-02 — raw in, pyrowave out through OBS (20261002-184953) — OBS-20 live room 8 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=8

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **3 3 4** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2464, submitted 2464, sent 2402 \| dropped no-buffer 0, queue-full 54, slots skipped 50 \| packets 801105, late 74 (worst 4313415 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.69 frames (1.13–1.90). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.67 frames (1.30–8.58).
Latency 4 output → sender: 0.06 frames (0.03–0.35).
Latency 5 sender's queue: 0.82 frames.
Latency 6 taken → slot: 0.36 frames. Of it, encode 0.19 and unpack 0.00.
Latency total on this machine: 4.59 frames, first packet in to first packet out.
Latency frames: 2461 read on the canvas, 4 drawn twice, 4 never drawn, 1 unmatched, 3 without the strip. Slots deferred 0 of 2402 sent (MV-25). Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-184953-raw-pyrowave/`.*
