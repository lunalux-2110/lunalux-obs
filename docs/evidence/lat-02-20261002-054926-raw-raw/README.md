# LAT-02 — raw in, raw out through OBS (20261002-054926) — LAT-03 live take, pair 1

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 2 3** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2476, submitted 2476, sent 2433 \| dropped no-buffer 0, queue-full 43, slots skipped 46 \| packets 10510602, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.80 frames (1.32–2.01). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.60 frames (1.40–9.90).
Latency 4 output → sender: 0.03 frames (0.02–0.15).
Latency 5 sender's queue: 0.86 frames.
Latency 6 taken → slot: 0.13 frames.
Latency total on this machine: 4.42 frames, first packet in to first packet out.
Latency frames: 2473 read on the canvas, 5 drawn twice, 5 never drawn, 1 unmatched, 3 without the strip. Live take: 0 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-054926-raw-raw/`.*
