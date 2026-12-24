# LAT-02 — pyrowave in, raw out through OBS (20261001-174828) — before

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **13 12 10** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-174828/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2477, submitted 2477, sent 2471 \| dropped no-buffer 0, queue-full 5, slots skipped 8 \| packets 10668142, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 2.64 frames (1.43–2.85). Of it, after the frame closed: decoder wait 0.00, decode 0.59, pack 0.18.
Latency 2 in OBS → on the canvas: 1.89 frames (0.11–2.94).
Latency 3 canvas → output: 1.72 frames (1.42–7.28).
Latency 4 output → sender: 0.04 frames (0.02–2.61).
Latency 5 sender's queue: 2.92 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 10.21 frames, first packet in to first packet out.
Latency frames: 2474 read on the canvas, 171 drawn twice, 167 never drawn, 0 unmatched, 3 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-174828-pyrowave-raw/`.*
