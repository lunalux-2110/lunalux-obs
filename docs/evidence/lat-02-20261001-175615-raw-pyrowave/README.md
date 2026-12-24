# LAT-02 — raw in, pyrowave out through OBS (20261001-175615) — after, but LUNALUX_OBS_FRAME_QUEUE=0

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_FRAME_QUEUE=0

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **5 5 6** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-175615/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2470, submitted 2470, sent 2460 \| dropped no-buffer 0, queue-full 10, slots skipped 8 \| packets 820705, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.93 frames (0.98–2.11). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.57 frames (1.36–6.39).
Latency 4 output → sender: 0.06 frames (0.03–0.67).
Latency 5 sender's queue: 1.05 frames.
Latency 6 taken → slot: 1.00 frames. Of it, encode 0.36 and unpack 0.00.
Latency total on this machine: 5.62 frames, first packet in to first packet out.
Latency frames: 2468 read on the canvas, 67 drawn twice, 67 never drawn, 1 unmatched, 2 without the strip. Slots deferred 2 of 2460 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-175615-raw-pyrowave/`.*
