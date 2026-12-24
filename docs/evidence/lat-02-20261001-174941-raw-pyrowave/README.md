# LAT-02 — raw in, pyrowave out through OBS (20261001-174941) — before

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **11 12 11** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-174941/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2474, submitted 2474, sent 2470 \| dropped no-buffer 0, queue-full 2, slots skipped 3 \| packets 824276, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.91 frames (1.33–2.03). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 1.88 frames (1.77–2.48).
Latency 3 canvas → output: 1.67 frames (1.38–7.16).
Latency 4 output → sender: 0.08 frames (0.03–0.37).
Latency 5 sender's queue: 3.28 frames.
Latency 6 taken → slot: 1.00 frames. Of it, encode 0.44 and unpack 0.00.
Latency total on this machine: 9.83 frames, first packet in to first packet out.
Latency frames: 2472 read on the canvas, 1 drawn twice, 1 never drawn, 0 unmatched, 2 without the strip. Slots deferred 2 of 2470 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-174941-raw-pyrowave/`.*
