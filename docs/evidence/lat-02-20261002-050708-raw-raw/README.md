# LAT-02 — raw in, raw out through OBS (20261002-050708) — LAT-03 queued take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **3 5 524** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2188, submitted 2188, sent 1750 \| dropped no-buffer 0, queue-full 438, slots skipped 1039 \| packets 7537713, late 2181182 (worst 197820581 ns), blocked 22334 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.69 frames (1.07–9.95). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.25).
Latency 3 canvas → output: 5.60 frames (1.58–470.00).
Latency 4 output → sender: 0.08 frames (0.02–1.32).
Latency 5 sender's queue: 0.24 frames.
Latency 6 taken → slot: 0.80 frames.
Latency total on this machine: 8.41 frames, first packet in to first packet out.
Latency frames: 2188 read on the canvas, 689 drawn twice, 551 never drawn, 13 unmatched, 0 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-050708-raw-raw/`.*
