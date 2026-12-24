# LAT-02 — raw in, raw out through OBS (20261002-055825) — LAT-03 queued take (watched start)

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **6 6 4** |
| plugin | loaded version v0.3.1-45-ge45261f, built for OBS 32.2.2, engine v0.3.1-365-g75a571a (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2478, submitted 2478, sent 2477 \| dropped no-buffer 0, queue-full 1, slots skipped 1 \| packets 10700682, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.56 frames (1.09–2.03). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.58 frames (1.39–2.64).
Latency 4 output → sender: 0.03 frames (0.02–0.14).
Latency 5 sender's queue: 0.08 frames.
Latency 6 taken → slot: 0.90 frames.
Latency total on this machine: 4.15 frames, first packet in to first packet out.
Latency frames: 2475 read on the canvas, 31 drawn twice, 1 never drawn, 2 unmatched, 3 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-055825-raw-raw/`.*
