# LAT-02 — raw in, raw out through OBS (20261001-174302) — before, quiet

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **9 7 8** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-174302/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2496, submitted 2496, sent 2481 \| dropped no-buffer 0, queue-full 15, slots skipped 18 \| packets 10717962, late 23 (worst 1038191 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.76 frames (1.21–1.99). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.85 frames (0.60–1.82).
Latency 3 canvas → output: 1.84 frames (1.38–13.87).
Latency 4 output → sender: 0.05 frames (0.02–0.43).
Latency 5 sender's queue: 3.24 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 8.74 frames, first packet in to first packet out.
Latency frames: 2494 read on the canvas, 15 drawn twice, 15 never drawn, 0 unmatched, 2 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-174302-raw-raw/`.*
