# LAT-02 — raw in, raw out through OBS (20261001-173900) — repeat

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **7 11 11** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-173900/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2471, submitted 2471, sent 2471 \| dropped no-buffer 0, queue-full 0, slots skipped 2 \| packets 10670344, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.82 frames (1.22–1.94). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 3.71 frames (0.76–4.95).
Latency 3 canvas → output: 1.60 frames (1.38–4.65).
Latency 4 output → sender: 0.05 frames (0.02–0.37).
Latency 5 sender's queue: 1.33 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 9.50 frames, first packet in to first packet out.
Latency frames: 2468 read on the canvas, 427 drawn twice, 1 never drawn, 0 unmatched, 3 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-173900-raw-raw/`.*
