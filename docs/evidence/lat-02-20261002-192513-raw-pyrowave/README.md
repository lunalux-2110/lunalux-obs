# LAT-02 — raw in, pyrowave out through OBS (20261002-192513) — OBS-20 sweep: live room 12 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=12

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **5 2 3** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-390-g2080b51 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2475, submitted 2475, sent 2154 \| dropped no-buffer 0, queue-full 305, slots skipped 303 \| packets 718296, late 1533 (worst 3240116 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.80 frames (1.01–2.17). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.58 frames (1.36–4.00).
Latency 4 output → sender: 0.04 frames (0.03–0.31).
Latency 5 sender's queue: 0.33 frames.
Latency 6 taken → slot: 0.51 frames. Of it, encode 0.31 and unpack 0.00.
Latency total on this machine: 4.26 frames, first packet in to first packet out.
Latency frames: 2472 read on the canvas, 386 drawn twice, 385 never drawn, 3 unmatched, 3 without the strip. Slots deferred 1 of 2154 sent (MV-25). Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-192513-raw-pyrowave/`.*
