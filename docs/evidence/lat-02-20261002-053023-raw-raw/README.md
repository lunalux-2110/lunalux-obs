# LAT-02 — raw in, raw out through OBS (20261002-053023) — LAT-03 queued take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 4 4** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2480, submitted 2480, sent 2478 \| dropped no-buffer 0, queue-full 2, slots skipped 3 \| packets 10699459, late 589434 (worst 13996701 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.12 frames (1.03–1.67). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.85).
Latency 3 canvas → output: 1.68 frames (1.39–4.87).
Latency 4 output → sender: 0.04 frames (0.02–0.61).
Latency 5 sender's queue: 0.60 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 4.44 frames, first packet in to first packet out.
Latency frames: 2476 read on the canvas, 60 drawn twice, 61 never drawn, 1 unmatched, 4 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-053023-raw-raw/`.*
