# LAT-02 — raw in, raw out through OBS (20261002-053137) — LAT-03 live take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **3 5 5** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2491, submitted 2491, sent 1853 \| dropped no-buffer 0, queue-full 638, slots skipped 642 \| packets 8004155, late 5918442 (worst 74002151 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.31 frames (1.11–1.94). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 2.16 frames (1.54–7.13).
Latency 4 output → sender: 0.08 frames (0.02–0.30).
Latency 5 sender's queue: 0.54 frames.
Latency 6 taken → slot: 0.30 frames.
Latency total on this machine: 4.39 frames, first packet in to first packet out.
Latency frames: 2486 read on the canvas, 3 drawn twice, 3 never drawn, 9 unmatched, 5 without the strip. Live take: 0 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-053137-raw-raw/`.*
