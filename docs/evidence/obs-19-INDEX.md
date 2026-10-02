# OBS-19 — lip-sync through the OBS output, the runs

Every run is `scripts/obs19-output-sync.sh`: `pattern sync-test` on
the-brain (`--ptp`) into a LunaLux source in OBS on prawnstar, OBS's LunaLux
output (raw 1080p60, 2 ch 2110-30) at one or more margins, and
`probe live --sync-test` on lab-brat for 30 s a margin unless stated.
Positive: the sound is late. One frame is 16.7 ms. Each folder has its
README (the table), the reader's log and JSONL per margin, OBS's log per
margin, and `machines.txt`.

## Before any fix

| run | what | Low | Normal | High |
|---|---|---|---|---|
| `20261001-204852` | main, video queue 1 | +92.0 / +93.1 | +131.8 / +133.2 | +222.5 / +224.1 |
| `20261001-205125` | main, `LUNALUX_OBS_FRAME_QUEUE=4` (busy Mac) | +14.9 / +14.5 | +72.5 / +73.7 | +130.9 / +135.7 |

By RTP timestamp / by arrival, medians.

## Finding where it came from

| run | what it showed |
|---|---|
| `205425` | the output's own `Lip-sync:` line: by OBS's timestamps the output adds only ~+15 ms at Low; the rest is upstream of it |
| `205850` | the source's first audio block reaches libobs 15.8 ms after its instant |
| `210214` | `--pattern-on local` (OBS-09's loopback): the same, so not the network source |
| `210439` | diagnostic build: inside OBS the beep sits −5 ms on its flash, then **slips +42.7 ms** (two libobs mix ticks) mid-run |
| `210855` | the source stamps its sound on OBS's clock for its picture's show time: +51.7 steady, one +21 slip |
| `211400` | diagnostic build (OBS stalled): the source's stamps are right; the raw output's stamps match them |
| `211641` | diagnostic build, libobs's mix tapped directly: stamps right; libobs's buffering grew 64 ms mid-run |

Runs `210439`–`211641` carried temporary diagnostics, since removed.

## The fix, as it was built

| run | what | Low | Normal | High |
|---|---|---|---|---|
| `212648` | + the picture waits for its sound | +39.2 | +73.1 | +49.3 |
| `213738` | + the sender's audio lead counted (Spotlight indexing) | +21.7 | +42.8 | (OBS stalled) |
| `214209` | + the source's sound on its own thread (load 10–13) | noise | noise | (OBS stalled) |
| `214602` | + the wait's estimates set outliers aside | **−2.2 / −0.4** | +0.4 / +2.4 (9 pairs, then OBS stalled) | (OBS stalled) |
| `214853` | comparison: `LUNALUX_OBS_LIPSYNC_HOLD=0` | — | +107.1 / +108.2 | (OBS stalled) |

"OBS stalled": OBS's video thread delivered frames seconds late (`Lip-sync:`
line's picture age of 1–1.5 s, a thousand slots skipped) while Spotlight
indexed this Mac — with the wait off as well as on.

## After

| run | Low | Normal | High |
|---|---|---|---|
| `20261001-220129` | **+7.9 / +9.6** (−9.1 to +9.2) | **−1.6 / −0.2** (−2.7 to +4.6) | **+4.1 / +5.6** (−11.6 to +10.1) |

30 of 30 paired at each margin, Spotlight quiet. The picture waited 3,
5–6 and 10–11 frames.
