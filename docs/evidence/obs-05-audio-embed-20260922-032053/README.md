# OBS-05 machine half — the clock and the shape, through a real OBS

**prawnstar (M4 Mac), OBS Studio 32.2.2, en5 → grandmaster
`7C-2E-0D-FF-FE-1B-A4-74` on domain 127, 2026-09-22. All steps PASS.**

Produced by `scripts/obs05-embed-acceptance.sh`, which drives a real OBS
with its own scene collection and profile and puts the user's OBS
configuration back on exit.

## Why these two things and no others

The 2026-09-20 and 2026-09-21 bench days measured *both* reasons a
Blackmagic converter refuses audio, and neither alone is sufficient:

1. **A free-running clock is refused outright.** The box will not embed
   audio from a sender declaring `ts-refclk:localmac`.
2. **The wrong shape is accepted and then ignored.** It advertises
   2ch/1 ms in its NMOS capabilities, answers `200` to that carve, and
   embeds nothing. It embeds only its native 16 channels at 125 µs.

Both are things the SDP says, so both are checkable without a converter
in the room. Whether it then *embeds* is the owner's ears —
`scripts/obs05-embed-check.sh`.

| # | File | The finding |
|---|---|---|
| 01 | `01-ptp-off-standard.sdp` | **PTP off, standard carve.** `ts-refclk:localmac`, `L24/48000/2`, `a=ptime:1`. The plugin ran no follower of its own and claimed no clock it did not have (ADR 0030 §1). |
| 02 | `02-ptp-off-embed.sdp` | **PTP off, embed carve.** `L24/48000/16` at `a=ptime:0.125`, and still `localmac` — choosing a shape does not invent a clock. |
| 03 | `03-ptp-status.json` | The machine's PTP service, locked to the bench grandmaster on domain 127. |
| 04 | `04-ptp-locked-embed.sdp` | **Both halves together** — the recipe the converter needs: `a=ts-refclk:ptp=IEEE1588-2008:7C-2E-0D-FF-FE-1B-A4-74:127`, `a=mediaclk:direct=0`, `a=rtpmap:97 L24/48000/16`, `a=ptime:0.125`. The grandmaster named is the one the service actually found, not one this plugin went looking for. |

## What else was run

- **`scripts/output-acceptance.sh`: green**, all 13 criteria — both
  essences routable and distinct, IS-05 start/stop, pixel-verified round
  trip, A/V skew in tolerance, audio switched off on its own, `kill -9`
  leaving no ghost, Bench-absent degradation, and the licence boundary.
  Nothing OBS-05 added regressed it.
- **`scripts/license-check.sh`: PASS.** `lunalux-ptp-clock` entered the
  linked closure and is MIT-armed, so `NOTICE`'s claim still holds
  (ADR 0003 — the GPLv2 boundary is the whole reason this repo is
  separate).
- **The plugin's own tests: 3/3**, including `audio-fan`, which pins the
  carve's mapping.
- **The engine gate: 2073/2073.**

## What this does not show

Whether the converter embeds it. That needs an SDI monitor and a person,
and it is deliberately not something a session sits on live hardware for.
`scripts/obs05-embed-check.sh` sets it all up, checks both halves of the
recipe before it wastes anybody's time, patches the converter, prints a
table to fill in, and holds until Ctrl-C.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-05-audio-embed-20260922-032053/`.*
