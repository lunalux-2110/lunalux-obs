# LAT-02 — raw in, raw out through OBS (20261002-051636) — LAT-03 live take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 328 686** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 1346, submitted 1346, sent 1274 \| dropped no-buffer 0, queue-full 72, slots skipped 1264 \| packets 5503723, late 1166354 (worst 29996914 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.44 frames (1.05–2.65). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.01 frames (0.00–0.91).
Latency 3 canvas → output: 7.62 frames (1.50–708.31).
Latency 4 output → sender: 0.07 frames (0.02–1.47).
Latency 5 sender's queue: 0.44 frames.
Latency 6 taken → slot: 0.26 frames.
Latency total on this machine: 9.84 frames, first packet in to first packet out.
Latency frames: 1346 read on the canvas, 578 drawn twice, 268 never drawn, 3 unmatched, 0 without the strip. Live take: 0 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-051636-raw-raw/`.*
