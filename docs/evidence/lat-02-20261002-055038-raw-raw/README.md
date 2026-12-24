# LAT-02 — raw in, raw out through OBS (20261002-055038) — LAT-03 queued take, pair 2

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **5 7 6** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2481, submitted 2481, sent 2480 \| dropped no-buffer 0, queue-full 1, slots skipped 2 \| packets 10713642, late 503344 (worst 5999504 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.71 frames (1.18–1.88). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.70 frames (1.48–3.98).
Latency 4 output → sender: 0.03 frames (0.02–0.13).
Latency 5 sender's queue: 0.49 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 4.93 frames, first packet in to first packet out.
Latency frames: 2478 read on the canvas, 36 drawn twice, 2 never drawn, 2 unmatched, 3 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-055038-raw-raw/`.*
