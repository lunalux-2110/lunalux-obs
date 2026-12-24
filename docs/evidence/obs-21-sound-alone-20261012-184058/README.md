# OBS-21 — the output's sound through Send video on → off → on → off (20261012-184058)

`scripts/obs21-sound-alone.sh --ref none --wall lab-brat` on prawnstar, plugin
`task/OBS-21-sound-alone` on 641aa05. OBS 1920x1080@60 sends a tone and bars,
raw, Low, live take, SDI embed (16 ch / 125 µs), on en5 to a scratch group
(239.21.99.21). It uses the machine's own LunaLux, PTP locked, domain 127, on an
arbitrary timescale. A pattern starts exactly as a Settings pattern row does
(`lunalux-pattern bars --ptp --no-nmos`, 239.21.99.22). Send video is switched
every ~8 s through the test hook, as a panel edit while sending.

No converter reference: both converters' IS-05 senders were `master_enable:
false` (read, not changed), so timestamps are compared run to run on this Mac's
capture clock, and against the pictures on the PTP timescale.

## The wire (`wire.txt`)

| run | carries | SSRC | first seq | src port | silent before | timestamps vs run 1 |
|---|---|---|---|---|---|---|
| 1 | picture and sound | 459ea050 | 17822 | 59707 | — | 0 |
| 2 | sound alone | 459ea050 | 17822 | 61040 | 32 ms | +0.40 ms |
| 3 | picture and sound | 459ea050 | 17822 | 57190 | 334 ms | +0.24 ms |
| 4 | sound alone | 459ea050 | 17822 | 56543 | 33 ms | +0.55 ms |

Every run: PT 97, 300-byte payload, 6 ticks a packet, 125.0 µs apart.
The m=audio section of the description is identical in all four (`sdp-audio.txt`).

**The sound alone is the same stream as the sound beside a picture.** Same
SSRC, same shape, and the timestamps run straight through every restart.
Two things change at every restart, in either direction: the sequence number
starts again at 17822 (the SSRC's top half), and the source port is new.
(Run 1 is marked `-`: OBS was sending before the first mark was written.)

## The pictures against the sound (`clocks.txt`)

Each stream's RTP timestamp as PTP seconds, less arrival, median over 2.5 s.

| phase | OBS picture | pattern picture |
|---|---|---|
| A picture and sound | −7.84 ms | −7.87 ms |
| B sound alone | — | −8.08 ms |
| C picture and sound | −7.85 ms | −7.78 ms |
| D sound alone | — | −8.15 ms |

A pattern under the sound alone is timed the way OBS's own picture is,
to within 0.3 ms. (−8 ms is a frame's packets spreading over its period
after its timestamp; the sound is stamped as it leaves.)

## A LunaLux receiver (`wall.txt`)

lab-brat's wall, Tile 1 = the pattern, Tile 1/Audio = OBS's sound, routed over
lab-brat's IS-05 and put back to idle afterwards. The tile's sound kept
arriving through all four phases: 1,933 → 62,691 → 121,515 → 242,606 packets,
about 8,000 a second throughout.

Its `lost` counter climbs at a restart by exactly the sequence number's forward
jump: 0 at B (backwards 495), 3,156 at C, 7,405 after D. Nothing was lost on
the wire. The counter is counting the restart.

## Details (`details-lipsync.txt`)

The new last line, read at the end of each phase with a picture:

- A: the picture waits 2 frames (33 ms). The sound leaves 4 ms late.
- C: the picture waits 0 frames. The sound leaves 10 ms late.

The two starts differ because libobs's own audio buffering differed (73 vs 47 ms).
`gaps` per transmission: 0, 0, 5, 2. They are start-up priming, in both modes alike.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-21-sound-alone-20261012-184058/`.*
