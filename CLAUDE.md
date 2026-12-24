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
  `global.ini`, `user.ini`, `output.json` and `output.json.bak` byte for
  byte, and removes one only if the run created it: `output.json` holds the
  output's `nmos_key`, and deleting it gives the machine a new NMOS
  identity. The `.bak` is there because the plugin saves the way libobs
  does (the old file becomes the `.bak`) and *loads* the `.bak` when
  `output.json` is missing or unreadable (TOOL-04). Do not hand-roll
  another copy, and do not delete the `.bak` in a script's own cleanup:
  that runs after the restore. Every one of these scripts traps
  `EXIT INT TERM HUP QUIT`; without `HUP`, a dropped SSH session skips the
  restore. **The trap handler must end in `exit`.** One that returns lets
  the script carry on after a signal: a TERMed `obs07-acceptance.sh`
  restored, then launched OBS twice more over the owner's configuration
  with nothing left to restore it (TOOL-04).
  `scripts/lib/test-owner-obs-config.sh` tests the helper, and checks both
  rules over every script.
- `scripts/obs06-acceptance.sh` checks what is *in* the audio essence (a
  capture, per wire channel), and that the output survives a canvas change.
  `scripts/obs06-embed-check.sh` is the owner's run-and-hold at a converter.
- `scripts/obs07-acceptance.sh` is the audio clock through a real OBS: three
  45 s runs (a +77 and a -77 ppm test offset, and the real clocks), each
  checked for a break in the tone on the wire. `scripts/obs07-soak.sh` is
  the owner's any-length run; it writes `docs/evidence/obs-07-soak-*/summary.md`
  for a session to read afterwards. Precise drift figures need minutes.
  The loop's period is 90 s and its integral is held off for 20 s, so a
  45 s run checks only the *sign* of the loop's correction. The figure,
  the loop's estimate against the measured drift, is in the soak's
  summary (TOOL-04). Do not put a ppm threshold back into the 45 s runs.
