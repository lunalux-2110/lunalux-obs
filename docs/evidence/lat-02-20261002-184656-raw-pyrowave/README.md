# LAT-02 — raw in, pyrowave out through OBS (20261002-184656) — OBS-20 live room 3 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=3

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **5 5 ?** |
| plugin | loaded version v0.3.1-54-g96a26c3-dirty, built for OBS 32.2.2, engine v0.3.1-389-gd7a4080 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2479, submitted 2479, sent 2454 \| dropped no-buffer 0, queue-full 17, slots skipped 22 \| packets 765547, late 362 (worst 3182980 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.18 frames (1.08–1.69). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.57 frames (1.39–3.90).
Latency 4 output → sender: 0.07 frames (0.03–0.54).
Latency 5 sender's queue: 0.80 frames.
Latency 6 taken → slot: 0.50 frames. Of it, encode 0.42 and unpack 0.00.
Latency total on this machine: 4.12 frames, first packet in to first packet out.
Latency frames: 2311 read on the canvas, 121 drawn twice, 1 never drawn, 2 unmatched, 168 without the strip. Slots deferred 0 of 2454 sent (MV-25). Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-184656-raw-pyrowave/`.*
