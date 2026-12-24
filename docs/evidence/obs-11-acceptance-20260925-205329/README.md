# OBS-11 acceptance — 20260925-205329

Machine: prawnstar, Apple M2, macOS 26.6.
OBS: 32.2.2.
Plugin: 270f3a3. Canvas 1920x1080 @ 60,
PyroWave at 4 bpp, a still picture with a tone, everything on loopback.

| | before (pgroups, NV12 canvas) | after (planar, NV12 canvas) | after (planar, I444 canvas) |
|---|---|---|---|
| pixels | pgroups | planar444 | planar444 |
| from | I210 | I444 | I444 |
| surface | 0 | 1 | 1 |
| pixel_ms | 0.536 ms | 0.526 ms | 0.679 ms |
| unpack_ms | 2.03 ms | 0.00 ms | 0.00 ms |
| encode_ms | 8.03 ms | 3.00 ms | 4.67 ms |
| encode_worst_ms | 14.22 ms | 9.21 ms | 8.48 ms |
| slots_skipped | 1 | 0 | 1 |
| packets_late | 242 | 62 | 50 |
| obs_lag_skipped | 0 | 0 | 0 |
| obs_cpu | 89.9 % | 50.1 % | 31.3 % |

`pixel_ms` is this output's own pass over OBS's pixels on libobs's video
thread (the pgroup pack, or the planar fill); `unpack_ms` and `encode_ms`
are the sender's thread. `obs_cpu` is OBS's whole process, percent of one core.

| quality vs the same picture raw | |
|---|---|
| before |   PSNR 66.00 dB, worst difference 1/255, over 1555200 samples (floor 40.0 dB): ok |
| after |   PSNR 58.64 dB, worst difference 1/255, over 1555200 samples (floor 40.0 dB): ok |

| latency, frames behind the pattern | |
|---|---|
| uncompressed | 6 |
| PyroWave before | 8 |
| PyroWave after | 8 |

Raw bytes, the uncompressed output's picture reassembled off lo0:
branch `frames=5 segments=4320 repeats=11680 conflicts=0 covered=1 hash=e47ea6e93763f1b4d53f971a1c7be29c6ef55c8d3a8416b635b38ee68dc65e14 `
main `frames=5 segments=4320 repeats=11680 conflicts=0 covered=1 hash=e47ea6e93763f1b4d53f971a1c7be29c6ef55c8d3a8416b635b38ee68dc65e14 `

Failures: 0.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-11-acceptance-20260925-205329/`.*
