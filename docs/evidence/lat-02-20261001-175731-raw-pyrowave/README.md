# LAT-02 — raw in, pyrowave out through OBS (20261001-175731) — after, but LUNALUX_OBS_SOURCE_BUFFERED=1

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_SOURCE_BUFFERED=1

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **5 7 6** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-175731/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2476, submitted 2476, sent 2472 \| dropped no-buffer 0, queue-full 4, slots skipped 2 \| packets 823658, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.38 frames (1.24–1.84). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.87 frames (0.00–0.95).
Latency 3 canvas → output: 1.68 frames (1.48–5.01).
Latency 4 output → sender: 0.05 frames (0.03–0.52).
Latency 5 sender's queue: 0.58 frames.
Latency 6 taken → slot: 1.00 frames. Of it, encode 0.34 and unpack 0.00.
Latency total on this machine: 5.56 frames, first packet in to first packet out.
Latency frames: 2471 read on the canvas, 1 drawn twice, 1 never drawn, 0 unmatched, 5 without the strip. Slots deferred 2 of 2472 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-175731-raw-pyrowave/`.*