- `scripts/obs09-acceptance.sh` is the source's *audio* (OBS-09): a tone
  on OBS's mixer and unbroken in OBS's own recording, and a sync-test's
  beeps on their flashes. It records QuickTime with 24-bit PCM (set in the
  run's profile) and reads it back with `obs09_analyze.swift` —
  AVFoundation, no ffmpeg. A script that records must wait for
  `GetRecordStatus` to say the recording is over before quitting OBS: an
  active output makes OBS ask on quit, and an unattended OBS hangs there.
- `scripts/n10-acceptance.sh` is the source's sound routed over NMOS
  (N-10): a stand-in converter's `SDI 1` and `SDI 1/Audio` on the node,
  patched from Bench's Connections API (the sound follows the picture),
  the beeps on their flashes in OBS's recording, the sound unpatched and
  patched alone, and a Bench restart, an OBS restart and a deletion each
  applied to both receivers. Run it with `LUNALUX_ENGINE` pointing at the
  engine the plugin was built against.
- `scripts/obs10-acceptance.sh` is PyroWave through OBS (OBS-10): out,
  in, the node's adverts, quality against the same picture uncompressed,
  LAT-01's latency pair through OBS, a source pairing the output's own
  PyroWave and sound, and the refusal. It needs a PyroWave build
  (`--codec-dir`, default `../lunalux-codec-pyrowave/build`) and LAT-01's
  pattern and wall (`LUNALUX_LAT_ENGINE`). Everything shares one GPU on one
  Mac, so read its latency with the sender's skipped-slot count beside it.
- **Which machine is "Mac A", "Mac B" and "the Linux box"** is the engine's
  `scripts/fleet.env` (template `scripts/fleet.env.example`); the bench is
  described once, in the engine's `docs/bench.md`. Scripts here read it via
  `scripts/lib/fleet.sh`.
- `scripts/lat02-budget.sh` is OBS's latency, machine to machine (LAT-02):
  the latency pattern on the Linux box (`--ptp`: without it the Linux box's pattern
  skipped slots), OBS here, a `latency-pair` wall on Mac B in a held ssh
  session, three snapshot looks read by the engine's `lat01-read-wall.py`,
  and OBS's own budget beside them. It takes the machine's gate lock and
  waits for no cargo/rustc, because a build beside OBS wrecks the numbers.
  `--env NAME=VALUE` is how one cut is switched off for comparison
  (`LUNALUX_OBS_FRAME_QUEUE`, `LUNALUX_OBS_SOURCE_BUFFERED`,
  `LUNALUX_OBS_SOURCE_PULL_ON_TICK`, LAT-03's `LUNALUX_OBS_TAKE=queued`).
  The quiet-machine wait is the engine's `scripts/lib-quiet-mac.sh` (OBS-20):
  no build, no test binary, Spotlight settled, said every 30 s. `obs10-latency-look.sh --wall-on
  Mac B [--pattern-on the Linux box]` is the same for a person's eyes.
- `scripts/obs19-output-sync.sh` is lip-sync through the output, by
  content, machine to machine (OBS-19): `pattern sync-test` on the Linux box
  into this Mac's source, the output with its sound at each margin, and
  the engine's `probe live --sync-test` on Mac B pairing every flash
  with its beep, by RTP timestamp and by arrival. The reader is this
  engine worktree's own release probe, copied to a scratch folder there.
  `--pattern-on local` is OBS-09's loopback arrangement; `--env` as in
  LAT-02's (`LUNALUX_OBS_LIPSYNC_HOLD=0` is the comparison run,
  `LUNALUX_OBS_AUDIO_FROM_RAW=1` the sound through libobs's raw output).
  `--out pyrowave` reads the flash off the decoded picture (OBS-20);
  `--low-latency-audio` turns on OBS's Low-latency audio buffering mode for
  the run (`scripts/lib/obs-low-latency-audio.sh`). It holds
  the gate lock here and on the Linux box. Each run's `obs-<margin>.log` has
  the output's own `Lip-sync:` line: how old each essence is on OBS's clock
  when libobs hands it over, how long each then waits, and the picture's
  wait for its sound. `output-acceptance.sh`'s skew compares stamps with
  stamps and cannot see any of this.
- **The latency budget is in Details, a report and the log** (LAT-02,
  `latency-trace.c`): the source reads LAT-01's strip off every frame it
  hands OBS, the output off every canvas frame, and each stage — first
  packet → in OBS → canvas → output → sender's queue → slot — is one line,
  in frames, every one starting `Latency`. It only measures when the
  pattern fills the canvas at its own size. The source's first-packet stamp
  is put on OBS's clock with `lunalux_engine_now_ns`.
- **OBS writes its stages to a run log** (TOOL-08, `runlog.c`): while the
  machine's logging switch (`bench.logging`) is on — a thread asks
  `lunalux_log_wanted` every 2 s; `LUNALUX_OBS_LOG=1|0` overrides — the
  engine's run log is open at `<results>/logs/obs/obs-<stamp>.jsonl`, and
  each source and the output write one `stages` record a second
  (`ll_source_stages`, `ll_output_stages` in `latency-trace.c`) in the
  engine's one vocabulary: `receive` (+ `decode_wait`, `decode`) for a
  source; `canvas`, `output`, `handover`, `queue`, `slot` (+ `encode`) for
  the output. Only `canvas` needs the strip. Bench's Timing page draws them
  beside the wall's. `scripts/tool08-run-log.sh` is the loopback check
  (scratch settings, gate lock, plugin and OBS config put back).
- `scripts/obs11-acceptance.sh` is the planar path (OBS-11): the raw
  output's frames reassembled off lo0 and hashed (`obs11_frame_hash.py`;
  `--main-plugin` compares against a build of main), PyroWave before
  (`LUNALUX_OBS_CODEC_PGROUPS=1`) and after on one build, after again on an
  I444 canvas, quality, and LAT-01's latency for all three. It installs its
  own plugin build and puts back whatever was installed.
- `scripts/obs13-acceptance.sh` is "the node advertises what the wire
  carries" (OBS-13): one OBS launch in which settings are changed *while
  sending* — a destination (pending, no restart), the Picture to PyroWave
  (a restart; the node sampled at 20 Hz through it), a rate, the name
  (live), Audio off, and a panel edit over a controller's transmission.
  It changes a running OBS's settings through the plugin's test hook,
  `LUNALUX_OBS_TEST_SETTINGS` (a JSON file applied as a panel edit, after
  which the plugin logs what the panel says) — the panel is a private
  source obs-websocket cannot reach, and `output.json` is read only at
  launch. It installs its own plugin build and puts back whatever was
  installed.
- `scripts/obs14-acceptance.sh` is the panel and the source's size
  (OBS-14): `Save report…` pressed through the test hook
  (`"test_save_report": true` in the `LUNALUX_OBS_TEST_SETTINGS` file,
  which saves without showing Finder and logs the path), its four lines
  grepped while sending, pending and stopped; a fresh source the canvas's
  size, one that received keeping its stream's size through a stop and a
  canvas change, and that size in the scene collection after a quit.
- **Every panel is sections** (OBS-17, the owner's layout): the output has
  Start and Stop on top, outside any group, then **Status** (read, never
  edited: output status, the restart note, format, interface, Pending only
  when a change waits — with *Restart now* under it — and the versions in
  one line, a mismatch in red), then **Video**, **Audio**, **Stream
  destination**, and **Debug**, collapsed, holding Details and
  `Save report…`. The source: Status, Stream, Audio, Debug. Groups are
  `OBS_GROUP_NORMAL` (OBS's lighter rectangles); Debug is a checkable group
  whose content is *hidden* when unticked (Qt only greys it) — `panel.c`.
  Status comes from `output_top` / `source_top`; everything else goes in
  `details_text` / `source_details`. A new line goes in Debug unless it
  answers sending?, what?, where? or pending?. `ll_panel_text` is Status as
  text (Pending always said): what the test hook logs and a report
  carries. OBS draws info text as an unselectable label, so `Save report…`
  is the copy path; the report's log lines come from a handler put in
  front of OBS's at module load (`lunalux_log_capture_start`) that keeps
  every `[lunalux]` line in a ring (`report.c`).
- `scripts/obs17-acceptance.sh` is the sections, Send video / Send audio
  and a source's box through a change of raster (OBS-17). The test hook's
  `test_dump_panel` (and `test_dump_source: "<name>"`) logs a panel's
  property tree as the window draws it — groups, labels, values, hidden —
  which is how an unattended run sees the layout; `test_restart` presses
  *Restart now*; `test_open_panel` opens the window. Run it with
  `LUNALUX_ENGINE` at an engine that has `LlSenderConfig::audio_only`.
  Section H is OBS-18's *Large packets* box (needs
  `LlSenderConfig::payload_budget`): off by default, a restart, `MAXUDP=8020`
  on the wire, greyed at MTU 1500. `scripts/obs18-large-packets-cpu.sh` is
  its 45 s Display Capture measurement, standard against large.
- `scripts/obs21-sound-alone.sh` is the sound through Send video on → off →
  on → off on the real network (OBS-21): this machine's own LunaLux, a
  scratch group on en5, a pattern started as a Settings row starts one, and
  the toggles through the test hook. `obs21_wire.py` reads each run of the
  sound between restarts (SSRC, sequence, port, cadence, timestamps against
  a reference or the capture clock) and, with `--clock`, where every
  stream's timestamps sit on the PTP timescale. `--ref` joins a converter's
  own audio as the clock's reference (only if its sender is enabled);
  `--wall Mac B` routes the pattern and the sound to that wall's Tile 1
  over its IS-05, reads the tile's sound, and puts it back to idle. Found:
  **the sound alone is the same stream** as the sound beside a picture.
  Same SSRC, shape and continuous timestamps; a pattern under it is timed
  as OBS's picture is. Every restart, in either mode, starts the sequence
  number at the same value and binds a new source port, and a LunaLux
  receiver counts the jump as `lost`. **`gate_lock_acquire` sets its own
  EXIT trap**: a script that traps before it must trap again after, or its
  cleanup never runs (this script's first runs left the owner's OBS changed).
- `scripts/obs15-acceptance.sh` is a real OBS's own audio thread stalled
  300 ms once, at Normal margin (OBS-15): `LUNALUX_OBS_AUDIO_TEST_STALL_MS`
  holds `output_raw_audio` — libobs's own audio thread — for that long,
  `AUDIO_TEST_STALL_AT_SECONDS` in, and a capture spanning it is checked
  for a break in the tone. It asserts the engine drops and loses nothing;
  it reports the gaps count rather than requiring zero, because a 300 ms
  stall is longer than Normal's ~60 ms margin and a stall past the margin
  costs one honest, counted hole by design — `tests/test_audio_drift.c`
  models this exact case and measures the same. `--margin` picks the margin
  (Low by default since OBS-20): at Low the 300 ms stall costs ~275 ms of
  silence in ~14 counted gaps, nothing lost.
- `scripts/obs22-acceptance.sh` is the PyroWave twin and every flow running
  on across a restart (OBS-22): one OBS on loopback (a sink on every port,
  its own Bench and node on scratch settings), the twin ticked and unticked
  and three restarts (margin, take, large packets) through the test hook,
  and `obs22_wire.py` reading each flow's sequence and source port at every
  cut. `scripts/obs22-difference.sh` is MV-32's look with OBS: raw and
  twin on en5 into a one-tile difference wall on Mac B, PSNR from the
  wall's log. **lab-brat's Bench reached no other node** on 2026-10-13
  ("No route to host" to every LAN node while `curl` from Mac B got 200:
  which looks like macOS refusing it Local Network access), so the script routes through Mac B's own
  IS-05 with OBS's descriptions when Connections cannot see OBS. **The node
  leads every label with the host** (N-28): find a sender by its label or
  "<host> · <label>", as `output-acceptance.sh` now does.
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

## Seven things about the source that are not obvious
- **The picture is pulled before libobs looks for it, and shown
  unbuffered** (LAT-02). libobs ticks an async source as `async_tick` (pick
  the frame to draw) then the source's `video_tick`, so a frame pulled in
  `video_tick` waits a whole render. The pull is a tick callback
  (`pull_picture`, `obs_add_tick_callback`), which libobs runs before any
  source's tick on the same graphics thread; destroy removes it first.
  `obs_source_set_async_unbuffered` draws the newest frame rather than
  libobs's timestamp schedule, which kept whatever wait the first frame had
  and added more when frames came unevenly (1.8–3.7 frames measured). The
  sound stays on the picture (OBS-09's flashes: +7.5 ms after, −3.4/+1.0
  before). The two only pay off together.
- **A source has a size before its stream arrives** (OBS-14). An async
  source with no frame is 0×0 to OBS and cannot be placed in a scene, so
  `get_width`/`get_height` report the open stream's raster, else the last
  size a stream gave it (`last_width`/`last_height`, written in `save`),
  else the canvas's. libobs uses `get_width` over the async frame's size
  whenever a source has one.
- **The source's audio is placed by its first timestamp** (OBS-09). libobs
  snaps an async source's later audio blocks to contiguous unless one is
  70 ms off (`TS_SMOOTHING_THRESHOLD`), so lip-sync is set by the first
  block. The source waits (at most 2 s) for the engine's *measured* A/V
  alignment before sending any. A stream with no `m=audio` is a
  video-only source.
- **The sound is stamped on OBS's clock, for when its picture is shown**
  (OBS-19, `audio_stamp`): the engine's arrival stamp of the video of the
  same instant, moved by the engine-to-OBS clock offset, plus the measured
  lag from a frame's first packet to OBS getting it (`show_lag_ns`).
  Stamped on the engine's clock, as before OBS-19, libobs could not use
  the stamp: it placed the first block when it was handed over, with no
  slack, and the sound slipped a whole 21.3 ms mix tick, for good, every
  time the source was late for one — +21 and +43 ms within half a minute,
  which OBS-09's seven-second recording never lasted long enough to see.
  **And it is handed over from a thread of its own** (`audio_thread`,
  every 2 ms, under `audio_lock`), never the render tick: libobs mixes a
  source's sound in 21.3 ms ticks, and sound not in by its tick is mixed
  without it and appended a whole tick late, for good. From the render
  tick, every render stall on a busy Mac did that.
- **A source is two NMOS receivers, and its sound is opened from both
  descriptions** (N-10). `Cam 1` (video) and `Cam 1/Audio` (audio/L24,
  audio/L16), named as a converter names its pair — description and label
  alike, because that is what pairs them for Bench on a device every source
  shares. The engine lines audio up with the picture only from *one*
  description carrying both, so a routed sound is opened from
  `ll_sdp_combine(picture, sound)`; an audio-only file alone would play
  unaligned. A routed sound wins over the picture's own `m=audio`; with no
  picture routed it plays alone.
- **A fresh source's defaults are a working configuration, on purpose.**
  `get_defaults` asks the engine for the machine's media interface
  (`lunalux_media_interface`). Every test before OBS-08 used a configured
  source; the unconfigured one joined on the management NIC and received
  nothing. Keep a test that creates a source with *no* settings.
- **The node client retries by itself; the source's job is to show it.**
  `watch_presence` looks once a second and redraws an open panel
  (`obs_source_update_properties`) only on a change. Without it the panel
  said what was true when it opened, which read as "never retried".

## Twelve things about the output that are not obvious
- **Also send PyroWave is a second sender, and a restart goes on from the
  last** (OBS-22, `twin.c`). Beside an uncompressed picture, the twin takes
  a copy of each packed frame (`send_twin`, ~0.05 ms at 720p) — libobs gives
  an output one format, so the twin is fed pgroups and its session unpacks
  them. It goes four ports along the picture's group, is its own NMOS
  sender (`<key>-pyrowave`, not controllable), stays on the node while its
  box is ticked and leaves it when unticked. The box applies now
  (`twin_follow`): the twin starts and stops alone, the picture untouched.
  Opening and closing it is under `twin_lock`, which `output_start` and
  `output_stop` hold too, so it is never opened on a clock engine a stop is
  freeing. A twin that cannot keep up stops alone (`watch_twin`).
  Every sender is ended with `lunalux_sender_finish`, and the next start of
  the same stream (same destination and codec, `ll_stream_end_continue`)
  passes that record as `continue_from`: each flow's sequence runs on by
  one from the same source port, so a receiver counts no loss (OBS-21).
- **The node is told what the wire carries, never what the settings say**
  (OBS-13). While sending, both NMOS senders are registered from the
  running sender's own descriptions and what it was started with
  (`advert` in `lunalux-output.c`); stopped, from what the next start
  would send. Each setting is *live* (Send, the name), *restarts the
  stream* (Picture, Audio, channels, shape) or *next start* (the typed
  fields and the rate slider, shown as one pending line) —
  `ll_field_effect` in `carriage.c` decides, and the panel says it beside
  each field. The settings window edits the output's own settings object
  in place, so the previous value of a field cannot be read back in the
  update callback: a change is judged against the running carriage, and
  Send against `send_applied`.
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
  **With Audio off, the audio sender stays on the node** (OBS-16): not
  transmitting, described by what a start with Audio on would send
  (`advertise_audio_off`). A controller's IS-05 enable on it is what turns
  the sound back on (`pump_audio_node`: a restart while sending, a start
  when not). O-04 removed it instead, and a controller that had switched the
  sound off got a 404 switching it on again.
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
  level 20 ms above empty **at Low**. Pushing a block directly would bring
  back the whole-block drops the 2026-09-23 bench logged. The loop's test
  (`test_audio_drift.c`) runs it against a model of the ring for simulated
  minutes, and is the only place two clocks can be made to disagree on
  demand; `LUNALUX_OBS_AUDIO_TEST_PPM` does the same to a real OBS.
- **The audio ring's level is an operator setting, not a constant**
  (OBS-15, *Output.Audio.Margin*). Low/Normal/High is one number,
  `target_ms`, banked ahead of the wire against OBS's own audio thread
  pausing — the 2026-09-26 soak found pauses up to 351 ms — and
  `margin_of` in `lunalux-output.c` derives everything else from it:
  `lunalux_drift_init`'s hand-off and queue (`audio-drift.h`'s doc comment
  has the arithmetic) and the engine's own audio ring size
  (`LlSenderConfig::audio_ring_ms`, new in OBS-15). **It does not size the
  video** (LAT-02): the sender's frame queue is one frame at every margin
  (`LIVE_FRAME_QUEUE`), because a queue between OBS's clock and the media
  clock keeps whatever backlog a burst leaves — measured at 1.3–3.2 frames
  of latency when OBS-15 sized it from the margin. **And the sender takes
  OBS's frames live** (LAT-03, `LlSenderConfig::take`) by default: the
  newest one, as late as it can still meet its slot, the grid placed after
  where most of OBS's first sixteen frames land, with 6 ms of room (OBS-20's
  sweep). **The operator chooses** (OBS-20): Video → *Take* — *Lowest
  latency* (live) or *Smoothest* (queued, every frame in order, about a frame
  more delay). `LUNALUX_OBS_TAKE=queued` overrides it for a comparison.
  On Mac A a live take skipped ~1–2 slots per 1,000 frames, about what a
  queued take skips to OBS's own stalls; Details says which take and how many
  frames it passed over. Past the margin, a stall still costs one
  counted, honest hole — raising it changes how much is absorbed, not
  whether the honesty rule holds. **Low is the default** (OBS-20, the
  owner's ruling: the least delay); an output that saved Normal or High
  keeps it. Normal and High are for machines that pause OBS's audio thread.
- **The picture waits for its sound** (OBS-19, `lipsync.c`,
  `frame-hold.c`). The engine stamps both essences as it sends them, so
  they leave in step only if OBS's sound and picture of one instant are
  equally old by then, and the sound never is: libobs hands it over a mix
  block late plus whatever audio buffering it has grown (it grows a block
  at a time when any source is late, and never shrinks), and then it waits
  in the margin. The output measures both ages on OBS's clock (the libobs
  timestamps of blocks and frames), and holds copies of OBS's frames, ahead
  of the pack or the codec's fill, for the gap in whole frames. The hold
  moves only after the gap has sat ¾ frame away for 2 s, and each move
  costs one counted frame. **At Low the gap sits near half a frame** on
  prawnstar (6.6 ms in OBS-20's run, 14.8 on bench day 3.5), so one start
  holds 0 frames and the next 1. Both are right. Details' last Lip-sync line
  says what the whole frames left (`ll_lipsync_left_ns`, OBS-21). So **the
  margin's latency is the picture's too**, and LAT-02's budget shows the wait in "output → sender". The sound's
  wait counts the engine's ring *and* `LlSenderStats::audio_lead_mean_ns`
  (about a burst period, ~1 ms, since LAT-03; ~20 ms before, when the
  sender took a frame's worth of sound with the frame).
  **The sound comes straight from OBS's mix** (OBS-20,
  `audio_output_connect` in `output_start`), not through libobs's raw
  output, whose `default_raw_audio_callback` hands on only what is *more*
  than one block and so holds up to a block back: OBS's sound reaches the
  output ~3 ms old instead of ~24. With a picture the output asks libobs for
  video only; the sound alone still begins audio capture and ignores the raw
  callback. `output_stop` disconnects first (libobs calls a mix's inputs
  under the mix's lock). `LUNALUX_OBS_AUDIO_FROM_RAW=1` is the old door.
  **Do not recommend OBS's Low-latency audio buffering mode** for this
  output: it fixes ~21 ms of buffering at start, where libobs left to grow it
  had added none, and it broke `obs15`'s tone twice (OBS-20). The output logs
  which mode was in force at start.
  A reading more than two frames off is set aside unless it lasts 2 s, so a
  stalled OBS's late frames do not move the wait.
  `LUNALUX_OBS_LIPSYNC_HOLD=0` turns it off for a comparison.
- **The FFI now says whether the sender's thread got a real-time
  reservation** (OBS-15, `LlSenderInfo::realtime`). The engine tracked
  this already (`Sender::thread_policy`) — OBS-15 only crosses it: the
  plugin logs it once at start and shows it in Details, and composes its
  own operator-facing sentence, because what a refusal means and what to
  try about it is a question about the *host* process, not the engine.
