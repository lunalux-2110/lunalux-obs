# OBS-10 acceptance — 20260925-163504

Machine: prawnstar, Apple M2, macOS 26.6.
OBS: 32.2.2.
Canvas 1920x1080 @ 60, PyroWave at 4 bpp, everything on loopback.
Codec: `/Users/engineer/Desktop/Project 2110/lunalux-codec-pyrowave/build`.

| | |
|---|---|
| encode, 1080p60 in OBS (run E's session) | pyrowave: encode 10.45 ms a frame (worst 29.81), unpack 2.34 ms, refused by the codec 0, 150.2 Mbit/s |
| decode, 1080p60 in the OBS source (run C) | 'LunaLux In': decode 12.82 ms a frame (worst 31.34), pack 3.11 ms \| refused by the codec 0, coded units lost 0 |
| OUT quality, PyroWave vs uncompressed |   PSNR 66.00 dB, worst difference 1/255, over 1555200 samples (floor 40.0 dB): ok |
| IN quality, PyroWave vs uncompressed |   PSNR 68.57 dB, worst difference 3/255, over 1555200 samples (floor 40.0 dB): ok |
| latency through OBS, uncompressed | 7 frame(s) behind the pattern |
| latency through OBS, PyroWave | 30 frame(s) behind the pattern |
| failures | 0 |

The latency figures are one machine-read instant each (LAT-01's
`lat01-read-wall.py`); the acceptance is the owner's eyes on the pair.

Everything here shares one Mac and one GPU: the pattern, OBS compositing
1080p60, PyroWave encoding in OBS, and the wall decoding and drawing both
tiles. Read the encode and latency figures with the sender's own counters
beside them (`transmission ended` in `obs-latency-pyrowave.log`: slots
skipped, packets late) — a run whose sender skipped slots was a machine out
of GPU, and its latency reading is the queue that built, not the path.

## This run, read (added by the session)

- **Run E's 30 frames is contention, not the path.** Its sender skipped 26
  slots, dropped 12 frames queue-full and sent 21,696 of 257,220 packets
  late (worst 27.9 ms); the wall's OBS tile lost 2,745 packets on loopback.
  The run immediately before this one (same script, same machine, minutes
  earlier; its folder was replaced by this one) read **8 frames raw and 8
  frames PyroWave**, with encode 6.77 ms (worst 18.93) and 2 skipped slots.
- **The encode is the packed path's, not C-04's.** LAT-01's pattern tool on
  the same machine, same raster, same packed 4:2:2 producer, no OBS:
  unpack 2.16 ms, encode 6.61 ms (worst 17.23), 0 slots skipped, 152 Mbit/s.
  C-04's 1.77 ms is the planar 4:4:4 IOSurface path, which neither the
  pattern tool nor OBS's output uses. OBS then adds GPU contention on top.
- The owner's reading at the bench — ideally with the wall on a second
  machine, so the receiver is not competing with OBS for the GPU — is the
  latency acceptance.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-10-acceptance-20260925-163504/`.*
