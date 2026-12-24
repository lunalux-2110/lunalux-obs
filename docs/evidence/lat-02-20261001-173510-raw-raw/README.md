# LAT-02 — raw in, raw out through OBS (20261001-173510) — first light

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **-138521 -138005 -137486** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-173510/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2472, submitted 2472, sent 2461 \| dropped no-buffer 0, queue-full 9, slots skipped 12 \| packets 10626583, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.79 frames (1.13–1.98). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 2.50 frames (0.91–2.95).
Latency 3 canvas → output: 1.69 frames (1.34–11.79).
Latency 4 output → sender: 0.04 frames (0.02–0.43).
Latency 5 sender's queue: 3.22 frames.
Latency 6 taken → slot: 1.00 frames.
Latency total on this machine: 10.25 frames, first packet in to first packet out.
Latency frames: 2468 read on the canvas, 590 drawn twice, 10 never drawn, 0 unmatched, 4 without the strip.
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-173510-raw-raw/`.*
