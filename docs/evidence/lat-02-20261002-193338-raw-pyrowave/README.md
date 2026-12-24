# LAT-02 — raw in, pyrowave out through OBS (20261002-193338) — OBS-20: live at its room (6 ms), run 2

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **6 4 4** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2475, submitted 2475, sent 2454 \| dropped no-buffer 0, queue-full 5, slots skipped 5 \| packets 818753, late 523 (worst 7437606 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.35 frames (1.26–1.77). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.54 frames (1.35–4.61).
Latency 4 output → sender: 0.06 frames (0.03–0.20).
Latency 5 sender's queue: 0.82 frames.
Latency 6 taken → slot: 0.26 frames. Of it, encode 0.20 and unpack 0.00.
Latency total on this machine: 4.02 frames, first packet in to first packet out.
Latency frames: 2473 read on the canvas, 0 drawn twice, 0 never drawn, 2 unmatched, 2 without the strip. Slots deferred 0 of 2454 sent (MV-25). Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-193338-raw-pyrowave/`.*
