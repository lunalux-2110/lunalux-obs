# LAT-02 — raw in, raw out through OBS (20261002-055712) — LAT-03 live take (watched start)

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 3 4** |
| plugin | loaded version v0.3.1-45-ge45261f, built for OBS 32.2.2, engine v0.3.1-365-g75a571a (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2474, submitted 2474, sent 2446 \| dropped no-buffer 0, queue-full 20, slots skipped 27 \| packets 10566762, late 6 (worst 1001926 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.94 frames (0.99–2.09). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.65 frames (1.28–8.68).
Latency 4 output → sender: 0.04 frames (0.02–1.35).
Latency 5 sender's queue: 0.56 frames.
Latency 6 taken → slot: 0.05 frames.
Latency total on this machine: 4.24 frames, first packet in to first packet out.
Latency frames: 2471 read on the canvas, 250 drawn twice, 5 never drawn, 0 unmatched, 3 without the strip. Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-055712-raw-raw/`.*
