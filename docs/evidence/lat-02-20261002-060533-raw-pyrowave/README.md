# LAT-02 — raw in, pyrowave out through OBS (20261002-060533) — LAT-03 live take (watched start)

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **2 3 10** |
| plugin | loaded version v0.3.1-45-ge45261f, built for OBS 32.2.2, engine v0.3.1-365-g75a571a (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2475, submitted 2475, sent 2426 \| dropped no-buffer 0, queue-full 41, slots skipped 48 \| packets 809187, late 348 (worst 2769759 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.37 frames (0.98–2.17). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.67 frames (1.33–9.44).
Latency 4 output → sender: 0.04 frames (0.03–1.92).
Latency 5 sender's queue: 0.43 frames.
Latency 6 taken → slot: 0.44 frames. Of it, encode 0.34 and unpack 0.00.
Latency total on this machine: 3.95 frames, first packet in to first packet out.
Latency frames: 2473 read on the canvas, 571 drawn twice, 571 never drawn, 0 unmatched, 2 without the strip. Slots deferred 0 of 2426 sent (MV-25). Live take: 8 frames passed over for a newer one (LAT-03).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-060533-raw-pyrowave/`.*
