# LAT-02 — raw in, pyrowave out through OBS (20261002-190116) — OBS-20 live room 12 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=12

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **1 3 3** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2477, submitted 2477, sent 2346 \| dropped no-buffer 0, queue-full 123, slots skipped 121 \| packets 782794, late 1711 (worst 5866071 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.28 frames (0.98–2.12). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.85).
Latency 3 canvas → output: 1.62 frames (1.36–9.20).
Latency 4 output → sender: 0.04 frames (0.03–0.42).
Latency 5 sender's queue: 0.27 frames.
Latency 6 taken → slot: 0.55 frames. Of it, encode 0.37 and unpack 0.00.
Latency total on this machine: 3.75 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 607 drawn twice, 607 never drawn, 1 unmatched, 3 without the strip. Slots deferred 0 of 2346 sent (MV-25). Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-190116-raw-pyrowave/`.*
