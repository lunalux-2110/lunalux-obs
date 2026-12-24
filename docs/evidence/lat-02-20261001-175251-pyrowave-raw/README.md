# LAT-02 — pyrowave in, raw out through OBS (20261001-175251) — after

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **6 7 6** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-175251/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2476, submitted 2476, sent 2474 \| dropped no-buffer 0, queue-full 2, slots skipped 2 \| packets 10687722, late 7 (worst 1000695 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 2.30 frames (1.54–2.79). Of it, after the frame closed: decoder wait 0.00, decode 0.55, pack 0.19.
Latency 2 in OBS → on the canvas: 0.00 frames (0.00–0.00).
Latency 3 canvas → output: 1.65 frames (1.42–3.33).
Latency 4 output → sender: 0.04 frames (0.02–0.25).
Latency 5 sender's queue: 0.67 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 5.66 frames, first packet in to first packet out.
Latency frames: 2473 read on the canvas, 131 drawn twice, 1 never drawn, 2 unmatched, 3 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-175251-pyrowave-raw/`.*
