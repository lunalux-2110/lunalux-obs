# LAT-02 — raw in, raw out through OBS (20261002-191844) — OBS-20 sweep: live room 12 ms

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_LIVE_ROOM_MS=12

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 4 3** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-390-g2080b51 (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2476, submitted 2476, sent 2451 \| dropped no-buffer 0, queue-full 9, slots skipped 9 \| packets 10588361, late 1 (worst 1000207 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.26 frames (0.98–2.17). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.64 frames (1.43–4.40).
Latency 4 output → sender: 0.03 frames (0.02–0.42).
Latency 5 sender's queue: 0.77 frames.
Latency 6 taken → slot: 0.04 frames.
Latency total on this machine: 3.76 frames, first packet in to first packet out.
Latency frames: 2472 read on the canvas, 604 drawn twice, 605 never drawn, 1 unmatched, 4 without the strip. Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-191844-raw-raw/`.*
