# LAT-02 — raw in, raw out through OBS (20261002-055937) — LAT-03 live take (watched start)

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 5 80** |
| plugin | loaded version v0.3.1-45-ge45261f, built for OBS 32.2.2, engine v0.3.1-365-g75a571a (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2334, submitted 2334, sent 1993 \| dropped no-buffer 0, queue-full 332, slots skipped 578 \| packets 8601576, late 2441230 (worst 219233964 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.72 frames (1.20–3.18). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.21).
Latency 3 canvas → output: 2.73 frames (1.38–208.40).
Latency 4 output → sender: 0.05 frames (0.02–2.43).
Latency 5 sender's queue: 0.53 frames.
Latency 6 taken → slot: 0.16 frames.
Latency total on this machine: 5.20 frames, first packet in to first packet out.
Latency frames: 2334 read on the canvas, 474 drawn twice, 217 never drawn, 2 unmatched, 0 without the strip. Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-055937-raw-raw/`.*
