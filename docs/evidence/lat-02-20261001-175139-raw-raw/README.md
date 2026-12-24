# LAT-02 — raw in, raw out through OBS (20261001-175139) — after

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **4 5 5** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-175139/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2476, submitted 2476, sent 2464 \| dropped no-buffer 0, queue-full 12, slots skipped 11 \| packets 10644522, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.77 frames (1.31–1.92). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.63 frames (1.39–6.71).
Latency 4 output → sender: 0.04 frames (0.02–2.58).
Latency 5 sender's queue: 0.82 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 5.25 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 2 drawn twice, 2 never drawn, 3 unmatched, 2 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-175139-raw-raw/`.*
