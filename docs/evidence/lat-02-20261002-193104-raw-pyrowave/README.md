# LAT-02 — raw in, pyrowave out through OBS (20261002-193104) — OBS-20: live at its room (6 ms), run 1

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **5 3 5** |
| plugin | loaded version v0.3.1-57-g9b48287, built for OBS 32.2.2, engine v0.3.1-391-g64510ae (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2474, submitted 2474, sent 2455 \| dropped no-buffer 0, queue-full 3, slots skipped 3 \| packets 819458, late 18005 (worst 7388880 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.78 frames (0.97–2.11). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.59 frames (1.35–3.41).
Latency 4 output → sender: 0.05 frames (0.03–0.31).
Latency 5 sender's queue: 0.55 frames.
Latency 6 taken → slot: 0.51 frames. Of it, encode 0.47 and unpack 0.00.
Latency total on this machine: 4.48 frames, first packet in to first packet out.
Latency frames: 2472 read on the canvas, 421 drawn twice, 421 never drawn, 1 unmatched, 2 without the strip. Slots deferred 0 of 2455 sent (MV-25). Live take: 16 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-193104-raw-pyrowave/`.*
