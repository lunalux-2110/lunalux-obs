# LAT-02 — raw in, raw out through OBS (20261002-192951) — OBS-20: live at its room (6 ms), run 1

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 2 2** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2480, submitted 2480, sent 2424 \| dropped no-buffer 0, queue-full 40, slots skipped 40 \| packets 10471722, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.87 frames (0.97–2.13). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.67 frames (1.38–14.10).
Latency 4 output → sender: 0.04 frames (0.02–0.61).
Latency 5 sender's queue: 0.34 frames.
Latency 6 taken → slot: 0.05 frames.
Latency total on this machine: 3.97 frames, first packet in to first packet out.
Latency frames: 2477 read on the canvas, 239 drawn twice, 238 never drawn, 3 unmatched, 3 without the strip. Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-192951-raw-raw/`.*
