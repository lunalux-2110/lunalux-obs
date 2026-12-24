# Evidence

Pictures and counters from acceptance runs, committed so a milestone has
something on file that a reader can look at rather than take on trust.
Each one names the run it came from and the machine it ran on.

## `o-03-received-from-obs.png` (picture in `lunalux-evidence`)

O-03's round trip, **received off the wire**: OBS was showing SMPTE bars on
a 1280x720 canvas at 30 fps, the LunaLux output sent that canvas as an
ST 2110-20 flow to `127.0.0.1`, and `lunalux-probe` wrote this PNG from the
frames it reassembled. Nothing of OBS's is in the picture path after the
repack — this is what a receiver anywhere on the network would have seen.

The run that produced it (`scripts/output-acceptance.sh`, dev Mac, OBS
32.2.2, 2026-09-13) also logged what the transmission cost:

```
transmission ended: frames from OBS 301, submitted 301, sent 301 |
dropped no-buffer 0, queue-full 0, slots skipped 1 |
packets 576514, late 0 (worst 0 ns), blocked 0
```

Every frame OBS produced was packetized, nothing was dropped for want of a
buffer, and not one packet left late. The single skipped slot is the first
frame period, before OBS had produced anything — the media clock keeps its
grid rather than waiting, which is the behaviour a receiver wants.

*Raw logs and pictures: `lunalux-evidence`, `obs/docs/evidence/`.*
