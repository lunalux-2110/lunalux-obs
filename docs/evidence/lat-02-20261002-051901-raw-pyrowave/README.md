# LAT-02 — raw in, pyrowave out through OBS (20261002-051901) — LAT-03 queued take

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 32 262** |
| plugin | loaded version v0.3.1-43-g29b5f09-dirty, built for OBS 32.2.2, engine v0.3.1-363-g1b03b3f (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2148, submitted 2148, sent 2131 \| dropped no-buffer 0, queue-full 17, slots skipped 159 \| packets 708266, late 52 (worst 2293904 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.62 frames (1.17–2.07). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 5.61 frames (1.55–328.90).
Latency 4 output → sender: 0.08 frames (0.03–0.58).
Latency 5 sender's queue: 0.25 frames.
Latency 6 taken → slot: 0.92 frames. Of it, encode 0.30 and unpack 0.00.
Latency total on this machine: 8.49 frames, first packet in to first packet out.
Latency frames: 2148 read on the canvas, 739 drawn twice, 712 never drawn, 2 unmatched, 0 without the strip. Slots deferred 209 of 2131 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-051901-raw-pyrowave/`.*
