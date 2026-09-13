# CLAUDE.md — lunalux-obs

The GPLv2 OBS plugin for LunaLux 2110. Its own repo so the copyleft
boundary is a repo boundary (ADR 0003).

## Hard rules
- **GPLv2-or-later** for everything here. It links libobs (GPL).
- **Consume lunalux-engine crates under the MIT arm only.** Apache-2.0 is
  not GPLv2-compatible. Any new dependency must offer an MIT (or otherwise
  GPLv2-compatible) arm; check at PR time and keep `NOTICE` true.
- **No AI attribution in git** — no `Co-Authored-By: Claude`, no "Generated
  with Claude Code". Project policy across all LunaLux repos.
- **Do not distribute a binary publicly while this repo is private** — a
  public binary entitles recipients to source. Repo opens with the first
  public release, together.
- The engine's C ABI (the plugin's only door into LunaLux) lives in
  `lunalux-engine` (permissive), not here.

## Orientation
- The design is `lunalux-engine/research/obs-integration.md` (O-01 recon)
  for the source itself, and `lunalux-engine/research/nmos-shared-node.md`
  (N-01 recon) + ADR 0022 for how it joins this machine's NMOS node.
- The briefs are `lunalux-meta/workflow/task-briefs/O-02-*.md` (the source)
  and `N-03-*.md` (the node service and self-registration).
- Two acceptance scripts, both unattended and both restoring what they
  touch: `scripts/acceptance.sh` (the pixel path) and
  `scripts/nmos-acceptance.sh` (the NMOS path). Run them against a new OBS
  major — libobs has no stable ABI across them.
