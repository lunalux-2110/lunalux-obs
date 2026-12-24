# LAT-02 — raw in, pyrowave out through OBS (20261002-192352) — OBS-20 sweep: live room 8 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=8

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **3 6 5** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-390-g2080b51 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2477, submitted 2477, sent 2454 \| dropped no-buffer 0, queue-full 7, slots skipped 6 \| packets 818640, late 1086 (worst 5141858 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.93 frames (0.98–2.04). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.55 frames (1.33–3.97).
Latency 4 output → sender: 0.06 frames (0.03–0.38).
Latency 5 sender's queue: 0.78 frames.
Latency 6 taken → slot: 0.50 frames. Of it, encode 0.42 and unpack 0.00.
Latency total on this machine: 4.83 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 10 drawn twice, 10 never drawn, 0 unmatched, 3 without the strip. Slots deferred 0 of 2454 sent (MV-25). Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-192352-raw-pyrowave/`.*
