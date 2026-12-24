# LAT-02 — raw in, pyrowave out through OBS (20261002-060651) — LAT-03 queued take (watched start)

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_TAKE=queued

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 4 5** |
| plugin | loaded version v0.3.1-45-ge45261f, built for OBS 32.2.2, engine v0.3.1-365-g75a571a (ST 2110-20 source and output, arm64 macOS) |
| the OBS sender's own account | transmission ended: frames from OBS 2475, submitted 2475, sent 2474 \| dropped no-buffer 0, queue-full 1, slots skipped 1 \| packets 825718, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.17 frames (1.09–1.40). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.53 frames (1.37–2.94).
Latency 4 output → sender: 0.04 frames (0.03–0.36).
Latency 5 sender's queue: 0.31 frames.
Latency 6 taken → slot: 1.00 frames. Of it, encode 0.18 and unpack 0.00.
Latency total on this machine: 4.06 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 0 drawn twice, 0 never drawn, 0 unmatched, 1 without the strip. Slots deferred 0 of 2474 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261002-060651-raw-pyrowave/`.*
