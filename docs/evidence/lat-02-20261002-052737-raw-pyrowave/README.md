# LAT-02 — raw in, pyrowave out through OBS (20261002-052737) — LAT-03 live take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **5 2 3** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2475, submitted 2475, sent 2434 \| dropped no-buffer 0, queue-full 41, slots skipped 45 \| packets 811737, late 380 (worst 4780101 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.69 frames (1.08–2.08). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.68 frames (1.50–3.90).
Latency 4 output → sender: 0.06 frames (0.03–0.67).
Latency 5 sender's queue: 0.43 frames.
Latency 6 taken → slot: 0.35 frames. Of it, encode 0.22 and unpack 0.00.
Latency total on this machine: 4.20 frames, first packet in to first packet out.
Latency frames: 2472 read on the canvas, 1 drawn twice, 1 never drawn, 2 unmatched, 3 without the strip. Slots deferred 0 of 2434 sent (MV-25). Live take: 0 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-052737-raw-pyrowave/`.*
