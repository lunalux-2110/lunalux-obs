# OBS-18 — Display Capture 1080p60, 45 s, standard against large

Machine: prawnstar, 26.6. Canvas 1280x720 @ 60, loopback (lo0).

| packets | OBS CPU (% of one core) | sender's counters |
|---|---|---|
| standard | 51.0 | Packets 5362887, late 98 (worst 2992612 ns) |
| large | 38.5 | Packets 758651, late 0 (worst 0 ns) |

Notes (the session's, 2026-09-30):
- Counters are the transmission's own since it (re)started, so the
  standard row includes OBS's start-up and the roughly 50 s before the
  window; "large" restarted just before its window. Read the late counts as
  an order of magnitude, the CPU as the window's.
- The packet size ratio is 8000/1208 = 6.6x, which is what the counts show.
- Loopback, no receiver: this is the sender's cost only.
