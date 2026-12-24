# LAT-02 — raw in, pyrowave out through OBS (20261001-175848) — after, but LUNALUX_OBS_SOURCE_PULL_ON_TICK=1

Pattern on the-brain, OBS on prawnstar, wall on lab-brat. 1920x1080@60.
OBS environment: LUNALUX_OBS_SOURCE_PULL_ON_TICK=1

| | |
|---|---|
| **frames behind the pattern, wall (three looks)** | **6 5 7** |
| plugin | [lunalux] TEST: a settings file at /Users/engineer/Desktop/Project 2110/worktrees/LAT-02-obs/build/lat02-20261001-175848/apply.json will be applied as a panel edit (LUNALUX_OBS_TEST_SETTINGS). Unset it for real use. |
| the OBS sender's own account | transmission ended: frames from OBS 2471, submitted 2471, sent 2469 \| dropped no-buffer 0, queue-full 2, slots skipped 0 \| packets 824085, late 0 (worst 0 ns), blocked 0 |

OBS's budget for the same frames:

```
Latency budget, in frames of 16.67 ms (LAT-02):
Latency 1 first packet → in OBS: 1.21 frames (0.98–2.13). Of it, the engine's reassembly: 0.99.
Latency 2 in OBS → on the canvas: 0.87 frames (0.32–0.95).
Latency 3 canvas → output: 1.53 frames (1.38–3.25).
Latency 4 output → sender: 0.04 frames (0.03–0.38).
Latency 5 sender's queue: 0.17 frames.
Latency 6 taken → slot: 1.00 frames. Of it, encode 0.38 and unpack 0.00.
Latency total on this machine: 4.82 frames, first packet in to first packet out.
Latency frames: 2469 read on the canvas, 538 drawn twice, 538 never drawn, 0 unmatched, 2 without the strip. Slots deferred 1 of 2469 sent (MV-25).
```

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/lat-02-20261001-175848-raw-pyrowave/`.*
