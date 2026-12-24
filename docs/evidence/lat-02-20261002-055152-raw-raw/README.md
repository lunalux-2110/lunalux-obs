# LAT-02 — raw in, raw out through OBS (20261002-055152) — LAT-03 live take, pair 2

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **9 362 978** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 1379, submitted 1379, sent 1175 \| dropped no-buffer 0, queue-full 204, slots skipped 1430 \| packets 5041197, late 2926596 (worst 150006340 ns), blocked 34529 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.42 frames (0.98–7.24). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.85).
Latency 3 canvas → output: 5.51 frames (1.49–594.09).
Latency 4 output → sender: 0.09 frames (0.02–1.20).
Latency 5 sender's queue: 0.50 frames.
Latency 6 taken → slot: 0.34 frames.
Latency total on this machine: 7.85 frames, first packet in to first packet out.
Latency frames: 1379 read on the canvas, 402 drawn twice, 238 never drawn, 2 unmatched, 0 without the strip. Live take: 0 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-055152-raw-raw/`.*
