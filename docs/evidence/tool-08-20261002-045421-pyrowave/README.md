# TOOL-08 — OBS's stages beside the wall's

## OBS: `logs/obs/obs-2026-10-02T08-59-37Z.jsonl`

- **Latency**: 23 records; the last, in ms a frame: receive 36.43
- **LunaLux TOOL-08**: 22 records; the last, in ms a frame: canvas 0.00, output 38.70, handover 0.34, queue 12.77, slot 33.33, encode 1.82

## wall: `logs/multiview/multiview-tool08-20261002-045421.jsonl`

- **prawnstar · Latency**: 18 records; the last, in ms a frame: receive 32.57, upload 0.00, dispatch 0.23
- **OBS**: 18 records; the last, in ms a frame: receive 34.31, decode_wait 0.01, decode 1.47, upload 0.00, dispatch 0.11

RESULT: PASS - both run logs carry stages records
run log: writing this OBS's stages to /Users/engineer/Desktop/Project 2110/worktrees/TOOL-08-obs/build/tool08-20261002-045421/results/logs/obs/obs-2026-10-02T08-59-37Z.jsonl

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/tool-08-20261002-045421-pyrowave/`.*
