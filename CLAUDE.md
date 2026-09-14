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
- The briefs are `lunalux-meta/workflow/task-briefs/O-02-*.md` (the source),
  `N-03-*.md` (the node service and self-registration) and `O-03-*.md` (the
  output).
- Three acceptance scripts, all unattended and all restoring what they
  touch: `scripts/acceptance.sh` (the pixel path in),
  `scripts/nmos-acceptance.sh` (the NMOS path) and
  `scripts/output-acceptance.sh` (the pixel and audio paths out, plus IS-05
  on both essences and the senders' lifecycle). Run them against a new OBS
  major — libobs has no stable ABI across them.

## Three things about the output that are not obvious
- **OBS gives an output no user interface of its own.** The settings panel
  is a hidden *source* type whose properties are the output's, opened from
  the Tools menu with `obs_frontend_open_source_properties`. It is the only
  Qt-free way to get a native panel; see the comment on
  `lunalux_output_settings_info`.
- **`obs_output_end_data_capture` is asynchronous.** A frame can still be
  inside `raw_video` when `stop` returns, so the sender handle is guarded by
  a mutex. Removing it would be a use-after-free at 60 Hz that only shows up
  under load.
- **One transmission, two advertised senders.** The audio is an essence of
  the same engine sender session as the video, because that is what makes
  the two RTP timelines functions of one epoch; NMOS gets two IS-04 senders
  with a single-essence transport file each. The cost is that changing what
  the transmission carries means restarting it, video included. See
  decision 6 in `src/lunalux-output.c`.
