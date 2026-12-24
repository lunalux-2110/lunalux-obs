# LAT-02 — raw in, pyrowave out through OBS (20261001-175403) — after

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **6 5 3** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-175403/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2474, submitted 2474, sent 2468 \| dropped no-buffer 0, queue-full 6, slots skipped 4 \| packets 823568, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.88 frames (0.99–2.11). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.56 frames (1.35–7.80).
Latency 4 output → sender: 0.04 frames (0.03–0.31).
Latency 5 sender's queue: 0.02 frames.
Latency 6 taken → slot: 0.89 frames. Of it, encode 0.28 and unpack 0.00.
Latency total on this machine: 4.39 frames, first packet in to first packet out.
Latency frames: 2472 read on the canvas, 223 drawn twice, 223 never drawn, 1 unmatched, 2 without the strip. Slots deferred 0 of 2468 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-175403-raw-pyrowave/`.*
