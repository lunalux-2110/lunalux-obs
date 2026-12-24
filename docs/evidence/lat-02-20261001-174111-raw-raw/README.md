# LAT-02 — raw in, raw out through OBS (20261001-174111) — pattern on PTP

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **439 869 1450** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-174111/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 1124, submitted 1124, sent 1124 \| dropped no-buffer 0, queue-full 0, slots skipped 1350 \| packets 4855722, late 15 (worst 1029551 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.71 frames (1.57–2.02). Of it, the engine's reassembly: 1.00.
Latency 2 in OBS → on the canvas: 1.83 frames (1.51–1.91).
Latency 3 canvas → output: 175.00 frames (2.06–914.46).
Latency 4 output → sender: 0.21 frames (0.04–0.70).
Latency 5 sender's queue: 0.02 frames.
Latency 6 taken → slot: 0.55 frames.
Latency total on this machine: 179.32 frames, first packet in to first packet out.
Latency frames: 1124 read on the canvas, 1085 drawn twice, 1082 never drawn, 1 unmatched, 0 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-174111-raw-raw/`.*
