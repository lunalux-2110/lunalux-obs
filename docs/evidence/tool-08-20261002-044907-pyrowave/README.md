# TOOL-08 — OBS's stages beside the wall's

## OBS: `logs/obs/obs-2026-10-02T08-50-00Z.jsonl`

- **Latency**: 23 records; the last, in ms a frame: receive 49.11
- **LunaLux TOOL-08**: 22 records; the last, in ms a frame: output 5873.65, handover 9.03, queue 0.01, slot 15.85, encode 5.04

## wall: `logs/multiview/multiview-tool08-20261002-044907.jsonl`

- **prawnstar · Latency**: 17 records; the last, in ms a frame: receive 38.24, upload 0.19, dispatch 6.52
- **OBS**: 17 records; the last, in ms a frame: receive 61.98, decode_wait 0.01, decode 11.73, upload 0.00, dispatch 1.21

RESULT: PASS - both run logs carry stages records
run log: writing this OBS's stages to /Users/engineer/Desktop/Project 2110/worktrees/TOOL-08-obs/build/tool08-20261002-044907/results/logs/obs/obs-2026-10-02T08-50-00Z.jsonl

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/tool-08-20261002-044907-pyrowave/`.*
