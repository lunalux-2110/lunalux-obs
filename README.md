# LunaLux OBS

An OBS Studio plugin for SMPTE ST 2110 — starting with a **source** that
receives a 2110-20 video stream into OBS (O-02). ARM macOS first.

## Licensing

This plugin is **GPLv2-or-later** (`LICENSE`), because it links OBS
Studio, which is GPLv2. It consumes the LunaLux engine crates
(`lunalux-stream` and its closure, from the `lunalux-engine` repo) under
the **MIT arm** of their `MIT OR Apache-2.0` offer — because Apache-2.0
is not GPLv2-compatible and MIT is. See `NOTICE`, and lunalux-meta ADR
0003 (amended 2026-09-13).

## Status

Private during development. It opens to the public when the first binary
is released — the GPL obligates source only on distribution, so a public
binary and this repo going public happen together, never a public binary
from a private repo.
