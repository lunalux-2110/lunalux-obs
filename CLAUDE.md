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
- The briefs are `lunalux-meta/workflow/task-briefs/archive/O-02-*.md` (the source),
  `N-03-*.md` (the node service and self-registration) and `O-03-*.md` (the
  output).
- Three core acceptance scripts, all unattended and all restoring what they
  touch: `scripts/acceptance.sh` (the pixel path in),
  `scripts/nmos-acceptance.sh` (the NMOS path) and
  `scripts/output-acceptance.sh` (the pixel and audio paths out, plus IS-05
  on both essences and the senders' lifecycle). Run them against a new OBS
  major — libobs has no stable ABI across them.
- `scripts/obs08-acceptance.sh` is the fresh-source check (NMOS first,
  retry, the reason said truthfully, the media-interface default, two
  sources, a pre-OBS-08 saved source). `scripts/obs08-multi-source.sh` is
  its real-network twin, with converter flows.
- `scripts/n08-acceptance.sh` is "an OBS restart keeps what is on air"
  (N-08): a routed source survives a quit, a `kill -9` and a scene
  collection switch with its route, and a deleted one is forgotten.
- **A source cannot ask OBS whether it was deleted.** Quitting and
  switching collections call `obs_source_remove` on every source too
  (`ClearSceneData`). `plugin-main.c` tells them apart from the frontend
  events around them (`ll_departure_of` in `source-state.c`): leaving keeps
  a controller's route, a deletion forgets it.
- **Every script that launches OBS uses `scripts/lib/owner-obs-config.sh`**
  (TOOL-03): `owner_config_save` before touching anything,
  `owner_config_restore` in the exit trap *after OBS has quit*, and
  `owner_output_hold_off` unless the output is the thing under test — an
  owner who left the output on would otherwise have every acceptance OBS
  send 1080p60 onto the media network. It restores obs-websocket's config,
  `global.ini`, `user.ini` and `output.json` byte for byte, and removes one
  only if the run created it: `output.json` holds the output's `nmos_key`,
  and deleting it gives the machine a new NMOS identity. Do not hand-roll
  another copy.
- `scripts/obs06-acceptance.sh` checks what is *in* the audio essence (a
  capture, per wire channel), and that the output survives a canvas change.
  `scripts/obs06-embed-check.sh` is the owner's run-and-hold at a converter.
- `scripts/obs07-acceptance.sh` is the audio clock through a real OBS: three
  45 s runs (a +77 and a -77 ppm test offset, and the real clocks), each
  checked for a break in the tone on the wire. `scripts/obs07-soak.sh` is
  the owner's any-length run; it writes `docs/evidence/obs-07-soak-*/summary.md`
  for a session to read afterwards. Precise drift figures need minutes —
  a 45 s run can only show the loop sees the offset.
- `scripts/obs09-acceptance.sh` is the source's *audio* (OBS-09): a tone
  on OBS's mixer and unbroken in OBS's own recording, and a sync-test's
  beeps on their flashes. It records QuickTime with 24-bit PCM (set in the
  run's profile) and reads it back with `obs09_analyze.swift` —
  AVFoundation, no ffmpeg. A script that records must wait for
  `GetRecordStatus` to say the recording is over before quitting OBS: an
  active output makes OBS ask on quit, and an unattended OBS hangs there.
- `scripts/obs10-acceptance.sh` is PyroWave through OBS (OBS-10): out,
  in, the node's adverts, quality against the same picture uncompressed,
  LAT-01's latency pair through OBS, a source pairing the output's own
  PyroWave and sound, and the refusal. It needs a PyroWave build
  (`--codec-dir`, default `../lunalux-codec-pyrowave/build`) and LAT-01's
  pattern and wall (`LUNALUX_LAT_ENGINE`). Everything shares one GPU on one
  Mac, so read its latency with the sender's skipped-slot count beside it.
- `scripts/obs11-acceptance.sh` is the planar path (OBS-11): the raw
  output's frames reassembled off lo0 and hashed (`obs11_frame_hash.py`;
  `--main-plugin` compares against a build of main), PyroWave before
  (`LUNALUX_OBS_CODEC_PGROUPS=1`) and after on one build, after again on an
  I444 canvas, quality, and LAT-01's latency for all three. It installs its
  own plugin build and puts back whatever was installed.
- **Codec plugins come from `~/Library/Application Support/LunaLux/codecs`**,
  or `LUNALUX_CODEC_DIR` for a run or a dev build (`codec-choice.c`). The
  output's picker lists what that directory can encode; a source advertises
  to NMOS every `video/<subtype>` it can decode, because a controller routes
  by it.
- **OBS 32 keeps the current scene collection in `user.ini`**, not
  `global.ini` — which is why the helper above restores both, or the user's
  next OBS opens an empty collection.
- **`make_scene.py` sources need `mixers` set to be heard.** A source saved
  with `mixers: 0` is on no audio track, and no output hears it.

## Three things about the source that are not obvious
- **The source's audio is placed by its first timestamp** (OBS-09). libobs
  snaps an async source's later audio blocks to contiguous unless one is
  70 ms off (`TS_SMOOTHING_THRESHOLD`), so lip-sync is set by the first
  block. The source waits (at most 2 s) for the engine's *measured* A/V
  alignment before sending any, and stamps each block with the arrival
  stamp of the video of the same instant — the stamp the video frame
  already carries. A stream with no `m=audio` is a video-only source.
- **A fresh source's defaults are a working configuration, on purpose.**
  `get_defaults` asks the engine for the machine's media interface
  (`lunalux_media_interface`). Every test before OBS-08 used a configured
  source; the unconfigured one joined on the management NIC and received
  nothing. Keep a test that creates a source with *no* settings.
- **The node client retries by itself; the source's job is to show it.**
  `watch_presence` looks once a second and redraws an open panel
  (`obs_source_update_properties`) only on a change. Without it the panel
  said what was true when it opened, which read as "never retried".

## Seven things about the output that are not obvious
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
  decision 6 in `src/lunalux-output.c`. **Compressed (PyroWave) is the
  exception**: the engine's -22 sender has no audio essence, so the sound
  leaves as an audio-only session beside it — and both stamp their RTP
  timestamps from the one clock (`rtp_from_clock`), which is what lets a
  receiver pair them by `mediaclk`. The plugin does not see the difference;
  the engine's sender handle carries both.
- **A compressed transmission that cannot keep up is stopped, not left
  dropping** (OBS-10, decision 7). Once a second the sender's thread cost
  (encode + unpack) is judged against the frame period; three seconds over
  stops the output, says why in the panel, and unticks Send.
  `LUNALUX_OBS_ENCODE_BUDGET_MS` shrinks the budget to prove the refusal on
  a machine fast enough never to need it.
- **A compressed output never hands its codec pgroups** (OBS-11). It asks
  libobs for 4:4:4 — I444 from an 8-bit canvas, P416 from a deeper one —
  and writes it through `lunalux_sender_fill_planar` straight into the
  codec's IOSurfaces (`fill_planar`, `repack.c`'s `ll_planar444_from_*`).
  libobs converts an output's frames **on the CPU** (swscale, on its video
  thread) whenever the output asks for anything but the canvas's Color
  Format, so a canvas already in I444 costs OBS nothing for this output.
  The uncompressed output is untouched: I210 in, pgroups out, and
  `obs11-acceptance.sh` hashes its frames against main's to keep it so.
  `LUNALUX_OBS_CODEC_PGROUPS=1` brings back OBS-10's path for comparison.
- **The output rebinds to OBS's video and audio on every start**
  (`obs_output_set_media` in `output_start`). Changing the canvas in Settings
  -> Video frees the old `video_t` and makes a new one. An output bound once,
  at load, then starts against freed memory: 0 frames, sometimes "Bad scale
  conversion type", until OBS restarts (OBS-06). The call looks redundant.
  It is not.
- **Audio never goes straight into the engine's ring** (OBS-07). OBS makes
  its sound on this Mac's clock and the wire takes it on the media clock;
  every block goes through `audio-drift.c` — resampled, queued, and handed
  to the ring only as far as it has room — and the loop holds the ring's
  level 20 ms above empty. Pushing a block directly would bring back the
  whole-block drops the 2026-09-23 bench logged. The loop's test
  (`test_audio_drift.c`) runs it against a model of the ring for simulated
  minutes, and is the only place two clocks can be made to disagree on
  demand; `LUNALUX_OBS_AUDIO_TEST_PPM` does the same to a real OBS.
