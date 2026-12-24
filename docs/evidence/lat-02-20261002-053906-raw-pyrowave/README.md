# LAT-02 — raw in, pyrowave out through OBS (20261002-053906) — LAT-03 queued take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **7 5 5** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2480, submitted 2480, sent 2479 \| dropped no-buffer 0, queue-full 1, slots skipped 0 \| packets 826730, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.95 frames (1.00–2.10). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.71 frames (1.42–2.56).
Latency 4 output → sender: 0.05 frames (0.03–0.29).
Latency 5 sender's queue: 0.30 frames.
Latency 6 taken → slot: 0.99 frames. Of it, encode 0.23 and unpack 0.00.
Latency total on this machine: 5.00 frames, first packet in to first packet out.
Latency frames: 2477 read on the canvas, 3 drawn twice, 3 never drawn, 3 unmatched, 3 without the strip. Slots deferred 1 of 2479 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-053906-raw-pyrowave/`.*
