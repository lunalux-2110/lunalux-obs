# LAT-02 — raw in, pyrowave out through OBS (20261002-192633) — OBS-20 sweep: queued

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 3 5** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-390-g2080b51 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2477, submitted 2477, sent 2472 \| dropped no-buffer 0, queue-full 5, slots skipped 2 \| packets 824142, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.86 frames (1.20–2.08). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.53 frames (1.34–4.28).
Latency 4 output → sender: 0.04 frames (0.03–1.22).
Latency 5 sender's queue: 0.16 frames.
Latency 6 taken → slot: 1.00 frames. Of it, encode 0.33 and unpack 0.00.
Latency total on this machine: 4.59 frames, first packet in to first packet out.
Latency frames: 2473 read on the canvas, 2 drawn twice, 2 never drawn, 3 unmatched, 4 without the strip. Slots deferred 1 of 2472 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-192633-raw-pyrowave/`.*
