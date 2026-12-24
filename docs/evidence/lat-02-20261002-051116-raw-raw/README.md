# LAT-02 — raw in, raw out through OBS (20261002-051116) — LAT-03 queued take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **17 189 816** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 1594, submitted 1594, sent 1298 \| dropped no-buffer 0, queue-full 296, slots skipped 1239 \| packets 5543081, late 1614538 (worst 263856557 ns), blocked 63310 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.37 frames (0.73–6.42). Of it, the engine's reassembly: 1.01.
Latency 2 in OBS → on the canvas: 0.01 frames (0.00–0.90).
Latency 3 canvas → output: 22.67 frames (1.65–844.54).
Latency 4 output → sender: 0.10 frames (0.02–2.05).
Latency 5 sender's queue: 0.30 frames.
Latency 6 taken → slot: 0.82 frames.
Latency total on this machine: 25.26 frames, first packet in to first packet out.
Latency frames: 1594 read on the canvas, 1182 drawn twice, 1066 never drawn, 0 unmatched, 0 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-051116-raw-raw/`.*
