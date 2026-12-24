# LAT-02 — raw in, raw out through OBS (20261002-191957) — OBS-20 sweep: queued

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **6 3 4** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-390-g2080b51 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2479, submitted 2479, sent 2475 \| dropped no-buffer 0, queue-full 4, slots skipped 4 \| packets 10692042, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.72 frames (1.36–1.87). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.62 frames (1.32–4.58).
Latency 4 output → sender: 0.05 frames (0.02–0.26).
Latency 5 sender's queue: 0.25 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 4.64 frames, first packet in to first packet out.
Latency frames: 2477 read on the canvas, 2 drawn twice, 2 never drawn, 3 unmatched, 2 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-191957-raw-raw/`.*
