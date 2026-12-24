# LAT-02 — raw in, pyrowave out through OBS (20261002-060057) — LAT-03 live take (watched start)

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **87 9 3** |
| plugin | loaded version v0.3.1-45-ge45261f, built for OBS 32.2.2, engine v0.3.1-365-g75a571a (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2504, submitted 2504, sent 2325 \| dropped no-buffer 0, queue-full 171, slots skipped 173 \| packets 774807, late 750 (worst 3873152 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.47 frames (1.03–2.38). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 0.02 frames (0.00–0.86).
Latency 3 canvas → output: 6.46 frames (1.51–99.36).
Latency 4 output → sender: 0.17 frames (0.05–2.42).
Latency 5 sender's queue: 0.54 frames.
Latency 6 taken → slot: 0.67 frames. Of it, encode 0.28 and unpack 0.00.
Latency total on this machine: 9.34 frames, first packet in to first packet out.
Latency frames: 2499 read on the canvas, 1246 drawn twice, 1236 never drawn, 3 unmatched, 5 without the strip. Slots deferred 0 of 2325 sent (MV-25). Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-060057-raw-pyrowave/`.*
