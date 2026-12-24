/*
 * LunaLux OBS — the ST 2110-20 output: an OBS scene becomes a 2110 sender.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * The other direction from `lunalux-source.c`, and the marquee feature:
 * what OBS is showing leaves this machine as an ST 2110-20 flow, and a
 * controller anywhere on the plant can start and stop it over IS-05 with
 * nobody pasting anything (ADR 0022).
 *
 * Five decisions are worth knowing before reading.
 *
 * 1. **One output for the machine, not one per scene.** A 2110 sender is a
 *    destination group on a network — a property of this machine, not of a
 *    scene — so there is one output instance, created at load, and its
 *    settings live in the module's own config file rather than in a scene
 *    collection. Switching scenes changes the pictures it sends and nothing
 *    else, which is what a program feed is.
 *
 * 2. **We ask libobs for I210 and it is not a colour conversion.** The
 *    output declares a `video_scale_info` of I210, narrow range, at the
 *    canvas's own colorimetry, so what arrives at `raw_video` is 4:2:2
 *    10-bit YCbCr — the same samples ST 2110-20 carries, differently
 *    packed. The whole pixel path here is `ll_pgroups_pack_i210`, straight
 *    from libobs's planes into the engine's own wire buffer. Nothing is
 *    copied on either side of it and no matrix is involved. What libobs
 *    does to get *to* I210 from whatever the compositor renders is its
 *    business and its own cost (see `Colour`, below).
 *
 * 3. **The sender is advertised before it sends.** A standing sender
 *    (`SenderRegistration::controllable`): registered with the SDP it
 *    *would* emit, so a controller can see it in a routing grid and enable
 *    it, and the enabling is what starts the transmission. Registering only
 *    while sending would make it invisible exactly when somebody wants to
 *    turn it on.
 *
 * 4. **The manual path wins whenever it is used**, as it does in the
 *    source. An operator who ticks "Send this machine's program" in the
 *    settings, or uses the Tools menu, owns the decision; a controller's
 *    "stop" only undoes a start a *controller* made. Without that rule, the
 *    resync every fresh attachment does — which for a sender nobody has
 *    routed says "not transmitting" — would stop a stream the operator
 *    started by hand.
 *
 * 5. **The node is polled on a thread of ours**, not on a source tick. This
 *    output is not a source and has no tick, and the two OBS callbacks it
 *    does get (`start`, `stop`) are the very things a controller has to be
 *    able to cause. The thread does nothing but take a state and reconcile
 *    to it every 100 ms; every call it makes is documented as non-blocking.
 *
 * OBS-10 added a seventh:
 *
 * 7. **PyroWave is a setting, not a second output.** The codec picker
 *    sends the same canvas as ST 2110-22 instead of -20. Nothing on the
 *    pixel path changes — `raw_video` packs the same pgroups into the same
 *    buffers and the engine's compressed session unpacks and encodes them
 *    — so the only new code here is the choice, the cost in the panel, and
 *    the refusal: the sender's thread must spend less than a frame on each
 *    frame, and a codec that cannot is **stopped and said**, not left to
 *    drop frames quietly (`watch_encoder`). The sound leaves exactly as it
 *    did; the engine sends it as its own session on the picture's clock.
 *
 *    OBS-11 changed the pixel path under it, for the codec only. Packed
 *    4:2:2 was the expensive way in: the engine unpacked every frame
 *    (2 ms at 1080p) and, the frames then being 4:2:2 against a codec
 *    configured 4:4:4, handed them over as host memory for the codec to
 *    convert again. So a compressed output asks libobs for **4:4:4**
 *    instead — I444 from an 8-bit canvas, P416 from a deeper one — and
 *    writes it straight into the codec's own planes, on a Mac its
 *    IOSurfaces, through `lunalux_sender_fill_planar` (`fill_planar`).
 *    Nothing unpacks and nothing converts after that one pass. The
 *    uncompressed output is untouched: I210 in, pgroups out.
 *
 * OBS-13 added an eighth:
 *
 * 8. **The node is told what the wire carries, never what the settings
 *    say.** While a transmission runs, its NMOS senders are registered
 *    from its own descriptions and what it was started with (`advert`,
 *    `carriage.h`); stopped, from what the next start would send. Every
 *    setting is one of three kinds (`ll_field_effect`): *live* (Send, the
 *    name), *restarts the stream* (Picture, Audio, channels, shape — one
 *    click each), or *next start* (the typed fields and the rate slider,
 *    shown as pending). The panel says which beside each field.
 *
 * O-04 added a sixth, and it is the one to read before changing anything
 * here:
 *
 * 6. **One transmission, two advertised senders.** OBS's program audio
 *    leaves as an ST 2110-30 essence of the *same* sender session as the
 *    video, because that is what makes the two RTP timelines functions of
 *    one epoch — `lunalux-stream`'s alignment is structural, not arranged,
 *    and two sessions would each pick their own epoch and be aligned only
 *    by luck. NMOS, meanwhile, has no way to say "one sender, two flows",
 *    so this machine advertises **two** IS-04 senders, each with a
 *    single-essence transport file, exactly as a 2110 device does.
 *
 *    The seam between those two facts has a cost, and it is stated rather
 *    than hidden: a controller disabling the *audio* sender has to take the
 *    audio essence off the wire for real, and the only way to change what a
 *    running session carries is to restart it. So it does — which
 *    interrupts the video for the length of one restart. It is logged when
 *    it happens. The alternative is an engine that can start two sessions
 *    on a shared epoch, which is a bigger change than this brief, and the
 *    alternative to *that* is pretending silence is the same as silence on
 *    the wire, which it is not.
 */

#include "lunalux-output.h"
#include "audio-fan.h"
#include "audio-drift.h"
#include "repack.h"
#include "lunalux-source.h"
#include "interface-name.h"
#include "group-accept.h"
#include "codec-choice.h"
#include "carriage.h"
#include "report.h"
#include "panel.h"
#include "latency-trace.h"
#include "lipsync.h"
#include "frame-hold.h"
#include "twin.h"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define S_DESTINATION "destination"
/* N-29 (ADR 0037): the destination group this output was last started on,
 * checked or kept from before N-29, and one the operator chose to use
 * though somebody else has it. Neither is shown on the panel. */
#define S_GROUP_ACCEPTED "group_accepted"
#define S_GROUP_ANYWAY "group_anyway"
#define S_INTERFACE "interface"
#define S_LABEL "label"
#define S_SEND "send"
/* OBS-17: whether the picture is sent at all. Off with Audio on is the
 * sound alone (`LlSenderConfig::audio_only`). */
#define S_VIDEO "video"
#define S_AUDIO "audio"
#define S_AUDIO_DESTINATION "audio_destination"
#define S_AUDIO_CHANNELS "audio_channels"
/*
 * OBS-05. The audio essence's shape on the wire, which is not always the
 * shape OBS produces.
 *
 * A Blackmagic converter advertises 2ch/1ms in its NMOS capabilities and
 * answers 200 to that carve — and then silently declines to embed it,
 * because it embeds only its native 16 channels at 125 us (bench,
 * 2026-09-21). Receiver capabilities are advertising, not behaviour.
 *
 * So the wire shape is a separate choice from what OBS mixes, and `2110`
 * — an ordinary stereo 2110-30 essence — stays the default. Nobody who
 * wants plain stereo is given 16 channels they did not ask for
 * (`manual-paths-are-first-class`).
 */
#define S_AUDIO_SHAPE "audio_shape"
#define AUDIO_SHAPE_2110 "2110"
#define AUDIO_SHAPE_EMBED "sdi-embed"
/*
 * OBS-06. The same 16ch/125 us carve with the mix on **every** pair
 * instead of the first (see `lunalux_replicate_audio`). A second named
 * option rather than a change to the first, as OBS-05 said it should be:
 * "carry my programme" and "put it everywhere" are different intents.
 */
#define AUDIO_SHAPE_EMBED_ALL "sdi-embed-every-pair"

/* The shape that converter actually embeds. */
#define EMBED_CHANNELS 16
#define EMBED_PACKET_TIME_US 125

/*
 * OBS-15. The 2026-09-26 soak found OBS pausing this machine's audio
 * thread for up to 351 ms under ordinary use — the audio ring's low-water
 * mark (`audio-drift.h`) is the only margin against a pause like that
 * costing a counted, audible hole, and before this it was fixed at Low's
 * ~20 ms. This lets an operator trade latency for how much of a pause is
 * absorbed; `margin_of` below is where Low/Normal/High's numbers live.
 * Restarts the stream, like every other setting that changes how a
 * transmission is built (`carriage.c`).
 */
#define S_AUDIO_MARGIN "audio_margin"
#define AUDIO_MARGIN_LOW "low"
#define AUDIO_MARGIN_NORMAL "normal"
#define AUDIO_MARGIN_HIGH "high"
/* OBS-20: the take — Lowest latency (live, the default) or Smoothest
 * (queued: every frame, in order). */
#define S_TAKE "take"
#define TAKE_LIVE "live"
#define TAKE_QUEUED "queued"

/* How long the programme may be digital silence before the log and the
 * panel say so. Long enough that a pause between cues is not an alarm;
 * short enough that somebody at a monitor hears about it before they have
 * finished checking cables. */
#define SILENCE_REPORT_SECONDS 10
/* How often a running transmission logs its audio clock, once the first
 * figure is in. The owner's long runs are read from the log afterwards;
 * one line per ten minutes is a record without being a flood. */
#define DRIFT_LOG_SECONDS 600
/* The largest test offset LUNALUX_OBS_AUDIO_TEST_PPM may ask for. */
#define DRIFT_TEST_PPM_LIMIT 5000.0
/* OBS-10: what the picture is sent as, and at what rate a codec aims for. */
#define S_CODEC "codec"
#define S_BPP "bpp"
/* OBS-18 (ADR 0035): an 8000-byte payload budget instead of the standard
 * 1208. Off by default; only LunaLux receivers on a jumbo network take it. */
#define S_LARGE_PACKETS "large_packets"
/* OBS-22: Also send PyroWave — a second sender beside an uncompressed
 * picture, fed the same frames (`twin.h`) — and its own rate. */
#define S_TWIN "twin"
#define S_TWIN_BPP "twin_bpp"
#define LARGE_PACKET_BUDGET 8000
#define STANDARD_PACKET_BUDGET 1208
/* RTP (12) + UDP (8) + IPv4 (20) on top of the payload. */
#define PACKET_OVERHEAD 40
#define CODEC_RAW "raw"
/* LUNALUX_OBS_ENCODE_BUDGET_MS: a smaller frame budget than the frame
 * period, for proving the refusal on a machine fast enough never to need
 * it. Said in the log, loudly, like the audio test offset. */
#define ENCODE_BUDGET_ENV "LUNALUX_OBS_ENCODE_BUDGET_MS"
/* LUNALUX_OBS_CODEC_PGROUPS=1: hand a codec packed 4:2:2 pgroups, as
 * OBS-10 did, instead of OBS-11's planar 4:4:4 — the "before" of a
 * before/after measurement on one build. Said in the log, loudly. */
#define CODEC_PGROUPS_ENV "LUNALUX_OBS_CODEC_PGROUPS"
/* LUNALUX_OBS_TEST_SETTINGS: a path. A JSON file put there is applied to
 * the running output exactly as a panel edit is, then deleted (OBS-13,
 * `watch_test_settings`). Said in the log, loudly. */
#define TEST_SETTINGS_ENV "LUNALUX_OBS_TEST_SETTINGS"
/* LUNALUX_OBS_AUDIO_TEST_STALL_MS (OBS-15): once, a few seconds into a
 * transmission, `output_raw_audio` sleeps on libobs's own audio thread for
 * this many milliseconds before handing its block to the drift loop —
 * synthesising the soak's worst-cased pause honestly, on the real thread
 * the soak found pausing, rather than only in `test_audio_drift.c`'s
 * model. Said in the log, loudly, like every other test hook here. */
#define AUDIO_TEST_STALL_ENV "LUNALUX_OBS_AUDIO_TEST_STALL_MS"
/* How long into a transmission the one synthetic stall fires: long enough
 * that the drift loop has settled past priming (`LUNALUX_DRIFT_SETTLE_SECONDS`
 * is 20 s) and short enough to fit inside a 45 s acceptance run. */
#define AUDIO_TEST_STALL_AT_SECONDS 25.0
/* How often the encoder's cost is judged: once a second, the interval the
 * engine's counters are designed around (C-08). */
#define ENCODE_CHECK_MS 1000
/* Not a property: the identity this machine's output keeps for ever. */
#define S_NMOS_KEY "nmos_key"
/* OBS-14: the Details group's switch. Kept for the session, never
 * written to disk: the panel opens collapsed at every launch. */
#define S_DETAILS LL_DETAILS_KEY
/* LUNALUX_OBS_TEST_SETTINGS: a key in the file that saves a report, as the
 * Save report… button does, without showing Finder. Never applied. */
#define TEST_SAVE_REPORT "test_save_report"
/* OBS-17: keys that press Restart now, and open the settings window (for a
 * screenshot), the same way. Never applied. */
#define TEST_RESTART "test_restart"
#define TEST_OPEN_PANEL "test_open_panel"
/* ...and logs the panel's property tree as the window draws it. */
#define TEST_DUMP_PANEL "test_dump_panel"
/* ...and a source's panel, by the source's name. */
#define TEST_DUMP_SOURCE "test_dump_source"

#define OUTPUT_ID "lunalux_2110_output"
#define SETTINGS_ID "lunalux_2110_output_settings"

/* How often the node is asked what a controller now wants. Far finer than a
 * person notices, and each poll is one lock and a map lookup on the client
 * side — the long poll that waits on the network is the client's own
 * thread, not this one. */
#define NODE_POLL_MS 100

struct lunalux_output {
	obs_output_t *output;

	/* NULL whenever nothing is being transmitted, and guarded by
	 * `frame_lock` because the two threads that touch it are libobs's
	 * raw-video thread and whoever stopped the output.
	 *
	 * The guard is not belt and braces: `obs_output_end_data_capture` is
	 * asynchronous — it clears the output's `data_active` flag and then
	 * spawns a thread to disconnect the callback — so a frame already
	 * past that check can still be inside `raw_video` when `stop`
	 * returns. Freeing the sender under it would be a use-after-free at
	 * 60 Hz. Uncontended, the lock costs tens of nanoseconds on a path
	 * that is already doing a megabyte of packing. */
	pthread_mutex_t frame_lock;
	LlSender *sender;
	LlSenderInfo info;

	/* Owned copies of what the sender was opened with. */
	char *destination;
	char *audio_destination;
	char *iface;
	char *label;
	/* Channels the running audio essence carries **on the wire**, or 0 if
	 * it has none — which is also the flag `raw_audio` reads before
	 * doing anything. */
	uint16_t audio_channels;
	/* Channels libobs is handing this output, which is the shape the
	 * operator chose for the mix. Equal to `audio_channels` on an
	 * ordinary 2110-30 essence and smaller under the SDI embed shape,
	 * where `raw_audio` fans them out (see `audio-fan.h`). */
	uint16_t source_channels;
	/* The interleaved 16-channel frame the fan-out writes into, sized
	 * once at start rather than per block: `raw_audio` runs on libobs's
	 * audio thread and must not allocate. NULL unless fanning out. */
	float *fan_buffer;
	size_t fan_buffer_frames;
	/* Sample frames the fan-out could not take because the block was
	 * bigger than the buffer. Counted rather than silently clipped. */
	uint64_t audio_blocks_oversized;
	/* Under the embed carve: the mix on every pair rather than the first
	 * (OBS-06, `lunalux_replicate_audio`). */
	bool replicate;

	/* OBS-07: OBS's sound held to the media clock (see `audio-drift.h`).
	 * Every block goes through it — resampled, queued, and handed to the
	 * engine's ring only as far as the ring has room. Written on libobs's
	 * audio thread under `frame_lock`; `drift_on` says it was set up. */
	struct lunalux_drift drift;
	bool drift_on;
	/* Set the moment the output is told to stop. libobs goes on calling
	 * `raw_audio` for a little while as it tears down, and the ring runs
	 * dry meanwhile; that is the end of the transmission, not a gap in
	 * it, and the loop is not told about it. */
	bool drift_frozen;
	/* When the next audio-clock line is due, in seconds of OBS's sound
	 * since priming; 0 until the first figure. */
	double drift_next_log;
	/* The frames `raw_audio` has seen since it last asked for a report —
	 * a report is a least-squares fit, so it is asked for once a second
	 * rather than once a block. */
	uint64_t drift_frames_since_report;
	/* The longest OBS has kept this output waiting between two audio
	 * blocks (nominally 21.3 ms), and when the last one came. OBS late by
	 * more than the loop's margin is a gap; this says how late it gets. */
	uint64_t audio_last_block_ns;
	uint64_t audio_longest_wait_ns;
	/* OBS-19: how old OBS's sound and picture are on their way out, on
	 * OBS's own clock (each block's and frame's libobs timestamp against
	 * `os_gettime_ns`), summed for the transmission's means. The sound:
	 * a block's newest sample's age when libobs hands the block over,
	 * then how long that sample waits in the drift loop's queue and the
	 * engine's ring — every sample leaves at that same age. The picture:
	 * its age when libobs hands a frame over; the sender's own queue wait
	 * and lead come from its stats. */
	int64_t av_sound_in_ns;
	int64_t av_sound_wait_ns;
	uint64_t av_sound_blocks;
	uint64_t av_picture_in_ns;
	uint64_t av_picture_frames;
	/* OBS-19: the picture waits for its sound. `lipsync` says how many
	 * frames, `held` holds them, both under `frame_lock`. Off for a
	 * comparison run (LIPSYNC_HOLD_ENV=0), and whenever the transmission
	 * carries one essence only. */
	struct ll_lipsync lipsync;
	struct ll_frame_hold held;
	bool hold_on;
	uint64_t hold_changes;
	uint64_t hold_dropped;
	uint64_t hold_frames_sum;
	uint64_t lipsync_sender_due_ns;
	/* TOOL-08: when the next `stages` record is due, and the totals at the
	 * last one. Under `frame_lock`, on libobs's video thread. */
	uint64_t stages_due_ns;
	struct ll_output_window run_window;
	/* LUNALUX_OBS_AUDIO_TRACE: one log line per step of the loop, for
	 * looking at how it behaves on a real machine. Off unless asked for. */
	bool drift_trace;
	uint64_t drift_traced_steps;

	/* AUDIO_TEST_STALL_ENV (OBS-15): milliseconds to stall libobs's own
	 * audio thread once, `AUDIO_TEST_STALL_AT_SECONDS` into the
	 * transmission — read once at start; 0 unless asked for.
	 * `audio_test_stall_fired` makes it fire exactly once a session. */
	uint32_t audio_test_stall_ms;
	bool audio_test_stall_fired;

	/* OBS-06: whether the programme is making any sound at all.
	 *
	 * The 2026-09-23 bench put the right shape on the wire, on the right
	 * clock, for hours — and every sample was zero, because the OBS it
	 * ran had no audio source in its scene. Nothing said so; the output
	 * looked exactly like a working one. These make it say so. Written on
	 * libobs's audio thread under `frame_lock`. */
	float audio_peak;             /* since this transmission started */
	uint64_t audio_silent_frames; /* consecutive, at the mix's rate */
	bool audio_silence_reported;

	/* OBS-13: why the transmission starting now is a restart, said once
	 * in its status and then cleared ("Restarted for the Picture change").
	 * Empty for an ordinary start. */
	char restart_note[160];
	/* OBS-17: the running transmission's restart note, kept for the
	 * Status group while it runs (the bench's missing "Restarted for the
	 * Picture change" line). Empty for an ordinary start. */
	char last_restart[160];
	/* OBS-17: whether the running transmission carries a picture. False
	 * is the sound alone (Send video off): no frames are asked of OBS and
	 * the video sender is on the node, inactive. */
	bool video_on;

	/* The engine this transmission's media clock comes from, when it is
	 * not the module's.
	 *
	 * ADR 0030 §7: every tool reads the one clock this machine's PTP
	 * service keeps locked, and runs no follower of its own. When that
	 * service is running, the sender is opened on an engine built over
	 * it and its SDP declares `ts-refclk:ptp`; when it is not, this is
	 * NULL, the module's system-clock engine is used, and the SDP says
	 * `localmac`. Freed when the transmission stops. */
	LlEngine *clock_engine;

	/* The running sender's own SDP — the authority, generated once the
	 * sockets are open. NULL while stopped. */
	char *sdp;

	/* Whether the transmission running now was started by a controller
	 * rather than by a person here. Load-bearing: a controller may only
	 * undo its own start (see decision 4 above). */
	bool started_by_controller;

	/* What the settings panel shows and the log said. Always a complete
	 * sentence; never empty once anything has happened. */
	char status[768];

	uint64_t frames_in;
	uint64_t frames_no_buffer;
	uint64_t frames_unpackable;

	/* OBS-11: what libobs is asked for when the codec takes planar 4:4:4
	 * frames (I444 or P416), or VIDEO_FORMAT_NONE when the frames are
	 * pgroups — which the uncompressed output always sends. */
	enum video_format planar_from;
	/* The time `raw_video` spends putting OBS's pixels where the engine
	 * reads them — the pgroup pack, or the planar fill — summed, and the
	 * sums at the last once-a-second check. Written under `frame_lock`.
	 * It is this output's own share of a frame's cost, and sits on
	 * libobs's video thread rather than the sender's, so it is shown
	 * beside the encode and never folded into the refusal's figure. */
	uint64_t pixel_ns;
	uint64_t pixel_frames;
	uint64_t pixel_ns_checked;
	uint64_t pixel_frames_checked;
	double last_pixel_ms;
	uint64_t audio_blocks_in;
	uint64_t audio_blocks_refused;

	/* OBS-10: the codec the running transmission uses, "" when it is
	 * uncompressed, and the rate it was asked for. */
	char codec[64];
	double bpp;
	/* OBS-18: the payload budget the running transmission was started
	 * with, 0 when it sends no picture. */
	uint32_t payload_budget;
	/* LAT-03: the take the running transmission was started with. */
	uint32_t take;
	/* OBS-20: the sound straight from OBS's mix (`audio_output_connect`),
	 * not through libobs's raw output, which holds back up to a block. The
	 * mix and mixer it is connected to, and the conversion it asked for —
	 * `mix_connected` is written only on OBS's output thread (start and
	 * stop), before capture begins and after it ends. */
	audio_t *mix_audio;
	size_t mix_index;
	bool mix_connected;
	struct audio_convert_info mix_conversion;
	/* OBS-20: OBS's audio buffering when this transmission started —
	 * fixed (Settings → Advanced → Low-latency audio buffering mode) or
	 * free to grow at runtime — and its ceiling. Logged at start; not in
	 * Details, because OBS-20 measured the mode costing more than it saves
	 * here: it fixes ~21 ms of buffering from the start, where libobs grown
	 * on demand had added none, and it broke obs15's tone twice. */
	bool fixed_buffering;
	uint32_t max_buffering_ms;
	/* When the transmission started, for the bit rate in the panel. */
	uint64_t started_ns;
	/* The encoder's cost, judged once a second on the node thread (the
	 * only regular thread this output has), and the last interval, for
	 * the panel. Written under `frame_lock`. */
	struct ll_encode_watch encode_watch;
	uint64_t encode_budget_ns;
	uint64_t next_encode_check_ns;
	LlCodecInterval last_interval;
	bool have_interval;
	/* Why the transmission was refused, kept past `stop` so the panel
	 * still says it after the output has gone quiet. Cleared at the next
	 * start. */
	char refused[512];
	/* N-29: the destination group refused at the last start — who has
	 * it — or a suggestion that could not be made; empty when neither. The
	 * panel shows it beside the destination, with Use it anyway when it is
	 * a refusal. */
	char group_note[384];
	bool group_refused;

	/* OBS-14: when it last started or stopped, for the panel's "since";
	 * 0 until it has done either. */
	time_t since;

	/* OBS-21/22: where the last transmission's flows ended, so the next
	 * start of the same stream carries each one's sequence (and source
	 * port) on, and where the twin's did. Written when a sender finishes,
	 * read when one opens — both on whichever thread starts and stops. */
	struct ll_stream_end stream_end;
	struct ll_stream_end twin_end;
	/* What the picture's sender was opened with, its strings pointed at
	 * this transmission's own copies above — the twin's configuration is
	 * built from it, so the two always agree on the canvas, the clock's
	 * engine, the interface, the take and the packets. */
	LlSenderConfig running;

	/*
	 * OBS-22: the PyroWave twin. NULL whenever it is not sending; read on
	 * libobs's video thread under `frame_lock`, as `sender` is. Opened and
	 * closed only under `twin_lock`, which `output_start` and
	 * `output_stop` hold too, so the twin is never opened on a clock engine
	 * a stop is freeing. Order: `twin_lock`, then `frame_lock` or
	 * `advert.lock`; never the other way.
	 */
	pthread_mutex_t twin_lock;
	LlSender *twin;
	LlSenderInfo twin_info;
	double twin_bpp;
	char twin_destination[128];
	uint64_t twin_started_ns;
	uint64_t twin_frames_in;
	uint64_t twin_frames_no_buffer;
	uint64_t twin_frames_unfit;
	/* The copy into the twin's frame, on libobs's video thread. */
	uint64_t twin_copy_ns;
	/* The twin's encoder, judged once a second as the picture's is. */
	struct ll_encode_watch twin_watch;
	uint64_t twin_budget_ns;
	uint64_t twin_next_check_ns;
	LlCodecInterval twin_interval;
	bool twin_have_interval;
	/* Why the twin is not sending though its box is ticked; empty when it
	 * is, or when nothing was asked of it. */
	char twin_note[512];
};

/* ------------------------------------------------------------------ */
/* Module-level state: one output, one identity, one poller            */
/* ------------------------------------------------------------------ */

static obs_output_t *the_output = NULL;
static struct lunalux_output *the_context = NULL;
static obs_source_t *settings_window = NULL;

/* This output's identity on the machine's NMOS node.
 *
 * An OBS *source* has `obs_source_get_uuid`, which is saved in the scene
 * collection and is stable across renames and restarts. An output has no
 * such thing — nothing in OBS persists an output — so this one persists its
 * own, generated once and written beside the settings. Same contract: the
 * same key is the same NMOS resource with the same UUID next launch, so a
 * route a controller made survives a restart. */
static char *nmos_key = NULL;

/* The audio essence's own identity on the node: the same minted key with a
 * suffix, so the two senders of one output are provably one machine's and
 * the audio one survives a restart with the route a controller gave it.
 *
 * A suffix rather than a second minted UUID because there is nothing to
 * mint independently — an output has one identity and two flows — and a
 * `-` rather than a `:` because the node service reserves the colon for its
 * own `<app>:<key>` namespacing and refuses a key carrying one. */
static char *audio_nmos_key = NULL;

/* Whether the audio sender is on the node right now.
 *
 * Kept because a *report* about a resource the node has no record of is
 * refused — rightly — and an app that keeps reporting on one it has already
 * taken off asks the same refused question for ever. The node service's
 * client now drops a refused report rather than retrying it, but the honest
 * fix is on this side: do not tell the node about an essence this output is
 * not offering. */
static bool audio_advertised = false;

/* OBS-22: the PyroWave twin's identity on the node — the minted key with
 * `LL_TWIN_KEY_SUFFIX`, as the audio sender's is — and whether it is on the
 * node now. On the node while its box is ticked beside an uncompressed
 * picture, sending or not; off it when the box is unticked. */
static char *twin_nmos_key = NULL;
static bool twin_advertised = false;

/*
 * OBS-13: what the node is told comes from the transmission, not the
 * settings.
 *
 * At the 2026-09-26 bench the output was sending ST 2110-20, the operator
 * chose PyroWave in the panel, and every settings change re-registered the
 * sender from the settings — so the node said `video/pyrowave` while the
 * wire carried raw, Bench patched a PyroWave tile to it, and the tile
 * showed NO SIGNAL. Now, while a transmission runs, the node is given its
 * own descriptions and what it was started with (`ll_carriage_advertised`),
 * and a settings change reaches the node only when it reaches the wire.
 * Stopped, the node is given what the next start would send: a controller
 * enabling a stopped sender *is* that start.
 *
 * Kept here rather than read off the sender, because the settings callback
 * that re-advertises runs on OBS's UI thread and the sender is freed on
 * whichever thread stops it. `lock` also serializes registrations, so a
 * prediction cannot land after the running description it predates.
 */
static struct {
	pthread_mutex_t lock;
	bool sending;
	struct ll_carriage carriage;
	/* The running sender's own single-essence descriptions, video then
	 * audio; the audio one NULL when the transmission carries none. */
	char *sdp[2];
	/* OBS-22: the running twin's description, NULL when it is not
	 * sending. */
	char *twin_sdp;
} advert = {.lock = PTHREAD_MUTEX_INITIALIZER};

/* The settings window, guarded because the node thread redraws it while
 * the UI thread may be swapping it for a new one. */
static pthread_mutex_t window_lock = PTHREAD_MUTEX_INITIALIZER;

/* Set when the panel's status has changed under it (a start, a stop, a
 * restart); the node thread redraws the window. From that thread rather
 * than the one that set it, because the start that sets it may be running
 * inside the window's own settings callback, and redrawing a properties
 * view from inside its own callback rebuilds the widget being edited. */
static volatile bool panel_redraw_due = false;

/* What the operator's Send box last said, as acted on. The settings window
 * edits the output's own settings object, so the old value cannot be read
 * back afterwards; without this, any edit in a panel whose Send is unticked
 * stopped a transmission a controller had started. */
static bool send_applied = false;

static pthread_t node_thread;
static bool node_thread_running = false;
static volatile bool node_thread_stop = false;

/* ------------------------------------------------------------------ */
/* Settings, and where they live                                       */
/* ------------------------------------------------------------------ */

/*
 * The module's own config file.
 *
 * `obs_module_config_path` is the per-user directory OBS gives a plugin for
 * exactly this. Deliberately *not* the scene collection: see decision 1.
 */
static char *config_file(void)
{
	return obs_module_config_path("output.json");
}

/*
 * Where the running sender's stream description is written: `sdp` into the
 * file `name` beside the settings, or the file removed when `sdp` is NULL.
 *
 * The far end needs an SDP, and "copy it out of the OBS log" is not a path
 * an operator should be asked to walk. This is a file, beside the output's
 * settings, written when the transmission starts and removed when it stops
 * — so its presence is also the plainest possible answer to "is this
 * machine sending?". The manual path is first-class here, not a fallback
 * for when NMOS is missing.
 */
static void write_description(const char *name, const char *sdp)
{
	char *path = obs_module_config_path(name);
	if (!path)
		return;
	if (!sdp) {
		os_unlink(path);
		bfree(path);
		return;
	}
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	if (os_quick_write_utf8_file(path, sdp, strlen(sdp), false))
		blog(LOG_INFO, "[lunalux] the stream description is in %s", path);
	else
		blog(LOG_WARNING, "[lunalux] could not write the stream description to %s", path);
	bfree(path);
}

static void write_sdp_file(const char *sdp)
{
	write_description("program.sdp", sdp);
}

/* OBS-22: the twin's own description, beside the picture's, while it
 * sends — the manual path to it, as `program.sdp` is to the picture. */
static void write_twin_sdp_file(const char *sdp)
{
	write_description("program-pyrowave.sdp", sdp);
}

static obs_data_t *load_settings(void)
{
	char *path = config_file();
	obs_data_t *settings = path ? obs_data_create_from_json_file_safe(path, "bak") : NULL;
	bfree(path);
	return settings ? settings : obs_data_create();
}

static void save_settings(obs_data_t *settings)
{
	char *path = config_file();
	if (!path)
		return;
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	if (!obs_data_save_json_safe(settings, path, "tmp", "bak"))
		blog(LOG_WARNING, "[lunalux] could not save the output settings to %s", path);
	bfree(path);
}

static void output_defaults(obs_data_t *settings)
{
	/*
	 * OBS-FIX-02: a multicast default here needs an interface default
	 * to go with it, or "enable the output" on a fresh install sends
	 * into whichever NIC the kernel's routing table happens to prefer —
	 * on a multi-homed 2110 machine, rarely the media network, and with
	 * nothing to join the group at the far end even when it is. Loopback
	 * needs no such pairing: 127.0.0.0/8 is routed via `lo0`
	 * unconditionally, so it sends on *any* machine regardless of what
	 * the interface setting says, which is exactly why the engine's own
	 * tools (`lunalux-pattern`, Bench) reach for it as the "does this
	 * send at all" default. The administratively-scoped `239.21.10.0/24`
	 * block and port 5004 (this project's own starting group) are still
	 * a starting point to type in, not a guess at the operator's plan —
	 * they are just no longer what a fresh install sends without being
	 * asked to.
	 */
	obs_data_set_default_string(settings, S_DESTINATION, "127.0.0.1:5004");
	/* Left empty, paired with the loopback default above: an explicit
	 * interface here would make the pairing wrong again the moment it
	 * named a real NIC, since a socket forced onto one interface cannot
	 * also reach 127.0.0.1. Empty is "let the kernel route", which for a
	 * loopback destination is always `lo0`. */
	obs_data_set_default_string(settings, S_INTERFACE, "");
	obs_data_set_default_string(settings, S_LABEL, "");
	obs_data_set_default_bool(settings, S_SEND, false);
	/* Video and audio on by default: a program feed with no sound is half
	 * a product, and a plant that wants one essence alone can say so. */
	obs_data_set_default_bool(settings, S_VIDEO, true);
	obs_data_set_default_bool(settings, S_AUDIO, true);
	/* Empty means "two ports past the video", which is this project's own
	 * spacing and leaves the video flow's RTCP the port in between. */
	obs_data_set_default_string(settings, S_AUDIO_DESTINATION, "");
	obs_data_set_default_int(settings, S_AUDIO_CHANNELS, 2);
	/* An ordinary 2110-30 essence. The embed carve is a deliberate
	 * choice for a converter, not something to hand somebody who asked
	 * for stereo. */
	obs_data_set_default_string(settings, S_AUDIO_SHAPE, AUDIO_SHAPE_2110);
	/* OBS-20, the owner's ruling: Low, the least delay. An output that
	 * saved Normal or High keeps it; one that never chose gets Low. Normal
	 * and High are for machines that pause (OBS-15's soak). */
	obs_data_set_default_string(settings, S_AUDIO_MARGIN, AUDIO_MARGIN_LOW);
	/* OBS-20: the live take (LAT-03), the owner's lean. */
	obs_data_set_default_string(settings, S_TAKE, TAKE_LIVE);
	/* OBS-10: uncompressed unless somebody chooses otherwise, which is
	 * what every converter on a plant can take. 4 bpp is camera
	 * content's working figure and the wall's `--resend-bpp` default. */
	obs_data_set_default_string(settings, S_CODEC, CODEC_RAW);
	obs_data_set_default_double(settings, S_BPP, 4.0);
	/* OBS-18: standard-size packets, which every receiver takes. */
	obs_data_set_default_bool(settings, S_LARGE_PACKETS, false);
	/* OBS-22: one picture unless somebody asks for the twin. */
	obs_data_set_default_bool(settings, S_TWIN, false);
	obs_data_set_default_double(settings, S_TWIN_BPP, 4.0);
}

/* The codec the settings name, or NULL for uncompressed. */
static const char *codec_of(obs_data_t *settings)
{
	const char *codec = obs_data_get_string(settings, S_CODEC);
	if (!codec || !codec[0] || strcmp(codec, CODEC_RAW) == 0)
		return NULL;
	return codec;
}

/* This machine's name without its domain, or "" when it has none.
 * `studio-mac.local` reads as a machine; `studio-mac` reads as a name. A
 * controller's routing grid wants the second. */
static void short_host(char *out, size_t len)
{
	char host[128] = {0};
	if (gethostname(host, sizeof(host) - 1) != 0)
		host[0] = '\0';
	char *domain = strchr(host, '.');
	if (domain)
		*domain = '\0';
	snprintf(out, len, "%s", host);
}

/* The name this output is advertised by when nobody has chosen one. */
static void default_label(char *out, size_t len)
{
	char host[128];
	short_host(host, sizeof(host));
	if (host[0])
		snprintf(out, len, "%s — OBS", host);
	else
		snprintf(out, len, "OBS Program");
}

/* OBS-22: the twin's rate, 4 bpp when the settings say nothing usable. */
static double twin_bpp_of(obs_data_t *settings)
{
	const double bpp = obs_data_get_double(settings, S_TWIN_BPP);
	return bpp > 0.0 ? bpp : 4.0;
}

static const char *label_of(obs_data_t *settings, char *scratch, size_t len)
{
	const char *chosen = obs_data_get_string(settings, S_LABEL);
	if (chosen && chosen[0])
		return chosen;
	default_label(scratch, len);
	return scratch;
}

/*
 * The speaker layout OBS expresses a channel count as, or zero for a count
 * it cannot.
 *
 * Not a cast, which is what this was first written as and what would have
 * shipped a real fault: `speaker_layout` is not a channel count. Its values
 * run 1..6 and then **jump to 8**, because OBS has no seven-channel layout,
 * so casting 7 would name no layout at all and libobs would read it as
 * unknown — asking for a block of a size this output would then read past.
 * The list of counts the panel offers is this function's domain and nothing
 * else, so the two cannot drift.
 */
static enum speaker_layout speakers_for(long channels)
{
	switch (channels) {
	case 1:
		return SPEAKERS_MONO;
	case 2:
		return SPEAKERS_STEREO;
	case 3:
		return SPEAKERS_2POINT1;
	case 4:
		return SPEAKERS_4POINT0;
	case 5:
		return SPEAKERS_4POINT1;
	case 6:
		return SPEAKERS_5POINT1;
	case 8:
		return SPEAKERS_7POINT1;
	default:
		return SPEAKERS_UNKNOWN;
	}
}

/* ------------------------------------------------------------------ */
/* The machine's clock, and the audio shape                            */
/* ------------------------------------------------------------------ */

/*
 * Whether this output is carving its audio for a converter's SDI input.
 *
 * Off by default and deliberately: an ordinary 2110-30 receiver wants
 * stereo at 1 ms, and 125 us packets cost eight times the datagrams for
 * the same sound.
 */
static bool embedding(obs_data_t *settings)
{
	const char *shape = obs_data_get_string(settings, S_AUDIO_SHAPE);
	return shape && (strcmp(shape, AUDIO_SHAPE_EMBED) == 0 ||
			 strcmp(shape, AUDIO_SHAPE_EMBED_ALL) == 0);
}

/* The embed carve with the mix on every pair (OBS-06). */
static bool replicating(obs_data_t *settings)
{
	const char *shape = obs_data_get_string(settings, S_AUDIO_SHAPE);
	return shape && strcmp(shape, AUDIO_SHAPE_EMBED_ALL) == 0;
}

/* The mix channel count the settings ask for, as `config_from` reads it. */
static long mix_channels(obs_data_t *settings)
{
	long channels = obs_data_get_int(settings, S_AUDIO_CHANNELS);
	return speakers_for(channels) == SPEAKERS_UNKNOWN ? 2 : channels;
}

/* A sample peak as dBFS, for people. */
static double peak_dbfs(float peak)
{
	return peak > 0.0f ? 20.0 * log10((double)peak) : -INFINITY;
}

/*
 * The one frame rate a Blackmagic 2110 converter has been measured to
 * refuse. It answers the IS-05 patch with a bare `400` ("SDP format
 * refused") at 720p and 1080p alike, and takes the same stream at 60
 * (NMOS-FIX-01, 2026-09-21; again at the 2026-09-23 bench). That 400 goes
 * to whoever sent the patch, never to OBS — so this output can only say it
 * in advance. Only the measured rate: guessing at 25 or 29.97 would be
 * warning about something nobody has seen.
 */
static bool converter_refuses_rate(uint32_t fps_num, uint32_t fps_den)
{
	return fps_den != 0 && fps_num == 30 * fps_den;
}

/*
 * The engine whose media clock this output should send on.
 *
 * ADR 0030 §7 in one function: read this machine's PTP clock if its
 * service is running, and otherwise the system clock. **No follower is
 * started here under any circumstance** (§1) — a plugin that opened its
 * own PTP port would be a second opinion of the time on a machine that
 * has one, which is the whole thing ADR 0030 exists to end.
 *
 * `*owned` says whether the caller must free what it got. The module's
 * engine is shared and outlives every output; a host-clock engine is this
 * transmission's and is freed with it.
 *
 * `why` takes a sentence for the log and the panel, always — the operator
 * should be able to tell "PTP is off on this machine" from "PTP is on and
 * this stream is on it" without reading an SDP.
 */
static LlEngine *clock_engine(bool *owned, char *why, size_t why_len)
{
	*owned = false;
	LlEngine *host = lunalux_engine_new_on_host_clock();
	if (host) {
		*owned = true;
		snprintf(why, why_len, "this machine's PTP clock");
		return host;
	}
	/* Not an error: a machine nobody has switched PTP on for is the
	 * ordinary case, and the stream is still perfectly good — it just
	 * says `localmac`, which is the truth. */
	blog(LOG_INFO, "[lunalux] sending on the system clock — %s", lunalux_last_error());
	snprintf(why, why_len, "this machine's system clock (free-running)");
	return lunalux_engine();
}

/* ------------------------------------------------------------------ */
/* Colour                                                              */
/* ------------------------------------------------------------------ */

/*
 * What LunaLux may honestly declare about the canvas OBS is compositing.
 *
 * The source's rule, from the other side: the one unacceptable outcome is
 * pixels labelled with a colorimetry they do not have. OBS composites in
 * one of five colorspaces; ST 2110-20 can carry the two SDR ones truthfully
 * today. The BT.2100 pair are split by transfer function, which the SDP
 * carries in a field (`TCS`) the engine does not surface, so declaring
 * BT.2100 would be a claim LunaLux cannot make — and sRGB is not a
 * broadcast colorimetry at all.
 *
 * Returns false and fills `why` when the canvas cannot be described.
 */
static bool colorimetry_for(enum video_colorspace canvas, LlColorimetry *out, char *why,
			    size_t why_len)
{
	switch (canvas) {
	case VIDEO_CS_DEFAULT:
	case VIDEO_CS_709:
		*out = LlColorimetry_Bt709;
		return true;
	case VIDEO_CS_601:
		*out = LlColorimetry_Bt601;
		return true;
	case VIDEO_CS_SRGB:
		snprintf(why, why_len,
			 "OBS is compositing in sRGB.\n"
			 "ST 2110-20 describes broadcast colorimetry, and sRGB is not one of "
			 "them.\n"
			 "Set Settings → Advanced → Color Space to Rec. 709.");
		return false;
	case VIDEO_CS_2100_PQ:
	case VIDEO_CS_2100_HLG:
		snprintf(why, why_len,
			 "OBS is compositing in Rec. 2100 (HDR).\n"
			 "LunaLux does not carry the transfer function in its stream "
			 "description yet, so it will not label these pixels and will not "
			 "guess.\n"
			 "Set Settings → Advanced → Color Space to Rec. 709 to send this "
			 "canvas.");
		return false;
	}
	snprintf(why, why_len, "OBS is compositing in a colorspace LunaLux does not recognise.");
	return false;
}

static const char *colorimetry_name(LlColorimetry declared)
{
	switch (declared) {
	case LlColorimetry_Bt601:
		return "BT.601";
	case LlColorimetry_Bt709:
		return "BT.709";
	case LlColorimetry_Bt2020:
		return "BT.2020";
	case LlColorimetry_Bt2100:
		return "BT.2100";
	case LlColorimetry_Unspecified:
		return "unspecified";
	}
	return "unknown";
}

/* ------------------------------------------------------------------ */
/* The NMOS side                                                       */
/* ------------------------------------------------------------------ */

static void set_status(struct lunalux_output *ctx, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vsnprintf(ctx->status, sizeof(ctx->status), fmt, args);
	va_end(args);
}

/*
 * Fill a sender configuration from the settings and the canvas.
 *
 * The geometry and rate are *OBS's*, never the operator's to type: sending
 * something other than what the canvas is would mean scaling, and a scaler
 * in this path is a second picture and a second opinion about colour. The
 * canvas is the program; the output carries it.
 *
 * Returns false and fills `why` if this canvas cannot be sent as it is.
 */
/*
 * Where the audio essence goes, given the settings.
 *
 * An empty setting means "two ports past the video", which is the spacing
 * every other LunaLux sender uses and which leaves the video flow's RTCP
 * the port in between. Writing the default out into `out` rather than
 * leaving it implicit matters: it is what the panel, the log and the NMOS
 * registration all quote, and an operator on the other end of the plant has
 * to be told a port rather than a rule.
 *
 * Returns false if audio is switched off, or if the video destination is
 * not something a port can be counted from.
 */
static bool audio_destination_of(obs_data_t *settings, char *out, size_t len)
{
	if (!obs_data_get_bool(settings, S_AUDIO))
		return false;

	const char *chosen = obs_data_get_string(settings, S_AUDIO_DESTINATION);
	if (chosen && chosen[0]) {
		snprintf(out, len, "%s", chosen);
		return true;
	}

	const char *video = obs_data_get_string(settings, S_DESTINATION);
	if (!video || !video[0])
		return false;
	const char *colon = strrchr(video, ':');
	if (!colon)
		return false;
	const int port = atoi(colon + 1);
	if (port <= 0 || port + 2 > 65535)
		return false;
	snprintf(out, len, "%.*s:%d", (int)(colon - video), video, port + 2);
	return true;
}

/* LUNALUX_OBS_CODEC_PGROUPS: see its define. */
static bool codec_pgroups_forced(void)
{
	const char *forced = getenv(CODEC_PGROUPS_ENV);
	return forced && *forced && strcmp(forced, "0") != 0;
}

/*
 * OBS-11: the 4:4:4 format to ask libobs for, given the canvas's own.
 *
 * libobs converts an output's frames on the CPU (swscale, on its video
 * thread) whenever the output asks for something other than the canvas's
 * Color Format — so a canvas already in I444 or P416 is asked for exactly
 * that, and costs no conversion at all. Otherwise: I444 from an 8-bit
 * canvas (OBS's default NV12 among them), because 16-bit samples of an
 * 8-bit picture would be twice the bytes through that conversion for no
 * more picture; P416 from anything deeper, so none of its bits is lost.
 */
static enum video_format planar_format_for(enum video_format canvas)
{
	switch (canvas) {
	case VIDEO_FORMAT_P416:
	case VIDEO_FORMAT_P010:
	case VIDEO_FORMAT_I010:
	case VIDEO_FORMAT_P216:
	case VIDEO_FORMAT_I210:
	case VIDEO_FORMAT_I412:
	case VIDEO_FORMAT_YA2L:
	case VIDEO_FORMAT_V210:
	case VIDEO_FORMAT_R10L:
		return VIDEO_FORMAT_P416;
	default:
		return VIDEO_FORMAT_I444;
	}
}

/*
 * OBS-15: what one *Audio safety margin* setting means, in full — the
 * audio-drift loop's own target/hand-off/queue (see `audio-drift.h` for
 * how the three relate) and the audio ring the engine gives this host room
 * in.
 *
 * Low is exactly this plugin's behaviour before OBS-15 — the macros — so
 * an operator who never touches the new setting sees no change.
 *
 * It no longer sizes the video (LAT-02; see `LIVE_FRAME_QUEUE`).
 */
struct ll_audio_margin {
	double target_ms, handoff_ms, queue_ms;
	uint32_t ring_ms;
};

/*
 * LAT-02: how many frames the sender's queue holds — one, at every margin.
 *
 * OBS-15 sized it from the audio margin (four frames at Normal, nine at
 * High) so a stall on OBS's video thread would be absorbed the way the
 * audio ring absorbs one on its audio thread. A queue can only do that
 * from frames it is already holding, and holding a frame is a frame of
 * latency: OBS hands over one frame a period and the sender sends one a
 * slot, so whatever backlog a burst leaves — OBS catching up after a stall
 * delivers its frames back to back — stays for the rest of the run.
 * LAT-02 measured that queue at 1.3–3.2 frames of a 1080p60 output's
 * latency, varying from run to run with the start. Sound cannot skip; a
 * picture can, so for video a stall costs a counted missing frame instead
 * (the sender's `slots_skipped`) and a burst costs the older frames
 * (`frames_dropped_queue_full`), never a permanent delay.
 *
 * `LUNALUX_OBS_FRAME_QUEUE=<n>` sets another depth for a comparison run
 * (0 is the engine's own default of three).
 */
#define LIVE_FRAME_QUEUE 1u
#define FRAME_QUEUE_ENV "LUNALUX_OBS_FRAME_QUEUE"

static uint32_t frame_queue_frames(void)
{
	const char *forced = getenv(FRAME_QUEUE_ENV);
	if (forced && *forced)
		return (uint32_t)strtoul(forced, NULL, 10);
	return LIVE_FRAME_QUEUE;
}

/*
 * LAT-03: the sender takes OBS's frames live — the newest one waiting, as
 * late as it can still meet its slot, the older ones passed over and
 * counted (`frames_superseded`) — rather than every frame in order, a frame
 * period ahead. OBS's picture is live: the frame it has now is the one to
 * send. LAT-02's one-frame queue already sheds a burst at hand-over; what
 * the live take adds is the moment, which a queued take leaves a whole
 * period before the slot once a start-up hiccup has put the stream there.
 *
 * `LUNALUX_OBS_TAKE=queued` takes every frame in order, for a comparison
 * run.
 */
#define TAKE_ENV "LUNALUX_OBS_TAKE"

/* OBS-20: the take setting, *Lowest latency* (live) or *Smoothest*
 * (queued), unless TAKE_ENV says otherwise for a comparison run. */
static uint32_t take_wanted(obs_data_t *settings)
{
	const char *forced = getenv(TAKE_ENV);
	const char *take = forced && *forced ? forced : obs_data_get_string(settings, S_TAKE);
	return take && strcmp(take, TAKE_QUEUED) == 0 ? LL_TAKE_QUEUED : LL_TAKE_LIVE;
}

/*
 * OBS-20: the sound straight from OBS's mix, not through libobs's raw
 * output. That path (`default_raw_audio_callback`) pushes each mix block
 * into a buffer and hands on only what is *more* than one block, so up to
 * a block (21.3 ms at 48 kHz) waits there for the next. Connected to the
 * mix directly, each block arrives as it is mixed.
 *
 * `LUNALUX_OBS_AUDIO_FROM_RAW=1` takes it through the raw output, as
 * before OBS-20, for a comparison run.
 */
#define AUDIO_FROM_RAW_ENV "LUNALUX_OBS_AUDIO_FROM_RAW"

static bool audio_from_mix_wanted(void)
{
	const char *forced = getenv(AUDIO_FROM_RAW_ENV);
	return !(forced && strcmp(forced, "1") == 0);
}

/*
 * OBS-19: the picture waits for its sound (`lipsync.h`).
 * `LUNALUX_OBS_LIPSYNC_HOLD=0` sends it as soon as it comes, for a
 * comparison run.
 */
#define LIPSYNC_HOLD_ENV "LUNALUX_OBS_LIPSYNC_HOLD"

static bool lipsync_hold_wanted(void)
{
	const char *forced = getenv(LIPSYNC_HOLD_ENV);
	return !(forced && strcmp(forced, "0") == 0);
}

static struct ll_audio_margin margin_of(const char *setting)
{
	double target_ms = LUNALUX_DRIFT_TARGET_MS;
	if (setting && strcmp(setting, AUDIO_MARGIN_NORMAL) == 0)
		target_ms = 60.0;
	else if (setting && strcmp(setting, AUDIO_MARGIN_HIGH) == 0)
		target_ms = 150.0;

	struct ll_audio_margin margin;
	margin.target_ms = target_ms;
	/* OBS's own ~21 ms block, and the frame the sender pulls ahead
	 * catching up after a stall — the shape of the two sides' timing,
	 * not the margin choice, so it does not scale with `target_ms`. */
	margin.handoff_ms = target_ms + 60.0;
	/* Headroom under the engine's ring so a push is never refused. */
	margin.ring_ms = (uint32_t)(margin.handoff_ms + 20.0);
	/* How much further a *sender*-side stall is waited out beyond
	 * hand-off — the same 170 ms beyond hand-off Low always had. */
	margin.queue_ms = margin.handoff_ms + 170.0;

	return margin;
}

static bool config_from(obs_data_t *settings, struct obs_video_info *ovi, LlSenderConfig *config,
			char *iface_scratch, size_t iface_scratch_len, char *audio,
			size_t audio_len, char *why, size_t why_len)
{
	if (!obs_get_video_info(ovi)) {
		snprintf(why, why_len, "OBS has no video output configured yet.");
		return false;
	}
	if (ovi->output_width % 2 != 0) {
		snprintf(why, why_len,
			 "The canvas is %u pixels wide, which is odd.\n"
			 "ST 2110-20's 4:2:2 pixel groups carry two pixels each, so an odd "
			 "width cannot be carried.\n"
			 "Set an even output resolution in Settings → Video.",
			 ovi->output_width);
		return false;
	}

	LlColorimetry colorimetry;
	if (!colorimetry_for(ovi->colorspace, &colorimetry, why, why_len))
		return false;

	memset(config, 0, sizeof(*config));
	config->name = "OBS";
	config->destination = obs_data_get_string(settings, S_DESTINATION);
	config->interface = lunalux_normalize_interface(obs_data_get_string(settings, S_INTERFACE),
							iface_scratch, iface_scratch_len);
	config->width = ovi->output_width;
	config->height = ovi->output_height;
	config->fps_num = ovi->fps_num;
	config->fps_den = ovi->fps_den;
	config->colorimetry = colorimetry;
	config->ttl = 0;
	config->multicast_loop = 0;
	/* OBS-15: the same margin the drift loop is set up with below sizes
	 * the engine's own audio ring. LAT-02: the video queue is one frame
	 * whatever the margin — see `LIVE_FRAME_QUEUE`. */
	{
		const struct ll_audio_margin margin =
			margin_of(obs_data_get_string(settings, S_AUDIO_MARGIN));
		config->audio_ring_ms = margin.ring_ms;
		config->frame_queue_frames = frame_queue_frames();
	}
	config->take = take_wanted(settings);
	/* OBS-10: the codec, where plugins are, and the rate. Ignored by the
	 * engine for an uncompressed sender. */
	config->codec = codec_of(settings);
	config->codec_dir = ll_codec_dir();
	/* OBS-11: a codec takes planar 4:4:4, written straight into its own
	 * frames. Only a codec: ST 2110-20 is pgroups. */
	config->frames = (config->codec && !codec_pgroups_forced()) ? LL_FRAMES_PLANAR_444
								    : LL_FRAMES_PGROUPS;
	{
		double bpp = obs_data_get_double(settings, S_BPP);
		if (bpp <= 0.0)
			bpp = 4.0;
		config->bpp_x1000 = (uint32_t)llround(bpp * 1000.0);
	}

	/*
	 * The audio essence. `audio_destination` is a pointer into `audio`,
	 * which the caller owns for as long as it uses the config — the same
	 * borrowing rule every other string in it follows.
	 */
	if (audio_destination_of(settings, audio, audio_len)) {
		config->audio_destination = audio;
		/* Eight is where this stops: OBS's own speaker layouts go no
		 * wider, and a channel count libobs cannot lay out is one this
		 * output could never fill. A count outside that set falls back
		 * to stereo rather than refusing — a number somebody edited
		 * into a settings file by hand should not stop a program
		 * feed. */
		const long channels = mix_channels(settings);
		/* The wire shape, which is not always the mix's (OBS-05).
		 * Under the embed carve the essence is 16 channels at 125 us
		 * whatever OBS is mixing, and `raw_audio` fans the mix into
		 * it — libobs cannot lay out sixteen channels itself, its
		 * widest is 7.1. */
		if (embedding(settings)) {
			config->audio_channels = EMBED_CHANNELS;
			config->audio_packet_time_us = EMBED_PACKET_TIME_US;
		} else {
			config->audio_channels = (uint16_t)channels;
			config->audio_packet_time_us = 0;
		}
	} else {
		config->audio_destination = NULL;
		config->audio_channels = 0;
		config->audio_packet_time_us = 0;
	}

	/* OBS-17: Send video off is the sound alone — and with Send audio off
	 * too, nothing at all, which is said rather than started. */
	if (!obs_data_get_bool(settings, S_VIDEO)) {
		if (!config->audio_destination) {
			snprintf(why, why_len, "%s", obs_module_text("Output.NothingToSend"));
			return false;
		}
		config->audio_only = 1;
	} else if (obs_data_get_bool(settings, S_LARGE_PACKETS)) {
		/* OBS-18: the engine refuses it, naming both numbers, when the
		 * media interface's MTU cannot carry it. */
		config->payload_budget = LARGE_PACKET_BUDGET;
	}
	return true;
}

/*
 * OBS-13: what these settings would put on the wire — every field
 * `ll_carriage_diff` compares, resolved the way `config_from` resolves it,
 * so an empty interface or audio destination compares as what it means.
 */
static void carriage_of(obs_data_t *settings, struct ll_carriage *out)
{
	memset(out, 0, sizeof(*out));
	const char *codec = codec_of(settings);
	snprintf(out->codec, sizeof(out->codec), "%s", codec ? codec : "");
	out->bpp = obs_data_get_double(settings, S_BPP);
	if (out->bpp <= 0.0)
		out->bpp = 4.0;
	const char *destination = obs_data_get_string(settings, S_DESTINATION);
	snprintf(out->destination, sizeof(out->destination), "%s", destination ? destination : "");
	char iface_scratch[64];
	const char *iface = lunalux_normalize_interface(obs_data_get_string(settings, S_INTERFACE),
							iface_scratch, sizeof(iface_scratch));
	snprintf(out->interface, sizeof(out->interface), "%s", iface ? iface : "");
	out->video = obs_data_get_bool(settings, S_VIDEO);
	out->large_packets = obs_data_get_bool(settings, S_LARGE_PACKETS);
	out->audio = audio_destination_of(settings, out->audio_destination,
					  sizeof(out->audio_destination));
	out->mix = mix_channels(settings);
	const char *shape = obs_data_get_string(settings, S_AUDIO_SHAPE);
	snprintf(out->shape, sizeof(out->shape), "%s", shape ? shape : "");
	const char *margin = obs_data_get_string(settings, S_AUDIO_MARGIN);
	snprintf(out->margin, sizeof(out->margin), "%s", margin ? margin : "");
	snprintf(out->take, sizeof(out->take), "%s",
		 take_wanted(settings) == LL_TAKE_QUEUED ? TAKE_QUEUED : TAKE_LIVE);
	/* OBS-22: only beside an uncompressed picture. */
	out->twin = ll_twin_goes(obs_data_get_bool(settings, S_TWIN), out->video, out->codec);
	out->twin_bpp = twin_bpp_of(settings);
}

/*
 * OBS-22: the twin's configuration, from the picture's — the same canvas,
 * clock, interface, take and packets, PyroWave at `bpp`, no sound, and
 * `LL_TWIN_PORT_OFFSET` ports along the picture's group. `destination` is
 * the caller's buffer the configuration points into. False when the
 * picture's destination has no port that far along.
 *
 * Pixel groups, not planar: libobs gives an output one format, and the
 * picture beside it is uncompressed, so the twin takes a copy of the
 * picture's own packed frame and its session unpacks it (OBS-10's path).
 */
static bool twin_config_of(const LlSenderConfig *picture, double bpp, char *destination,
			   size_t destination_len, LlSenderConfig *out)
{
	if (!ll_twin_destination(picture->destination, destination, destination_len))
		return false;
	*out = *picture;
	out->name = "OBS PyroWave";
	out->destination = destination;
	out->audio_destination = NULL;
	out->audio_channels = 0;
	out->audio_packet_time_us = 0;
	out->audio_only = 0;
	out->codec = LL_TWIN_CODEC;
	out->codec_dir = ll_codec_dir();
	out->frames = LL_FRAMES_PGROUPS;
	out->bpp_x1000 = (uint32_t)llround(bpp * 1000.0);
	out->continue_from = NULL;
	return true;
}

/*
 * Tell this machine's node what this output is, and what it would send.
 *
 * Called at load, on every settings change, and again with the *running*
 * sender's own SDP once it is transmitting — because that one is the
 * authority: the address the flow leaves from and what the clock said at
 * session start are only knowable with the sockets open.
 *
 * `sdp` NULL asks for the prediction instead. With no node service on this
 * machine, all of this is written down and nothing happens, which is not an
 * error (ADR 0022 §"Degradation").
 */
static void advertise_essence(obs_data_t *settings, const struct ll_carriage *carriage,
			      const char *sdp, LlEssence essence)
{
	const char *key = essence == LlEssence_Audio ? audio_nmos_key : nmos_key;
	if (!key || !lunalux_node())
		return;

	/* The name is the one setting that is live: renaming a sender changes
	 * nothing on the wire. Everything else comes from `carriage` — the
	 * running transmission's, while there is one (OBS-13). */
	char scratch[160];
	const char *name = label_of(settings, scratch, sizeof(scratch));
	const char *iface = carriage->interface;

	/* One device, two senders — and a controller's routing grid is a list
	 * of labels, so each has to say which essence it is. */
	char label[224];
	snprintf(label, sizeof(label), "%s — %s", name,
		 essence == LlEssence_Audio ? "audio" : "video");
	const char *description = essence == LlEssence_Audio
					  ? "What OBS is playing on this machine, as ST 2110-30"
				  : carriage->codec[0]
					  ? "What OBS is showing on this machine, compressed, as ST 2110-22"
					  : "What OBS is showing on this machine, as ST 2110-20";

	char *described = NULL;
	if (!sdp) {
		struct obs_video_info ovi;
		LlSenderConfig config;
		char iface_scratch[64];
		char audio[128];
		char why[384];
		if (!config_from(settings, &ovi, &config, iface_scratch, sizeof(iface_scratch), audio,
				 sizeof(audio), why, sizeof(why))) {
			blog(LOG_WARNING, "[lunalux] not advertising the output: %s", why);
			return;
		}
		/* On the clock a sender started now would actually use, not
		 * on a fresh system one: a standing advertisement and a
		 * running sender deriving `ts-refclk` from two different
		 * clocks is OBS-FIX-03's bug, and PTP-02 left a note in the
		 * FFI predicting exactly this moment. */
		bool owned = false;
		char clock_why[96];
		LlEngine *clock = clock_engine(&owned, clock_why, sizeof(clock_why));
		described = lunalux_sender_describe(clock, &config, essence);
		if (owned)
			lunalux_engine_free(clock);
	} else {
		/* The running sender's own description, cut to one essence —
		 * the authority, and what a controller reads to route from
		 * this flow. */
		described = (char *)sdp;
	}
	if (!described) {
		/* An essence this output is not carrying is not a failure to
		 * report on a timer; it is the operator's own setting. */
		return;
	}

	int rc = lunalux_node_register_sender(lunalux_node(), key, label, description, described,
					      (iface && iface[0]) ? iface : NULL,
					      /* controllable: the whole point — a
					       * controller enabling it is what
					       * starts the transmission. */
					      1);
	if (rc != LL_OK)
		blog(LOG_WARNING, "[lunalux] could not advertise the output's %s: %s",
		     essence == LlEssence_Audio ? "audio" : "video", lunalux_last_error());
	else if (essence == LlEssence_Audio)
		audio_advertised = true;
	if (described != sdp)
		lunalux_string_free(described);
}

/*
 * OBS-16: the audio sender while audio is off — still on the node, not
 * transmitting, and described by what switching it on would send.
 *
 * O-04 *removed* it, on the rule "an essence not carried is not offered".
 * But a controller that disables a sender expects to find it again to
 * enable it: after a disable, the re-enable answered 404, and only the
 * panel could bring the sound back. So it stays, as an inactive sender
 * (`master_enable: false`), and enabling it over IS-05 is what switches the
 * audio on (`pump_audio_node`). The description is the prediction a start
 * with audio on would send — `settings` with Audio ticked, defaults
 * included, so every other field reads exactly as `config_from` would read
 * it.
 */
static void advertise_audio_off(obs_data_t *settings, const struct ll_carriage *carriage)
{
	if (!audio_nmos_key)
		return;
	obs_data_t *on = obs_data_get_defaults(settings);
	obs_data_apply(on, settings);
	obs_data_set_bool(on, S_AUDIO, true);
	advertise_essence(on, carriage, NULL, LlEssence_Audio);
	obs_data_release(on);
	/* Offered, and honestly not sending — which is also what a panel that
	 * switched the audio off tells a controller. */
	if (audio_advertised)
		lunalux_node_sender_transmitting(lunalux_node(), audio_nmos_key, 0);
}

/*
 * OBS-17: the video sender while Send video is off — OBS-16's rule for the
 * sound, for the picture. Still on the node, not transmitting, described by
 * what a start with video on would send; a controller enabling it is what
 * turns the picture back on (`pump_node`).
 */
static void advertise_video_off(obs_data_t *settings, const struct ll_carriage *carriage)
{
	if (!nmos_key)
		return;
	obs_data_t *on = obs_data_get_defaults(settings);
	obs_data_apply(on, settings);
	obs_data_set_bool(on, S_VIDEO, true);
	advertise_essence(on, carriage, NULL, LlEssence_Video);
	obs_data_release(on);
	lunalux_node_sender_transmitting(lunalux_node(), nmos_key, 0);
}

/*
 * OBS-22: the twin on the node — a standing sender while its box is ticked
 * beside an uncompressed picture, described by the running twin's own
 * description while it sends and by what it would send otherwise, and off
 * the node when the box is unticked. Not controllable: it starts and stops
 * with the output and its own box, and a controller's enable that did
 * nothing would be worse than an honest refusal
 * (`lunalux_node_register_sender`). Under `advert.lock`.
 */
static void advertise_twin(obs_data_t *settings, const struct ll_carriage *wanted,
			   const struct ll_carriage *carriage, bool sending)
{
	if (!twin_nmos_key || !lunalux_node())
		return;
	const char *running = sending ? advert.twin_sdp : NULL;
	if (!wanted->twin && !running) {
		if (twin_advertised)
			lunalux_node_remove(lunalux_node(), twin_nmos_key);
		twin_advertised = false;
		return;
	}
	char *described = NULL;
	if (!running) {
		struct obs_video_info ovi;
		LlSenderConfig picture;
		char iface_scratch[64];
		char audio[128];
		char why[384];
		if (!config_from(settings, &ovi, &picture, iface_scratch, sizeof(iface_scratch), audio,
				 sizeof(audio), why, sizeof(why)))
			return;
		LlSenderConfig config;
		char destination[128];
		if (!twin_config_of(&picture, twin_bpp_of(settings), destination, sizeof(destination),
				    &config))
			return;
		bool owned = false;
		char clock_why[96];
		LlEngine *clock = clock_engine(&owned, clock_why, sizeof(clock_why));
		described = lunalux_sender_describe(clock, &config, LlEssence_Video);
		if (owned)
			lunalux_engine_free(clock);
		if (!described) {
			blog(LOG_WARNING, "[lunalux] not advertising the PyroWave twin: %s",
			     lunalux_last_error());
			return;
		}
	}
	char host[128];
	short_host(host, sizeof(host));
	char label[224];
	ll_twin_label(obs_data_get_string(settings, S_LABEL), host, label, sizeof(label));
	const char *iface = carriage->interface;
	const int rc = lunalux_node_register_sender(
		lunalux_node(), twin_nmos_key, label,
		"What OBS is showing on this machine, compressed beside the uncompressed picture, "
		"as ST 2110-22",
		running ? running : described, iface[0] ? iface : NULL, 0);
	if (rc != LL_OK)
		blog(LOG_WARNING, "[lunalux] could not advertise the PyroWave twin: %s",
		     lunalux_last_error());
	twin_advertised = rc == LL_OK;
	if (twin_advertised)
		lunalux_node_sender_transmitting(lunalux_node(), twin_nmos_key, running ? 1 : 0);
	lunalux_string_free(described);
}

/*
 * Advertise both essences.
 *
 * While a transmission runs, each essence is advertised with the running
 * sender's own description and what it was started with; stopped, with the
 * prediction from `settings`. A settings change made while sending reaches
 * the node when it reaches the wire and not before (OBS-13) — the name on
 * the network excepted, which is only a name.
 *
 * An essence this output is not carrying stays on the node as an inactive
 * sender (OBS-16's `advertise_audio_off`, OBS-17's `advertise_video_off`),
 * so a controller that switched it off can switch it on again.
 */
static void advertise(obs_data_t *settings)
{
	if (!lunalux_node())
		return;

	struct ll_carriage wanted;
	carriage_of(settings, &wanted);

	pthread_mutex_lock(&advert.lock);
	const bool sending = advert.sending;
	const struct ll_carriage *carriage =
		ll_carriage_advertised(sending ? &advert.carriage : NULL, &wanted);
	const LlEssence essences[2] = {LlEssence_Video, LlEssence_Audio};
	for (int i = 0; i < 2; i++) {
		const char *sdp = sending ? advert.sdp[i] : NULL;
		/* Running without that essence, or stopped with its Send box
		 * off: offered, inactive (OBS-16 for the sound, OBS-17 for the
		 * picture). */
		const bool off = sending ? !sdp
					 : !(essences[i] == LlEssence_Audio ? wanted.audio : wanted.video);
		if (essences[i] == LlEssence_Audio && off) {
			advertise_audio_off(settings, carriage);
			continue;
		}
		if (essences[i] == LlEssence_Video && off) {
			advertise_video_off(settings, carriage);
			continue;
		}
		advertise_essence(settings, carriage, sdp, essences[i]);
	}
	advertise_twin(settings, &wanted, carriage, sending);
	pthread_mutex_unlock(&advert.lock);
}

/*
 * Record what the transmission starting now carries, or that there is
 * none (`sender` NULL). Called before the node is told anything, so the
 * next advertisement — from whichever thread — describes this.
 */
static void advert_set_running(LlSender *sender, const struct ll_carriage *carriage)
{
	pthread_mutex_lock(&advert.lock);
	for (int i = 0; i < 2; i++) {
		bfree(advert.sdp[i]);
		advert.sdp[i] = NULL;
	}
	advert.sending = sender != NULL;
	if (sender) {
		advert.carriage = *carriage;
		const LlEssence essences[2] = {LlEssence_Video, LlEssence_Audio};
		for (int i = 0; i < 2; i++) {
			char *sdp = lunalux_sender_sdp(sender, essences[i]);
			advert.sdp[i] = sdp ? bstrdup(sdp) : NULL;
			lunalux_string_free(sdp);
		}
	}
	pthread_mutex_unlock(&advert.lock);
}

/*
 * Say, in the log, whether this stream is on the control plane.
 *
 * The properties panel says it too, but a machine in a rack has no panel
 * open and its operator reads the log. "Not available" is a *fact about the
 * machine*, not a failure of this output — with nothing hosting this
 * machine's NMOS node there is no node, and an output sending to the
 * destination in its settings is unaffected. Saying so is what stops
 * somebody hunting for a plugin bug that is not there.
 *
 * Said when the output is created and each time it starts, and not on every
 * settings keystroke: it is a sentence about the machine, not a running
 * commentary.
 */
static void log_presence(void)
{
	if (!lunalux_node()) {
		blog(LOG_WARNING, "[lunalux] NMOS: not available. The LunaLux node client did "
				  "not start; this output has no control-plane presence and the "
				  "destination in its settings is how it is reached.");
		return;
	}
	int32_t attached = 0;
	char *presence = lunalux_node_presence(lunalux_node(), &attached);
	if (!presence)
		return;
	blog(attached ? LOG_INFO : LOG_WARNING, "[lunalux] %s", presence);
	lunalux_string_free(presence);
}

/* Re-advertise: the running transmission if there is one, whatever the
 * output's settings are now if not. */
static void advertise_current(void)
{
	obs_data_t *settings = obs_output_get_settings(the_output);
	if (!settings)
		return;
	advertise(settings);
	obs_data_release(settings);
}

/* ------------------------------------------------------------------ */
/* The output's lifecycle                                              */
/* ------------------------------------------------------------------ */

static const char *output_get_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Output.Name");
}

static void *output_create(obs_data_t *settings, obs_output_t *output)
{
	struct lunalux_output *ctx = bzalloc(sizeof(struct lunalux_output));
	pthread_mutex_init(&ctx->frame_lock, NULL);
	pthread_mutex_init(&ctx->twin_lock, NULL);
	ctx->output = output;
	ctx->destination = bstrdup(obs_data_get_string(settings, S_DESTINATION));
	char iface_scratch[64];
	ctx->iface = bstrdup(lunalux_normalize_interface(obs_data_get_string(settings, S_INTERFACE),
							 iface_scratch, sizeof(iface_scratch)));
	char scratch[160];
	ctx->label = bstrdup(label_of(settings, scratch, sizeof(scratch)));
	set_status(ctx, "Not sending.");
	the_context = ctx;
	return ctx;
}

/*
 * One line saying what the transmission did, written when it ends.
 *
 * The same evidence the source logs, for the other direction, and it
 * separates the three things an operator would otherwise blame on each
 * other: OBS producing frames faster than the media clock wants them
 * (`no-buffer`), the sender's own queue evicting one (`queue-full`), and
 * this machine failing to hold the pacing at all (`late`, `blocked`). The
 * last pair is P-06's question, and the reason it is printed rather than
 * hidden: a fanless Mac holds a 1080p60 flow for a while and then does not.
 */
static void log_drift(const struct lunalux_drift_report *r, bool whole_run, double obs_wait_ms);

/* The audio clock's report, read under the lock the audio thread writes it
 * under. False if this transmission has no audio. */
static bool drift_report_of(struct lunalux_output *ctx, struct lunalux_drift_report *out)
{
	pthread_mutex_lock(&ctx->frame_lock);
	const bool on = ctx->drift_on;
	if (on)
		lunalux_drift_report(&ctx->drift, out);
	pthread_mutex_unlock(&ctx->frame_lock);
	return on;
}

/* The coded bit rate since the transmission started. */
static double megabits_per_second(const struct lunalux_output *ctx, const LlSenderStats *stats)
{
	const uint64_t now = os_gettime_ns();
	if (!ctx->started_ns || now <= ctx->started_ns)
		return 0.0;
	const double seconds = (double)(now - ctx->started_ns) / 1e9;
	return (double)stats->payload_bytes * 8.0 / seconds / 1e6;
}

/*
 * LAT-02: the latency budget — this machine's stages, from the trace and
 * the sender's own figures — as `ll_budget_text` writes it.
 */
static struct ll_trace_send send_of(const struct lunalux_output *ctx, const LlSenderStats *stats)
{
	const struct ll_trace_send send = {
		.running = true,
		.compressed = stats->compressed != 0,
		.frames_taken = stats->frames_taken,
		.queue_wait_mean_ns = stats->queue_wait_mean_ns,
		.lead_mean_ns = stats->lead_mean_ns,
		.encode_mean_ns = stats->encode_mean_ns,
		.unpack_mean_ns = stats->unpack_mean_ns,
		.slots_deferred = stats->slots_deferred,
		.slots_skipped = stats->slots_skipped,
		.frames_sent = stats->frames_sent,
		.live = ctx->take == LL_TAKE_LIVE,
		.frames_superseded = stats->frames_superseded,
	};
	return send;
}

static void latency_text(const struct lunalux_output *ctx, const LlSenderStats *stats, char *out,
			 size_t len)
{
	const struct ll_trace_send send = send_of(ctx, stats);
	const uint64_t period_ns =
		ctx->info.fps_num ? 1000000000ULL * ctx->info.fps_den / ctx->info.fps_num : 0;
	struct ll_budget budget;
	ll_trace_budget(&budget);
	ll_budget_text(&budget, &send, period_ns, out, len);
}

/*
 * TOOL-08: the output's `stages` record for the run log — stages 2–6 for
 * the second since the last one. Once a second, under `frame_lock` with a
 * sender. With no log open the engine's call is one load; the window moves
 * on regardless, so the first record after logging is switched on is a
 * second, not the run.
 */
static void log_stages(struct lunalux_output *ctx, uint64_t now_ns)
{
	if (now_ns < ctx->stages_due_ns)
		return;
	ctx->stages_due_ns = now_ns + 1000000000ULL;
	LlSenderStats stats = {0};
	if (lunalux_sender_stats(ctx->sender, &stats) != LL_OK)
		return;
	const struct ll_trace_send send = send_of(ctx, &stats);
	struct ll_output_meters trace;
	ll_trace_output_meters(&trace);
	struct ll_stages record;
	ll_output_stages(&ctx->run_window, &trace, &send, &record);
	if (!record.n)
		return;
	const double frame_ms =
		ctx->info.fps_num ? 1000.0 * ctx->info.fps_den / ctx->info.fps_num : 0.0;
	lunalux_log_stages(ctx->label ? ctx->label : "LunaLux Output", frame_ms, record.names,
			   record.ms, record.n);
}

static void log_session_summary(struct lunalux_output *ctx)
{
	LlSenderStats stats = {0};
	if (!ctx->sender || lunalux_sender_stats(ctx->sender, &stats) != LL_OK)
		return;
	blog(LOG_INFO,
	     "[lunalux] transmission ended: frames from OBS %" PRIu64 ", submitted %" PRIu64
	     ", sent %" PRIu64 " | dropped no-buffer %" PRIu64 ", queue-full %" PRIu64
	     ", slots skipped %" PRIu64 " | packets %" PRIu64 ", late %" PRIu64 " (worst %" PRIu64
	     " ns), blocked %" PRIu64,
	     ctx->frames_in, stats.frames_submitted, stats.frames_sent, ctx->frames_no_buffer,
	     stats.frames_dropped_queue_full, stats.slots_skipped, stats.packets_sent,
	     stats.packets_late, stats.late_ns_max, stats.drops_send_blocked);
	if (stats.compressed)
		blog(LOG_INFO,
		     "[lunalux] %s: encode %.2f ms a frame (worst %.2f), unpack %.2f ms, "
		     "refused by the codec %" PRIu64 ", %.1f Mbit/s",
		     ctx->codec, (double)stats.encode_mean_ns / 1e6,
		     (double)stats.encode_worst_ns / 1e6, (double)stats.unpack_mean_ns / 1e6,
		     stats.frames_dropped_encode, megabits_per_second(ctx, &stats));
	/* OBS-11: this output's own pass over the pixels, on OBS's video
	 * thread — the pgroup pack or the planar fill — and what the codec
	 * was handed. A script reads the bracketed tail. */
	blog(LOG_INFO,
	     "[lunalux] frames from OBS: %s, %.3f ms a frame to write "
	     "[pixels=%s from=%s pixel_ms=%.3f surface=%d]",
	     ctx->planar_from != VIDEO_FORMAT_NONE ? "planar 4:4:4 into the codec's frames"
						   : "4:2:2 pixel groups",
	     ctx->pixel_frames ? (double)ctx->pixel_ns / (double)ctx->pixel_frames / 1e6 : 0.0,
	     ctx->planar_from != VIDEO_FORMAT_NONE ? "planar444" : "pgroups",
	     get_video_format_name(ctx->planar_from != VIDEO_FORMAT_NONE ? ctx->planar_from
									 : VIDEO_FORMAT_I210),
	     ctx->pixel_frames ? (double)ctx->pixel_ns / (double)ctx->pixel_frames / 1e6 : 0.0,
	     ctx->info.surface_path);
	/* LAT-02: the budget, a line at a time, for a script reading the log. */
	{
		char budget[2048];
		latency_text(ctx, &stats, budget, sizeof(budget));
		for (char *line = budget; line && *line;) {
			char *end = strchr(line, '\n');
			if (end)
				*end = '\0';
			blog(LOG_INFO, "[lunalux] %s", line);
			line = end ? end + 1 : NULL;
		}
	}
	/* OBS-19: what lip-sync the wire carries, by OBS's own timestamps. */
	if (ctx->av_sound_blocks && ctx->av_picture_frames) {
		const double sound_in = (double)ctx->av_sound_in_ns / (double)ctx->av_sound_blocks / 1e6;
		const double sound_wait =
			(double)ctx->av_sound_wait_ns / (double)ctx->av_sound_blocks / 1e6;
		const double picture_in =
			(double)ctx->av_picture_in_ns / (double)ctx->av_picture_frames / 1e6;
		const double picture_wait =
			(double)(stats.queue_wait_mean_ns + stats.lead_mean_ns) / 1e6;
		const double skew = (sound_in + sound_wait) - (picture_in + picture_wait);
		/* The picture's own wait for its sound, on average over the frames
		 * that went through the line. */
		const double period_ms =
			ctx->info.fps_num ? 1000.0 * ctx->info.fps_den / ctx->info.fps_num : 0.0;
		const double held =
			ctx->frames_in ? (double)ctx->hold_frames_sum / (double)ctx->frames_in : 0.0;
		const double left = skew - held * period_ms;
		blog(LOG_INFO,
		     "[lunalux] Lip-sync: OBS's sound reached this output %.1f ms after OBS made it "
		     "and waited %.1f ms more to leave; its picture %.1f ms, then %.1f ms in the "
		     "sender%s. The picture waited %.1f frames for its sound (changed %" PRIu64
		     " times, %" PRIu64 " frames dropped doing it), so the sound left %+.1f ms "
		     "against its picture (positive: late) [sound_in_ms=%.2f sound_wait_ms=%.2f "
		     "picture_in_ms=%.2f picture_wait_ms=%.2f hold_frames=%.2f skew_ms=%+.2f]",
		     sound_in, sound_wait, picture_in, picture_wait,
		     ctx->hold_on ? "" : " (the wait is off)", held, ctx->hold_changes,
		     ctx->hold_dropped, left, sound_in, sound_wait, picture_in, picture_wait, held,
		     left);
	}
	if (stats.audio_frames_pushed || stats.audio_frames_dropped) {
		/* A word rather than "-inf dBFS" for the one case this number
		 * exists to catch. */
		char level[64];
		if (ctx->audio_peak > 0.0f)
			snprintf(level, sizeof(level), "%.1f dBFS", peak_dbfs(ctx->audio_peak));
		else
			snprintf(level, sizeof(level), "silent — OBS sent only zeros");
		blog(LOG_INFO,
		     "[lunalux] audio ended: sample frames from OBS %" PRIu64 ", dropped %" PRIu64
		     ", silence %" PRIu64 ", clipped samples %" PRIu64
		     " | buffer peak %" PRIu32 " frames (%.1f ms) | programme peak %s",
		     stats.audio_frames_pushed, stats.audio_frames_dropped,
		     stats.audio_frames_silence, stats.audio_samples_clipped,
		     stats.audio_buffer_peak_frames,
		     ctx->info.audio_sample_rate
			     ? (double)stats.audio_buffer_peak_frames * 1000.0 /
				       (double)ctx->info.audio_sample_rate
			     : 0.0,
		     level);
		/* OBS-07: the whole run's audio clock — the figure a long run
		 * is judged by. */
		struct lunalux_drift_report drift;
		if (drift_report_of(ctx, &drift)) {
			if (drift.run_seconds > 0.0)
				log_drift(&drift, true, (double)ctx->audio_longest_wait_ns / 1e6);
			if (drift.run_seconds > 0.0 &&
			    drift.run_seconds < LUNALUX_DRIFT_MEASURE_SECONDS)
				blog(LOG_INFO,
				     "[lunalux] audio clock: that is under a minute of "
				     "measurement, so it is good to tens of ppm at best; "
				     "the figures firm up over minutes.");
			else
				blog(LOG_INFO,
				     "[lunalux] audio clock: the transmission ended before a "
				     "figure was in (it takes about %d s) | gaps %" PRIu64
				     ", lost %" PRIu64,
				     LUNALUX_DRIFT_SETTLE_SECONDS + LUNALUX_DRIFT_MEASURE_SECONDS + 1,
				     drift.gaps, drift.lost_frames);
		}
	}
}

static void output_mix_audio(void *param, size_t mix_idx, struct audio_data *frames);

/*
 * N-29 (ADR 0037): a destination group somebody else on the network has —
 * another machine's pattern, a converter's input, a group the site reserved
 * — is refused at the start that would move onto it, naming who, unless the
 * operator pressed Use it anyway for that group. The group the output is
 * already on is never re-checked (`ll_group_needs_check`), so a restart, an
 * OBS relaunch or a controller's activation always goes ahead. With no
 * engine to ask, nothing is known and the start goes ahead, as before N-29.
 */
static bool group_ok(struct lunalux_output *ctx, obs_data_t *settings)
{
	const char *destination = obs_data_get_string(settings, S_DESTINATION);
	ctx->group_note[0] = '\0';
	ctx->group_refused = false;
	if (ll_group_needs_check(destination, obs_data_get_string(settings, S_GROUP_ACCEPTED)) &&
	    strcmp(obs_data_get_string(settings, S_GROUP_ANYWAY), destination) != 0) {
		char scratch[128];
		char sentence[256] = {0};
		const int code = lunalux_group_check(destination,
						     label_of(settings, scratch, sizeof(scratch)),
						     sentence, sizeof(sentence));
		if (code == LL_GROUP_TAKEN) {
			ll_group_refusal(sentence, ctx->group_note, sizeof(ctx->group_note));
			ctx->group_refused = true;
			set_status(ctx, "%s", ctx->group_note);
			blog(LOG_WARNING, "[lunalux] not sending: %s", sentence);
			return false;
		}
		if (code != LL_OK)
			blog(LOG_INFO, "[lunalux] the destination group was not checked: %s",
			     sentence);
	}
	obs_data_set_string(settings, S_GROUP_ACCEPTED, destination);
	return true;
}

static void twin_open_locked(struct lunalux_output *ctx);
static void twin_close_locked(struct lunalux_output *ctx);

static bool output_start_locked(struct lunalux_output *ctx)
{
	/* Taken now so no failure below can leave it for a later start. */
	char restart_note[sizeof(ctx->restart_note)];
	snprintf(restart_note, sizeof(restart_note), "%s", ctx->restart_note);
	ctx->restart_note[0] = '\0';

	if (!lunalux_engine()) {
		set_status(ctx, "The LunaLux engine is not running. See the OBS log.");
		obs_output_set_last_error(ctx->output, ctx->status);
		return false;
	}

	/* ADR 0030 §7: the machine's PTP clock if its service is running,
	 * the system clock otherwise, and never a follower of our own. Held
	 * for the transmission, because the clock is baked into the SDP at
	 * session start and a sender must not outlive the engine it was
	 * opened on. */
	bool owns_clock = false;
	char clock_why[96];
	LlEngine *engine = clock_engine(&owns_clock, clock_why, sizeof(clock_why));
/* Every failure path below this point has to give the clock engine back,
 * and there are five of them. A macro rather than five copies, because
 * five copies is how the sixth one comes to be missing. */
#define GIVE_BACK_CLOCK()                                   \
	do {                                                \
		if (owns_clock)                             \
			lunalux_engine_free(engine);        \
	} while (0)

	obs_data_t *settings = obs_output_get_settings(ctx->output);
	struct obs_video_info ovi;
	LlSenderConfig config;
	char iface_scratch[64];
	char audio_destination[128] = {0};
	char why[384];
	if (!config_from(settings, &ovi, &config, iface_scratch, sizeof(iface_scratch),
			 audio_destination, sizeof(audio_destination), why, sizeof(why))) {
		set_status(ctx, "%s", why);
		obs_output_set_last_error(ctx->output, why);
		obs_data_release(settings);
		blog(LOG_WARNING, "[lunalux] cannot send this canvas: %s", why);
		GIVE_BACK_CLOCK();
		return false;
	}

	if (!group_ok(ctx, settings)) {
		obs_output_set_last_error(ctx->output, ctx->status);
		obs_data_release(settings);
		GIVE_BACK_CLOCK();
		return false;
	}

	bfree(ctx->destination);
	bfree(ctx->audio_destination);
	bfree(ctx->iface);
	bfree(ctx->label);
	ctx->destination = bstrdup(obs_data_get_string(settings, S_DESTINATION));
	ctx->audio_destination = bstrdup(config.audio_destination ? config.audio_destination : "");
	/* The resolved kernel name, not the raw setting: this is what the log
	 * line at the end of this function (and `advertise_essence`) should
	 * say the sender actually bound to. */
	ctx->iface = bstrdup(config.interface ? config.interface : "");
	char scratch[160];
	ctx->label = bstrdup(label_of(settings, scratch, sizeof(scratch)));
	/* OBS-13: what this transmission carries, taken from the same
	 * settings the sender is opened with. From here until it stops, this
	 * is what the node is told — whatever the settings go on to say. */
	struct ll_carriage carriage;
	carriage_of(settings, &carriage);
	/* OBS-15: the same margin `config_from` sized the engine's ring and
	 * frame queue from, needed again here for the drift loop itself once
	 * `settings` is gone. */
	const struct ll_audio_margin margin =
		margin_of(obs_data_get_string(settings, S_AUDIO_MARGIN));
	obs_data_release(settings);

	/* OBS-21/22: the same stream as the last transmission — a margin,
	 * take or packet-size restart — goes on from where that one's flows
	 * ended, so a receiver routed to it counts no loss. */
	LlSenderContinuity from_scratch;
	config.continue_from = ll_stream_end_continue(
		&ctx->stream_end, config.audio_only ? "" : config.destination,
		config.codec ? config.codec : "",
		config.audio_destination ? config.audio_destination : "", &from_scratch);
	if (config.continue_from)
		blog(LOG_INFO,
		     "[lunalux] the stream goes on from where it ended: picture %s, sound %s "
		     "[video_seq=%" PRIu32 " video_port=%u audio_seq=%u audio_port=%u]",
		     config.continue_from->video ? "on" : "fresh",
		     config.continue_from->audio ? "on" : "fresh",
		     config.continue_from->video_next_sequence,
		     (unsigned)config.continue_from->video_source_port,
		     (unsigned)config.continue_from->audio_next_sequence,
		     (unsigned)config.continue_from->audio_source_port);

	LlSender *sender = NULL;
	int rc = lunalux_sender_open(engine, &config, &sender);
	if (rc != LL_OK) {
		set_status(ctx, "Could not start sending: %s", lunalux_last_error());
		obs_output_set_last_error(ctx->output, lunalux_last_error());
		blog(LOG_WARNING, "[lunalux] the sender would not start (%d): %s", rc,
		     lunalux_last_error());
		GIVE_BACK_CLOCK();
		return false;
	}
	if (lunalux_sender_info(sender, &ctx->info) != LL_OK) {
		lunalux_sender_free(sender);
		set_status(ctx, "The sender started but would not describe itself.");
		obs_output_set_last_error(ctx->output, ctx->status);
		GIVE_BACK_CLOCK();
		return false;
	}
	ctx->audio_channels = ctx->info.audio_channels;
	ctx->video_on = config.audio_only == 0;
	/* OBS-22: what the twin is built from — pointed at this
	 * transmission's own copies, which outlive `settings`. */
	ctx->running = config;
	ctx->running.destination = ctx->destination;
	ctx->running.interface = ctx->iface[0] ? ctx->iface : NULL;
	ctx->running.audio_destination = NULL;
	ctx->running.continue_from = NULL;
	/* OBS-15: whether the sender's own thread actually got a real-time
	 * scheduling reservation inside this OBS process. A refusal is not a
	 * fatal error — this machine sent before real-time reservations
	 * existed — but it is worth an operator's attention, because it is
	 * the thing that keeps a busy Mac from starving the thread holding
	 * the media clock. */
	if (ctx->info.realtime.granted)
		blog(LOG_INFO,
		     "[lunalux] real-time reservation: granted (%u \xc2\xb5s reserved per %u "
		     "\xc2\xb5s period, constraint %u \xc2\xb5s).",
		     ctx->info.realtime.computation_us, ctx->info.realtime.period_us,
		     ctx->info.realtime.constraint_us);
	else
		blog(LOG_WARNING,
		     "[lunalux] real-time reservation: NOT granted. This OBS process could not "
		     "reserve real-time scheduling for the sender's thread, so a busy Mac can "
		     "starve it and cost packets their timing. Quit other heavy applications and "
		     "check Activity Monitor for anything pinning a CPU core; if it keeps "
		     "happening on an otherwise idle machine, a restart clears whatever the "
		     "kernel is refusing it for.");
	/* OBS-10: what the picture leaves as, and the watch on its cost. */
	{
		obs_data_t *codec_settings = obs_output_get_settings(ctx->output);
		const char *codec = codec_of(codec_settings);
		snprintf(ctx->codec, sizeof(ctx->codec), "%s",
			 (ctx->info.compressed && codec) ? codec : "");
		ctx->bpp = obs_data_get_double(codec_settings, S_BPP);
		obs_data_release(codec_settings);
		/* The engine's word on the picture, over the settings'. */
		snprintf(carriage.codec, sizeof(carriage.codec), "%s", ctx->codec);
		carriage.video = ctx->video_on;
		/* OBS-18: what the engine was told, not what the box says now. */
		ctx->payload_budget = ctx->video_on ? config.payload_budget : 0;
		ctx->take = config.take;
		snprintf(carriage.take, sizeof(carriage.take), "%s",
			 config.take == LL_TAKE_QUEUED ? TAKE_QUEUED : TAKE_LIVE);
		carriage.large_packets = ctx->video_on && config.payload_budget != 0;
		carriage.audio = ctx->info.audio_channels != 0;
	}
	ctx->refused[0] = '\0';
	ctx->started_ns = os_gettime_ns();
	ctx->encode_watch.strikes = 0;
	ctx->have_interval = false;
	ctx->next_encode_check_ns = ctx->started_ns + (uint64_t)ENCODE_CHECK_MS * 1000000ULL;
	ctx->encode_budget_ns =
		ll_encode_budget_ns(ctx->info.fps_num, ctx->info.fps_den, LL_ENCODE_BUDGET_FRACTION);
	if (ctx->codec[0]) {
		const char *test = getenv(ENCODE_BUDGET_ENV);
		if (test && *test && strtod(test, NULL) > 0.0) {
			ctx->encode_budget_ns = (uint64_t)(strtod(test, NULL) * 1e6);
			blog(LOG_WARNING,
			     "[lunalux] TEST: the encoder is held to %.2f ms a frame rather than the "
			     "frame period (%s). Unset it for real use.",
			     (double)ctx->encode_budget_ns / 1e6, ENCODE_BUDGET_ENV);
		}
	}
	/* What OBS will be asked to mix. Equal to the wire shape on an
	 * ordinary 2110-30 essence; under the embed carve it is whatever the
	 * operator chose and the fan-out spreads it across sixteen. */
	{
		obs_data_t *shape_settings = obs_output_get_settings(ctx->output);
		const long mix = mix_channels(shape_settings);
		ctx->source_channels = embedding(shape_settings) ? (uint16_t)mix
								 : ctx->audio_channels;
		ctx->replicate = ctx->audio_channels && replicating(shape_settings);
		obs_data_release(shape_settings);
	}

	/*
	 * OBS-06: bind to the video and audio OBS has *now*, on every start.
	 *
	 * `obs_reset_video` — which is what changing the canvas resolution or
	 * frame rate in Settings -> Video does — frees the main mix, its
	 * `video_t` with it, and builds new ones (`obs_free_canvas_mixes` +
	 * `obs_free_video` in libobs's `obs.c`). An output keeps the pointer it
	 * was given by `obs_output_set_media`, and this one was given it once,
	 * at load. So after the first resolution change every start connected
	 * to a `video_t` that no longer existed: `start_raw_video` found no mix
	 * for it, `video_input_init` read a stale format and logged "Bad scale
	 * conversion type", and not one frame arrived — until a whole-OBS
	 * restart made a new output against the new video (bench, 2026-09-23:
	 * 720p30 -> 1080p60). OBS's own raw outputs rebind the same way.
	 *
	 * Safe here and only here: libobs refuses to reset the video while any
	 * raw output is connected, so the video cannot change under a running
	 * transmission — only between one and the next.
	 */
	obs_output_set_media(ctx->output, obs_get_video(), obs_get_audio());

	/*
	 * What we want from libobs's audio, asked before the capture begins
	 * because that is when it is read. Interleaved float at the essence's
	 * own sample rate and channel count, so this plugin neither
	 * interleaves nor resamples: libobs's own resampler is already in
	 * that path for every other output and is better tested than anything
	 * written here would be.
	 *
	 * `allow_clipping` is left false — OBS's own limiter is a better
	 * place to lose headroom than our clamp, which exists as a last line
	 * and counts what it catches.
	 */
	if (ctx->audio_channels) {
		struct audio_convert_info audio = {
			.samples_per_sec = ctx->info.audio_sample_rate,
			.format = AUDIO_FORMAT_FLOAT,
			/* The *mix's* layout, never the wire's: libobs has no
			 * sixteen-channel layout — its widest is 7.1 — so
			 * asking for one would be asking for a conversion it
			 * cannot do. The fan-out below is what makes sixteen.
			 */
			.speakers = speakers_for(ctx->source_channels),
			.allow_clipping = false,
		};
		obs_output_set_audio_conversion(ctx->output, &audio);
		ctx->mix_conversion = audio;
	}

	/* OBS-20: OBS's audio buffering, read once at start for the log and
	 * Details — fixed at its ceiling in Low-latency audio buffering mode,
	 * otherwise grown by libobs whenever a source is late. */
	{
		struct obs_audio_info2 oai2 = {0};
		const bool known = obs_get_audio_info2(&oai2);
		ctx->fixed_buffering = known && oai2.fixed_buffering;
		ctx->max_buffering_ms = known ? oai2.max_buffering_ms : 0;
	}

	/* The frame the fan-out writes into, sized once here because
	 * `raw_audio` runs on libobs's audio thread and must not allocate.
	 *
	 * libobs hands out blocks of AUDIO_OUTPUT_FRAMES; taking four times
	 * that is a few hundred kilobytes and leaves no realistic block
	 * unservable. One that somehow still does not fit is counted and
	 * refused whole rather than half-written, which is the same rule
	 * `raw_audio` already follows for a full buffer: half a block is a
	 * click. */
	bfree(ctx->fan_buffer);
	ctx->fan_buffer = NULL;
	ctx->fan_buffer_frames = 0;
	if (ctx->audio_channels && ctx->source_channels != ctx->audio_channels) {
		ctx->fan_buffer_frames = (size_t)AUDIO_OUTPUT_FRAMES * 4;
		ctx->fan_buffer = bmalloc(ctx->fan_buffer_frames * ctx->audio_channels *
					  sizeof(float));
	}

	/*
	 * OBS-07: OBS makes its sound on this Mac's clock and the wire takes
	 * it on the media clock. Everything between `raw_audio` and the
	 * engine's ring goes through the drift loop, which resamples the
	 * *mix* (before any carve, so two channels rather than sixteen) and
	 * holds the ring's level. Set up here because it allocates.
	 *
	 * LUNALUX_OBS_AUDIO_TEST_PPM makes OBS look that many ppm fast, for
	 * exercising the loop on a machine whose clocks agree. It says so in
	 * the log, loudly, because it is never for real use.
	 */
	if (ctx->drift_on) {
		lunalux_drift_free(&ctx->drift);
		ctx->drift_on = false;
	}
	if (ctx->audio_channels) {
		double test_ppm = 0.0;
		const char *test = getenv("LUNALUX_OBS_AUDIO_TEST_PPM");
		if (test && *test) {
			test_ppm = strtod(test, NULL);
			if (test_ppm > DRIFT_TEST_PPM_LIMIT)
				test_ppm = DRIFT_TEST_PPM_LIMIT;
			if (test_ppm < -DRIFT_TEST_PPM_LIMIT)
				test_ppm = -DRIFT_TEST_PPM_LIMIT;
			blog(LOG_WARNING,
			     "[lunalux] TEST: OBS's sound is being made %+.1f ppm fast before the "
			     "audio clock correction (LUNALUX_OBS_AUDIO_TEST_PPM). Unset it for "
			     "real use.",
			     test_ppm);
		}
		if (!lunalux_drift_init(&ctx->drift, ctx->info.audio_sample_rate,
					ctx->source_channels, (size_t)AUDIO_OUTPUT_FRAMES * 4,
					test_ppm, margin.target_ms, margin.handoff_ms,
					margin.queue_ms)) {
			lunalux_sender_free(sender);
			set_status(ctx, "The audio clock correction could not be set up for %u "
					"channels at %" PRIu32 " Hz. See the OBS log.",
				   (unsigned)ctx->source_channels, ctx->info.audio_sample_rate);
			obs_output_set_last_error(ctx->output, ctx->status);
			GIVE_BACK_CLOCK();
			return false;
		}
		ctx->drift_on = true;
		ctx->drift_frozen = false;
		ctx->drift_next_log = 0.0;
		ctx->drift_frames_since_report = 0;
		ctx->audio_last_block_ns = 0;
		ctx->audio_longest_wait_ns = 0;
		ctx->av_sound_in_ns = 0;
		ctx->av_sound_wait_ns = 0;
		ctx->av_sound_blocks = 0;
		const char *trace = getenv("LUNALUX_OBS_AUDIO_TRACE");
		ctx->drift_trace = trace && *trace && strcmp(trace, "0") != 0;
		ctx->drift_traced_steps = 0;

		ctx->audio_test_stall_ms = 0;
		ctx->audio_test_stall_fired = false;
		const char *stall = getenv(AUDIO_TEST_STALL_ENV);
		if (stall && *stall) {
			const double ms = strtod(stall, NULL);
			ctx->audio_test_stall_ms = ms > 0.0 ? (uint32_t)ms : 0;
			if (ctx->audio_test_stall_ms)
				blog(LOG_WARNING,
				     "[lunalux] TEST: OBS's own audio thread will be stalled for %u ms, "
				     "%.0f s into this transmission (%s). Unset it for real use.",
				     ctx->audio_test_stall_ms, AUDIO_TEST_STALL_AT_SECONDS,
				     AUDIO_TEST_STALL_ENV);
		}
	}

	/*
	 * What we want from libobs, asked before the capture begins because
	 * that is when it is read. I210 is 4:2:2 10-bit planar — the same
	 * samples the wire carries — so the repack below is a bit-packing
	 * and nothing else. Narrow range, always: ST 2110-20 is.
	 *
	 * The size is the canvas's, stated rather than left zero. Zero means
	 * "the output's own size" — but libobs resolves it by *writing* that
	 * size into the stored conversion the first time it is read, from the
	 * `video_t` the output is bound to. Stated, it cannot be a size from
	 * some earlier canvas. This output never scales either way.
	 */
	/*
	 * OBS-11: a codec that takes planar frames is asked for 4:4:4 in
	 * their place (`planar_format_for`). Same size, range and colorspace;
	 * only the chroma structure and the spelling differ.
	 */
	ctx->planar_from = ctx->info.planar ? planar_format_for(ovi.output_format)
					    : VIDEO_FORMAT_NONE;
	if (ctx->info.compressed && codec_pgroups_forced())
		blog(LOG_WARNING,
		     "[lunalux] TEST: the codec is handed packed 4:2:2 pgroups, as before OBS-11 "
		     "(%s). Unset it for real use.",
		     CODEC_PGROUPS_ENV);
	struct video_scale_info conversion = {
		.format = ctx->planar_from != VIDEO_FORMAT_NONE ? ctx->planar_from
								: VIDEO_FORMAT_I210,
		.width = ovi.output_width,
		.height = ovi.output_height,
		.range = VIDEO_RANGE_PARTIAL,
		.colorspace = ovi.colorspace,
	};
	if (ctx->video_on)
		obs_output_set_video_conversion(ctx->output, &conversion);
	/* OBS-17: the sound alone asks libobs for the sound alone, so no frame
	 * is ever converted for a picture nobody is sending. OBS-20: with the
	 * sound from the mix, a picture asks for the picture alone, so libobs's
	 * raw output never buffers sound nobody takes from it. The sound alone
	 * still begins audio capture — the output is active on it — and
	 * ignores what comes (`output_raw_audio`). */
	const bool from_mix = ctx->audio_channels && audio_from_mix_wanted();
	const uint32_t capture = !ctx->video_on ? OBS_OUTPUT_AUDIO
				 : from_mix	 ? OBS_OUTPUT_VIDEO
						 : 0;

	if (!obs_output_can_begin_data_capture(ctx->output, capture)) {
		lunalux_sender_free(sender);
		set_status(ctx, "OBS would not start this output. See the OBS log.");
		obs_output_set_last_error(ctx->output, ctx->status);
		GIVE_BACK_CLOCK();
		return false;
	}

	ctx->sender = sender;
	/* The clock outlives the sender and is freed with it in `stop` — a
	 * sender must never outlive the engine it was opened on. */
	ctx->clock_engine = owns_clock ? engine : NULL;
	ctx->audio_blocks_oversized = 0;
	ctx->audio_peak = 0.0f;
	ctx->audio_silent_frames = 0;
	ctx->audio_silence_reported = false;
	ctx->frames_in = 0;
	ctx->frames_no_buffer = 0;
	ctx->frames_unpackable = 0;
	ctx->av_picture_in_ns = 0;
	ctx->av_picture_frames = 0;
	/* OBS-19: the hold starts from nothing every transmission, and only
	 * when both essences are carried. */
	ll_lipsync_init(&ctx->lipsync, ctx->info.fps_num ? 1000000000ULL * ctx->info.fps_den /
								  ctx->info.fps_num
							: 0);
	ll_frame_hold_clear(&ctx->held);
	ctx->hold_on = lipsync_hold_wanted() && ctx->video_on && ctx->audio_channels;
	ctx->hold_changes = 0;
	ctx->hold_dropped = 0;
	ctx->hold_frames_sum = 0;
	ctx->lipsync_sender_due_ns = 0;
	ctx->pixel_ns = 0;
	ctx->pixel_frames = 0;
	/* LAT-02: this transmission's budget is measured from its own start.
	 * TOOL-08: and so is its first `stages` record. */
	ll_trace_reset();
	memset(&ctx->run_window, 0, sizeof(ctx->run_window));
	ctx->stages_due_ns = 0;
	ctx->pixel_ns_checked = 0;
	ctx->pixel_frames_checked = 0;
	ctx->last_pixel_ms = 0.0;
	ctx->audio_blocks_in = 0;
	ctx->audio_blocks_refused = 0;

	/* Both essences in one file: it is what a receiver wants, what
	 * `lunalux-probe` opens, and what the operator hands the far end. The
	 * single-essence views are NMOS's business and are cut where they are
	 * needed. */
	char *sdp = lunalux_sender_sdp(sender, LlEssence_All);
	/* Under `advert.lock`, as every write of it is: the panel and a
	 * report read it on OBS's UI thread (`sdp_copy`). */
	pthread_mutex_lock(&advert.lock);
	bfree(ctx->sdp);
	ctx->sdp = sdp ? bstrdup(sdp) : NULL;
	pthread_mutex_unlock(&advert.lock);
	lunalux_string_free(sdp);

	/* OBS-20: connected before capture begins, so the sound never comes
	 * through both doors at once. */
	ctx->mix_connected = false;
	if (from_mix) {
		ctx->mix_audio = obs_output_audio(ctx->output);
		ctx->mix_index = obs_output_get_mixer(ctx->output);
		ctx->mix_connected = ctx->mix_audio &&
				     audio_output_connect(ctx->mix_audio, ctx->mix_index,
							  &ctx->mix_conversion, output_mix_audio, ctx);
		if (!ctx->mix_connected) {
			lunalux_sender_free(ctx->sender);
			ctx->sender = NULL;
			set_status(ctx, "OBS would not hand this output its sound. See the OBS log.");
			blog(LOG_WARNING,
			     "[lunalux] audio_output_connect refused mixer %zu; not sending. "
			     "%s=1 takes the sound through libobs's raw output instead.",
			     ctx->mix_index, AUDIO_FROM_RAW_ENV);
			obs_output_set_last_error(ctx->output, ctx->status);
			GIVE_BACK_CLOCK();
			return false;
		}
	}

	if (!obs_output_begin_data_capture(ctx->output, capture)) {
		if (ctx->mix_connected) {
			audio_output_disconnect(ctx->mix_audio, ctx->mix_index, output_mix_audio, ctx);
			ctx->mix_connected = false;
		}
		lunalux_sender_free(ctx->sender);
		ctx->sender = NULL;
		set_status(ctx, "OBS refused to hand this output its video.");
		obs_output_set_last_error(ctx->output, ctx->status);
		GIVE_BACK_CLOCK();
		return false;
	}

	char sound[320];
	if (ctx->audio_channels && ctx->fan_buffer && ctx->replicate)
		snprintf(sound, sizeof(sound),
			 "\nAudio: L24 %" PRIu32 " Hz, %u channels at 125 µs, to %s."
			 "\nSDI embed carve, every pair: your %u-channel mix is repeated "
			 "across all %u wire channels.",
			 ctx->info.audio_sample_rate, (unsigned)ctx->audio_channels,
			 ctx->audio_destination, (unsigned)ctx->source_channels,
			 (unsigned)(ctx->audio_channels / ctx->source_channels *
				    ctx->source_channels));
	else if (ctx->audio_channels && ctx->fan_buffer)
		/* The carve an operator most needs told back to them: their
		 * stereo mix is on the wire's first two channels and the
		 * other fourteen are silence. */
		snprintf(sound, sizeof(sound),
			 "\nAudio: L24 %" PRIu32 " Hz, %u channels at 125 µs, to %s."
			 "\nSDI embed carve: your %u-channel mix is on wire channels 1–%u; "
			 "the rest are silent.",
			 ctx->info.audio_sample_rate, (unsigned)ctx->audio_channels,
			 ctx->audio_destination, (unsigned)ctx->source_channels,
			 (unsigned)ctx->source_channels);
	else if (ctx->audio_channels)
		snprintf(sound, sizeof(sound),
			 "\nAudio: L24 %" PRIu32 " Hz, %u channels, to %s.",
			 ctx->info.audio_sample_rate, (unsigned)ctx->audio_channels,
			 ctx->audio_destination);
	else
		snprintf(sound, sizeof(sound), "\nAudio: off — this output is sending pictures "
						"only.");

	/* Said before anybody patches a converter to it, because the
	 * converter's refusal will not reach this panel. */
	const bool rate_refused = converter_refuses_rate(ctx->info.fps_num, ctx->info.fps_den);
	/* OBS-10: what the picture is, said first, because it decides who can
	 * receive it — a converter cannot decode PyroWave. */
	char picture[160];
	if (ctx->codec[0])
		snprintf(picture, sizeof(picture),
			 "\nPicture: %s at %.1f bpp (ST 2110-22, compressed).\n"
			 "A converter cannot receive this; a LunaLux viewer or source can.",
			 ctx->codec, ctx->bpp);
	else
		snprintf(picture, sizeof(picture), "\nPicture: uncompressed (ST 2110-20).");
	/* OBS-18: which packet size is on the wire, said in Details and the
	 * saved report because it decides which receivers can take it. */
	char packets[160];
	if (ctx->payload_budget)
		snprintf(packets, sizeof(packets),
			 "\nPackets: large, %u bytes of payload (LunaLux receivers only).",
			 ctx->payload_budget);
	else
		snprintf(packets, sizeof(packets), "\nPackets: standard, %d bytes of payload.",
			 STANDARD_PACKET_BUDGET);
	/* OBS-13: where the picture leaves from, beside where it goes. */
	char from[96] = {0};
	if (ctx->iface && ctx->iface[0])
		snprintf(from, sizeof(from), " on %s", ctx->iface);
	if (ctx->video_on)
		set_status(ctx,
			   "Sending %" PRIu32 "x%" PRIu32 " @ %" PRIu32 "/%" PRIu32 " %s to %s%s.%s"
			   "%s\nClock: %s.%s%s%s%s%s",
			   ctx->info.width, ctx->info.height, ctx->info.fps_num, ctx->info.fps_den,
			   colorimetry_name(config.colorimetry), ctx->destination, from, picture,
			   packets, clock_why, sound,
			   rate_refused ? "\n\n30 fps: a Blackmagic 2110 converter refuses this rate."
					  "\nIts patch fails with 400 \"SDP format refused\"."
					  "\nFor a converter, set Settings → Video → FPS to 60."
					: "",
			   ctx->started_by_controller ? "\nStarted by a controller." : "",
			   restart_note[0] ? "\n" : "", restart_note);
	else
		set_status(ctx,
			   "Sending the sound alone%s: Send video is off.\nClock: %s.%s%s%s%s", from,
			   clock_why, sound, ctx->started_by_controller ? "\nStarted by a controller." : "",
			   restart_note[0] ? "\n" : "", restart_note);
	snprintf(ctx->last_restart, sizeof(ctx->last_restart), "%s", restart_note);
	if (rate_refused)
		blog(LOG_WARNING,
		     "[lunalux] the canvas is 30 fps. Blackmagic 2110 converters refuse 30 fps "
		     "(a patch answers 400 \"SDP format refused\") and take 60 — set Settings -> "
		     "Video -> FPS to 60 if a converter is receiving this output.");
	if (ctx->video_on)
		blog(LOG_INFO,
		     "[lunalux] sending %" PRIu32 "x%" PRIu32 " @ %" PRIu32 "/%" PRIu32
		     " %s to %s on %s, %s",
		     ctx->info.width, ctx->info.height, ctx->info.fps_num, ctx->info.fps_den,
		     colorimetry_name(config.colorimetry), ctx->destination,
		     (ctx->iface && ctx->iface[0]) ? ctx->iface : "the default interface",
		     ctx->codec[0] ? "compressed (ST 2110-22)" : "uncompressed (ST 2110-20)");
	else
		blog(LOG_INFO, "[lunalux] sending the sound alone on %s: Send video is off",
		     (ctx->iface && ctx->iface[0]) ? ctx->iface : "the default interface");
	if (ctx->video_on)
		blog(LOG_INFO, "[lunalux] packets: %s (%u bytes of payload)",
		     ctx->payload_budget ? "large" : "standard",
		     ctx->payload_budget ? ctx->payload_budget : (unsigned)STANDARD_PACKET_BUDGET);
	if (ctx->codec[0])
		blog(LOG_INFO,
		     "[lunalux] codec: %s at %.1f bpp; the encoder has %.2f ms a frame; it is "
		     "handed %s%s",
		     ctx->codec, ctx->bpp, (double)ctx->encode_budget_ns / 1e6,
		     ctx->planar_from != VIDEO_FORMAT_NONE ? "planar 4:4:4 from OBS's "
							   : "4:2:2 pixel groups",
		     ctx->planar_from == VIDEO_FORMAT_NONE ? ""
		     : ctx->info.surface_path
			     ? (ctx->planar_from == VIDEO_FORMAT_P416 ? "P416, in IOSurfaces"
								      : "I444, in IOSurfaces")
			     : (ctx->planar_from == VIDEO_FORMAT_P416 ? "P416, in host memory"
								      : "I444, in host memory"));
	if (ctx->audio_channels) {
		blog(LOG_INFO,
		     "[lunalux] sending L24 %" PRIu32 " Hz, %u channels to %s",
		     ctx->info.audio_sample_rate, (unsigned)ctx->audio_channels,
		     ctx->audio_destination);
		blog(LOG_INFO,
		     "[lunalux] audio safety margin: %s (~%.0f ms banked ahead of the wire).",
		     carriage.margin[0] ? carriage.margin : AUDIO_MARGIN_LOW, margin.target_ms);
		blog(LOG_INFO, "[lunalux] sound: %s.",
		     ctx->mix_connected ? "straight from OBS's mix"
					: "through libobs's raw output (" AUDIO_FROM_RAW_ENV "=1)");
		if (ctx->fixed_buffering)
			blog(LOG_INFO,
			     "[lunalux] OBS's audio buffering: fixed at %u ms (Low-latency audio "
			     "buffering mode).",
			     ctx->max_buffering_ms);
		else
			blog(LOG_INFO,
			     "[lunalux] OBS's audio buffering: grows at runtime when a source is late, "
			     "up to %u ms (Low-latency audio buffering mode is off).",
			     ctx->max_buffering_ms);
	}
	if (ctx->video_on)
		blog(LOG_INFO, "[lunalux] take: %s.",
		     ctx->take == LL_TAKE_LIVE ? "lowest latency (live)"
					       : "smoothest (queued: every frame, in order)");
	/* The SDP in the log, in full, and in a file beside the settings: it
	 * is what somebody on the other end needs, and there should be
	 * somewhere to get it that is not a log. */
	if (ctx->sdp) {
		blog(LOG_INFO, "[lunalux] the stream description this output is sending:\n%s",
		     ctx->sdp);
		write_sdp_file(ctx->sdp);
	}

	ctx->since = time(NULL);

	/* OBS-22: the twin, once the picture is going — a codec that takes a
	 * moment to load must not hold up the programme. */
	{
		obs_data_t *twin_settings = obs_output_get_settings(ctx->output);
		const bool twin_wanted = ll_twin_goes(obs_data_get_bool(twin_settings, S_TWIN),
						      ctx->video_on, ctx->codec);
		obs_data_release(twin_settings);
		ctx->twin_note[0] = '\0';
		if (twin_wanted)
			twin_open_locked(ctx);
		carriage.twin = ctx->twin != NULL;
		carriage.twin_bpp = ctx->twin_bpp;
	}

	/* Re-advertised with the real description, then reported as being on
	 * the wire — in that order, so a controller that reads the node
	 * between the two finds a sender it can route from rather than one
	 * claiming to send something it has not described. */
	advert_set_running(ctx->sender, &carriage);
	advertise_current();
	panel_redraw_due = true;
	if (lunalux_node()) {
		if (nmos_key && ctx->video_on)
			lunalux_node_sender_transmitting(lunalux_node(), nmos_key, 1);
		if (audio_nmos_key && audio_advertised && ctx->audio_channels)
			lunalux_node_sender_transmitting(lunalux_node(), audio_nmos_key, 1);
	}
	log_presence();
	return true;
}

static bool output_start(void *data)
{
	struct lunalux_output *ctx = data;
	pthread_mutex_lock(&ctx->twin_lock);
	const bool started = output_start_locked(ctx);
	pthread_mutex_unlock(&ctx->twin_lock);
	return started;
}

static void output_stop_locked(struct lunalux_output *ctx)
{
	/* OBS-22: the twin first, while the clock engine it was opened on is
	 * still there. */
	twin_close_locked(ctx);

	pthread_mutex_lock(&ctx->frame_lock);
	ctx->drift_frozen = true;
	pthread_mutex_unlock(&ctx->frame_lock);
	/* OBS-20: libobs calls the mix's inputs under the mix's lock, so once
	 * this returns no block is still in `take_sound`. Not under
	 * `frame_lock`, which `take_sound` takes. */
	if (ctx->mix_connected) {
		audio_output_disconnect(ctx->mix_audio, ctx->mix_index, output_mix_audio, ctx);
		ctx->mix_connected = false;
	}
	obs_output_end_data_capture(ctx->output);

	/* The counters are read before the handle is taken away, because the
	 * summary is the whole record of what this transmission did. */
	log_session_summary(ctx);

	pthread_mutex_lock(&ctx->frame_lock);
	LlSender *sender = ctx->sender;
	ctx->sender = NULL;
	/* OBS-19: frames still waiting for their sound go with the sender. */
	ll_frame_hold_free(&ctx->held);
	/* Taken under the same lock as the sender: `raw_audio` reads it, and
	 * it is freed only after the sender is gone. */
	float *fan = ctx->fan_buffer;
	ctx->fan_buffer = NULL;
	ctx->fan_buffer_frames = 0;
	const bool drift_on = ctx->drift_on;
	ctx->drift_on = false;
	pthread_mutex_unlock(&ctx->frame_lock);
	/* OBS-21/22: where each flow ended, for the next start of the same
	 * stream to go on from. */
	{
		LlSenderContinuity ended;
		lunalux_sender_finish(sender, &ended);
		ll_stream_end_record(&ctx->stream_end, ctx->video_on ? ctx->destination : "",
				     ctx->codec, ctx->audio_channels ? ctx->audio_destination : "",
				     &ended);
		blog(LOG_INFO,
		     "[lunalux] the stream ended at [video_seq=%" PRIu32
		     " video_port=%u audio_seq=%u audio_port=%u]",
		     ended.video_next_sequence, (unsigned)ended.video_source_port,
		     (unsigned)ended.audio_next_sequence, (unsigned)ended.audio_source_port);
	}
	bfree(fan);
	/* Past the lock with the sender gone, `raw_audio` returns before it
	 * reaches the loop. */
	if (drift_on)
		lunalux_drift_free(&ctx->drift);

	/* After the sender, never before: a sender must not outlive the
	 * engine it was opened on. NULL whenever this transmission was on
	 * the module's shared engine, which nothing here owns. */
	lunalux_engine_free(ctx->clock_engine);
	ctx->clock_engine = NULL;

	pthread_mutex_lock(&advert.lock);
	bfree(ctx->sdp);
	ctx->sdp = NULL;
	pthread_mutex_unlock(&advert.lock);
	write_sdp_file(NULL);
	ctx->started_by_controller = false;
	ctx->since = time(NULL);
	if (ctx->refused[0])
		set_status(ctx, "%s", ctx->refused);
	else
		set_status(ctx, "Not sending.");

	/* The node must not go on telling controllers this machine is
	 * transmitting. The sender stays advertised — it is still somewhere
	 * a controller can route from, which is the whole point of a
	 * standing sender. */
	if (lunalux_node()) {
		if (nmos_key)
			lunalux_node_sender_transmitting(lunalux_node(), nmos_key, 0);
		if (audio_nmos_key && audio_advertised)
			lunalux_node_sender_transmitting(lunalux_node(), audio_nmos_key, 0);
	}
	ctx->audio_channels = 0;
	ctx->source_channels = 0;
	/* Stopped: the node is told what the next start would send. */
	advert_set_running(NULL, NULL);
	advertise_current();
	panel_redraw_due = true;
}

static void output_stop(void *data, uint64_t ts)
{
	UNUSED_PARAMETER(ts);
	struct lunalux_output *ctx = data;
	pthread_mutex_lock(&ctx->twin_lock);
	output_stop_locked(ctx);
	pthread_mutex_unlock(&ctx->twin_lock);
}

/*
 * OBS-22: start the PyroWave twin beside the running, uncompressed picture.
 * Under `twin_lock`. Opened on the picture's own engine, so both read one
 * clock and their descriptions say the same `ts-refclk`; from the twin's
 * last sender's end, when it is the same stream again. A twin that will
 * not start leaves the picture as it was and says why (`twin_note`).
 */
static void twin_open_locked(struct lunalux_output *ctx)
{
	if (ctx->twin || !ctx->sender || !ctx->video_on || ctx->codec[0])
		return;
	obs_data_t *settings = obs_output_get_settings(ctx->output);
	const double bpp = twin_bpp_of(settings);
	obs_data_release(settings);

	LlSenderConfig config;
	char destination[128];
	if (!twin_config_of(&ctx->running, bpp, destination, sizeof(destination), &config)) {
		snprintf(ctx->twin_note, sizeof(ctx->twin_note),
			 "The PyroWave twin did not start: %s has no port %d along.", ctx->destination,
			 LL_TWIN_PORT_OFFSET);
		blog(LOG_WARNING, "[lunalux] %s", ctx->twin_note);
		return;
	}
	LlSenderContinuity from_scratch;
	config.continue_from = ll_stream_end_continue(&ctx->twin_end, destination, LL_TWIN_CODEC,
						      "", &from_scratch);
	LlEngine *engine = ctx->clock_engine ? ctx->clock_engine : lunalux_engine();
	LlSender *twin = NULL;
	if (!engine || lunalux_sender_open(engine, &config, &twin) != LL_OK) {
		snprintf(ctx->twin_note, sizeof(ctx->twin_note),
			 "The PyroWave twin did not start: %s",
			 engine ? lunalux_last_error() : "the LunaLux engine is not running.");
		blog(LOG_WARNING, "[lunalux] %s", ctx->twin_note);
		return;
	}
	LlSenderInfo info = {0};
	lunalux_sender_info(twin, &info);
	char *sdp = lunalux_sender_sdp(twin, LlEssence_Video);

	const uint64_t now = os_gettime_ns();
	pthread_mutex_lock(&ctx->frame_lock);
	ctx->twin = twin;
	ctx->twin_info = info;
	ctx->twin_bpp = bpp;
	snprintf(ctx->twin_destination, sizeof(ctx->twin_destination), "%s", destination);
	ctx->twin_started_ns = now;
	ctx->twin_frames_in = 0;
	ctx->twin_frames_no_buffer = 0;
	ctx->twin_frames_unfit = 0;
	ctx->twin_copy_ns = 0;
	ctx->twin_watch.strikes = 0;
	ctx->twin_budget_ns = ll_encode_budget_ns(ctx->info.fps_num, ctx->info.fps_den,
						  LL_ENCODE_BUDGET_FRACTION);
	{
		/* The same test hook the picture's codec has, for proving the
		 * twin's refusal on a machine fast enough never to need it. */
		const char *test = getenv(ENCODE_BUDGET_ENV);
		if (test && *test && strtod(test, NULL) > 0.0) {
			ctx->twin_budget_ns = (uint64_t)(strtod(test, NULL) * 1e6);
			blog(LOG_WARNING,
			     "[lunalux] TEST: the PyroWave twin is held to %.2f ms a frame (%s). "
			     "Unset it for real use.",
			     (double)ctx->twin_budget_ns / 1e6, ENCODE_BUDGET_ENV);
		}
	}
	ctx->twin_next_check_ns = now + (uint64_t)ENCODE_CHECK_MS * 1000000ULL;
	ctx->twin_have_interval = false;
	pthread_mutex_unlock(&ctx->frame_lock);
	ctx->twin_note[0] = '\0';

	pthread_mutex_lock(&advert.lock);
	bfree(advert.twin_sdp);
	advert.twin_sdp = sdp ? bstrdup(sdp) : NULL;
	advert.carriage.twin = true;
	advert.carriage.twin_bpp = bpp;
	pthread_mutex_unlock(&advert.lock);

	blog(LOG_INFO,
	     "[lunalux] the PyroWave twin: %s at %.1f bpp to %s, beside the uncompressed picture%s",
	     LL_TWIN_CODEC, bpp, destination,
	     config.continue_from ? ", going on from where it ended" : "");
	if (sdp) {
		blog(LOG_INFO, "[lunalux] the twin's stream description:\n%s", sdp);
		write_twin_sdp_file(sdp);
	}
	lunalux_string_free(sdp);
}

/*
 * OBS-22: stop the twin, keeping where it ended. Under `twin_lock`. The
 * picture is not touched.
 */
static void twin_close_locked(struct lunalux_output *ctx)
{
	pthread_mutex_lock(&ctx->frame_lock);
	LlSender *twin = ctx->twin;
	ctx->twin = NULL;
	pthread_mutex_unlock(&ctx->frame_lock);
	if (!twin)
		return;

	LlSenderStats stats = {0};
	lunalux_sender_stats(twin, &stats);
	LlSenderContinuity ended;
	lunalux_sender_finish(twin, &ended);
	ll_stream_end_record(&ctx->twin_end, ctx->twin_destination, LL_TWIN_CODEC, "", &ended);
	blog(LOG_INFO,
	     "[lunalux] the PyroWave twin ended: frames from OBS %" PRIu64 ", sent %" PRIu64
	     " | dropped no-buffer %" PRIu64 ", queue-full %" PRIu64 ", slots skipped %" PRIu64
	     " | encode %.2f ms a frame (worst %.2f), unpack %.2f ms, copy %.2f ms | packets %" PRIu64
	     ", late %" PRIu64 " [twin_video_seq=%" PRIu32 " twin_video_port=%u]",
	     ctx->twin_frames_in, stats.frames_sent, ctx->twin_frames_no_buffer,
	     stats.frames_dropped_queue_full, stats.slots_skipped,
	     (double)stats.encode_mean_ns / 1e6, (double)stats.encode_worst_ns / 1e6,
	     (double)stats.unpack_mean_ns / 1e6,
	     ctx->twin_frames_in ? (double)ctx->twin_copy_ns / (double)ctx->twin_frames_in / 1e6
				 : 0.0,
	     stats.packets_sent, stats.packets_late, ended.video_next_sequence,
	     (unsigned)ended.video_source_port);

	pthread_mutex_lock(&advert.lock);
	bfree(advert.twin_sdp);
	advert.twin_sdp = NULL;
	advert.carriage.twin = false;
	pthread_mutex_unlock(&advert.lock);
	write_twin_sdp_file(NULL);
	if (lunalux_node() && twin_nmos_key && twin_advertised)
		lunalux_node_sender_transmitting(lunalux_node(), twin_nmos_key, 0);
}

/*
 * OBS-22: Also send PyroWave, applied now — the twin started or stopped
 * alone beside a running picture, which goes on untouched. Nothing to do
 * while stopped: the next start reads the box.
 */
static void twin_follow(obs_data_t *settings)
{
	struct lunalux_output *ctx = the_context;
	if (!ctx)
		return;
	pthread_mutex_lock(&ctx->twin_lock);
	/* `sender` and `twin` change only under `twin_lock`, which is held. */
	const bool wanted = ctx->sender && ll_twin_goes(obs_data_get_bool(settings, S_TWIN),
							ctx->video_on, ctx->codec);
	const bool running = ctx->twin != NULL;
	if (wanted && !running)
		twin_open_locked(ctx);
	else if (!wanted && running)
		twin_close_locked(ctx);
	if (!obs_data_get_bool(settings, S_TWIN))
		ctx->twin_note[0] = '\0';
	pthread_mutex_unlock(&ctx->twin_lock);
	if (wanted != running) {
		advertise_current();
		panel_redraw_due = true;
	}
}

/*
 * One frame of OBS's program, packed onto the wire.
 *
 * Called on libobs's own raw-video thread at the canvas rate. Everything
 * here is bounded work on a buffer already allocated: acquire a frame from
 * the sender's pool, pack into it, submit. No allocation, no lock, nothing
 * that can wait — a callback that blocked here would stall OBS's whole
 * video pipeline.
 *
 * `LL_AGAIN` from acquire is the pool being empty, which means this
 * producer is ahead of the media clock. The answer is to drop *this* frame
 * and offer the next: a sender's queue is latency, not safety, and a live
 * program that falls behind should send the current picture rather than
 * crawl through a backlog.
 */
/* What `fill_planar` needs: the output, and the frame libobs handed it. */
struct planar_fill {
	const struct lunalux_output *ctx;
	const struct video_data *frame;
};

/* `fill_planar`'s own refusal, distinct from every LL_ code. */
#define FILL_UNFILLABLE 100

/*
 * OBS-11: one of libobs's 4:4:4 frames into the planes the codec will read
 * — called by `lunalux_sender_fill_planar` with them mapped, so this is
 * the one pass the pixels take between OBS and the encoder.
 */
static int32_t fill_planar(void *user, const LlPlanarFrame *out)
{
	const struct planar_fill *fill = user;
	const struct video_data *frame = fill->frame;
	if (out->width != fill->ctx->info.width || out->height != fill->ctx->info.height)
		return FILL_UNFILLABLE;
	bool filled;
	if (fill->ctx->planar_from == VIDEO_FORMAT_P416) {
		const uint8_t *const planes[2] = {frame->data[0], frame->data[1]};
		const uint32_t strides[2] = {frame->linesize[0], frame->linesize[1]};
		filled = ll_planar444_from_p416(out->planes, out->strides, out->lens, out->width,
						out->height, planes, strides);
	} else {
		const uint8_t *const planes[3] = {frame->data[0], frame->data[1], frame->data[2]};
		const uint32_t strides[3] = {frame->linesize[0], frame->linesize[1],
					     frame->linesize[2]};
		filled = ll_planar444_from_i444(out->planes, out->strides, out->lens, out->width,
						out->height, planes, strides);
	}
	return filled ? LL_OK : FILL_UNFILLABLE;
}

/*
 * The planar half of `output_raw_video`, under `frame_lock`. The same
 * policy as the pgroup half: a busy pool drops this frame, and a frame that
 * cannot be filled is never sent.
 */
static void send_planar(struct lunalux_output *ctx, struct video_data *frame)
{
	struct planar_fill fill = {.ctx = ctx, .frame = frame};
	const uint64_t began = os_gettime_ns();
	const int rc = lunalux_sender_fill_planar(ctx->sender, fill_planar, &fill);
	if (rc == LL_OK) {
		ctx->pixel_ns += os_gettime_ns() - began;
		ctx->pixel_frames++;
		return;
	}
	if (rc == LL_AGAIN) {
		ctx->frames_no_buffer++;
		return;
	}
	if (ctx->frames_unpackable++ == 0)
		blog(LOG_WARNING,
		     "[lunalux] a frame from OBS could not be written for the codec (%ux%u %s, "
		     "strides %u/%u/%u): %s — stop and start the output",
		     ctx->info.width, ctx->info.height, get_video_format_name(ctx->planar_from),
		     frame->linesize[0], frame->linesize[1], frame->linesize[2],
		     rc == FILL_UNFILLABLE ? "its geometry is not the sender's"
					   : lunalux_last_error());
}

/*
 * LAT-02: this canvas frame, by its latency-pattern counter, against when
 * OBS rendered it (`frame->timestamp`, on `os_gettime_ns`'s clock), when
 * the output was given it and when it reached the sender's queue. See
 * `latency-trace.h`; a canvas without the pattern costs the read.
 */
static void trace_canvas(const struct lunalux_output *ctx, const struct video_data *frame,
			 uint64_t seen_ns)
{
	const uint64_t queued_ns = os_gettime_ns();
	enum ll_strip_samples samples = LL_STRIP_U16_10BIT;
	if (ctx->planar_from == VIDEO_FORMAT_I444)
		samples = LL_STRIP_U8;
	else if (ctx->planar_from == VIDEO_FORMAT_P416)
		samples = LL_STRIP_U16;
	uint32_t counter = 0;
	const bool found = ll_strip_read(frame->data[0], frame->linesize[0], ctx->info.width,
					 ctx->info.height, samples, &counter);
	ll_trace_output_frame(found, counter, frame->timestamp, seen_ns, queued_ns);
}

/*
 * OBS-22: the picture's packed frame, copied into the twin's. Under
 * `frame_lock`, with a twin, before the picture's frame is submitted. The
 * two frames are the same pgroups, so this is one copy; a twin whose
 * frames are another size (it cannot be, while the canvas cannot change
 * under a running output) is counted, not fed.
 */
static void send_twin(struct lunalux_output *ctx, const LlSenderFrame *packed)
{
	LlSenderFrame out;
	if (lunalux_sender_acquire(ctx->twin, &out) != LL_OK) {
		ctx->twin_frames_no_buffer++;
		return;
	}
	if (out.len != packed->len || out.row_bytes != packed->row_bytes) {
		lunalux_sender_frame_release(&out);
		if (ctx->twin_frames_unfit++ == 0)
			blog(LOG_WARNING,
			     "[lunalux] the PyroWave twin's frames are %zu bytes, the picture's %zu — "
			     "not feeding it; stop and start the output",
			     out.len, packed->len);
		return;
	}
	const uint64_t began = os_gettime_ns();
	memcpy(out.data, packed->data, out.len);
	ctx->twin_copy_ns += os_gettime_ns() - began;
	ctx->twin_frames_in++;
	lunalux_sender_submit(ctx->twin, &out);
}

/*
 * One frame to the sender: packed into pgroups, or written into the
 * codec's planes. Under `frame_lock`, with a sender. `seen_ns` is when
 * libobs handed it over, for LAT-02's budget: a frame the picture held
 * for its sound counts the hold in "output → sender".
 */
static void send_frame(struct lunalux_output *ctx, struct video_data *frame, uint64_t seen_ns)
{
	if (ctx->planar_from != VIDEO_FORMAT_NONE) {
		send_planar(ctx, frame);
		trace_canvas(ctx, frame, seen_ns);
		return;
	}

	LlSenderFrame out;
	if (lunalux_sender_acquire(ctx->sender, &out) != LL_OK) {
		ctx->frames_no_buffer++;
		return;
	}

	const uint8_t *const planes[3] = {frame->data[0], frame->data[1], frame->data[2]};
	const uint32_t strides[3] = {frame->linesize[0], frame->linesize[1], frame->linesize[2]};
	const uint64_t began = os_gettime_ns();
	if (!ll_pgroups_pack_i210(out.data, out.len, out.row_bytes, ctx->info.width,
				  ctx->info.height, planes, strides)) {
		/*
		 * The geometry changed under us, or libobs gave a format
		 * this cannot read. Give the buffer back rather than
		 * submitting whatever was in it: the far end would see one
		 * frame of the previous picture, which is worse than a
		 * skipped slot because it looks like a working stream.
		 */
		lunalux_sender_frame_release(&out);
		if (ctx->frames_unpackable++ == 0)
			blog(LOG_WARNING,
			     "[lunalux] a frame from OBS could not be packed (%ux%u, strides "
			     "%u/%u/%u) — stop and start the output",
			     ctx->info.width, ctx->info.height, strides[0], strides[1], strides[2]);
		return;
	}

	ctx->pixel_ns += os_gettime_ns() - began;
	ctx->pixel_frames++;
	/* OBS-22: one canvas frame feeds both senders. */
	if (ctx->twin)
		send_twin(ctx, &out);
	lunalux_sender_submit(ctx->sender, &out);
	trace_canvas(ctx, frame, seen_ns);
}

/*
 * OBS-19: the frame through the line it waits in for its sound, or
 * straight on when there is no wait. Under `frame_lock`. A wait that grew
 * holds this frame back (a slot the sender skips); one that shrank sends
 * only the newest frame due and drops the rest, counted.
 */
static void send_held(struct lunalux_output *ctx, struct video_data *frame, uint64_t seen_ns)
{
	const uint32_t hold = ctx->lipsync.hold;
	if (!hold && !ll_frame_hold_count(&ctx->held)) {
		send_frame(ctx, frame, seen_ns);
		return;
	}
	const uint32_t rows[LL_FRAME_HOLD_PLANES] = {ctx->info.height, ctx->info.height,
						     ctx->info.height};
	const uint8_t *const planes[LL_FRAME_HOLD_PLANES] = {frame->data[0], frame->data[1],
							     frame->data[2]};
	if (!ll_frame_hold_push(&ctx->held, planes, frame->linesize, rows, frame->timestamp,
				seen_ns)) {
		/* No room or no memory: this frame goes now rather than not at
		 * all, and the line drains. */
		send_frame(ctx, frame, seen_ns);
		return;
	}
	ctx->hold_frames_sum += hold;
	while (ll_frame_hold_count(&ctx->held) > hold + 1) {
		ll_frame_hold_pop(&ctx->held);
		ctx->hold_dropped++;
	}
	if (ll_frame_hold_count(&ctx->held) > hold) {
		const struct ll_held_frame *f = ll_frame_hold_front(&ctx->held);
		struct video_data out = {0};
		for (size_t i = 0; i < LL_FRAME_HOLD_PLANES; i++) {
			out.data[i] = f->data[i];
			out.linesize[i] = f->linesize[i];
		}
		out.timestamp = f->timestamp;
		send_frame(ctx, &out, f->seen_ns);
		ll_frame_hold_pop(&ctx->held);
	}
}

static void output_raw_video(void *data, struct video_data *frame)
{
	struct lunalux_output *ctx = data;
	const uint64_t seen_ns = os_gettime_ns();

	pthread_mutex_lock(&ctx->frame_lock);
	/* OBS-17: the sound alone takes no frames — its capture asks for audio
	 * only, and a sender opened audio-only has nowhere to put one. */
	if (!ctx->sender || !ctx->video_on) {
		pthread_mutex_unlock(&ctx->frame_lock);
		return;
	}

	ctx->frames_in++;
	log_stages(ctx, seen_ns);
	if (frame->timestamp && seen_ns > frame->timestamp) {
		ctx->av_picture_in_ns += seen_ns - frame->timestamp;
		ctx->av_picture_frames++;
		ll_lipsync_picture(&ctx->lipsync, (int64_t)(seen_ns - frame->timestamp), seen_ns);
	}

	if (!ctx->hold_on) {
		send_frame(ctx, frame, seen_ns);
		pthread_mutex_unlock(&ctx->frame_lock);
		return;
	}

	/* The sender's own wait, once a second: its means move slowly. */
	if (seen_ns >= ctx->lipsync_sender_due_ns) {
		ctx->lipsync_sender_due_ns = seen_ns + 1000000000ULL;
		LlSenderStats stats = {0};
		if (lunalux_sender_stats(ctx->sender, &stats) == LL_OK && stats.frames_taken)
			ll_lipsync_sender(&ctx->lipsync,
					  (int64_t)(stats.queue_wait_mean_ns + stats.lead_mean_ns));
	}
	const bool changed = ll_lipsync_judge(&ctx->lipsync, seen_ns);
	if (changed)
		ctx->hold_changes++;
	const uint32_t hold = ctx->lipsync.hold;
	const double gap_ms = ll_lipsync_gap_ns(&ctx->lipsync) / 1e6;
	const double sound_ms = ctx->lipsync.sound_ns / 1e6;
	const double picture_ms = (ctx->lipsync.picture_in_ns + ctx->lipsync.sender_wait_ns) / 1e6;
	const double period_ms = (double)ctx->lipsync.period_ns / 1e6;

	send_held(ctx, frame, seen_ns);
	pthread_mutex_unlock(&ctx->frame_lock);

	if (changed)
		blog(LOG_INFO,
		     "[lunalux] lip-sync: the picture now waits %u frame%s (%.1f ms) for its sound. "
		     "OBS's sound leaves %.1f ms after OBS made it, its picture %.1f ms without "
		     "the wait [hold_frames=%u gap_ms=%.2f sound_ms=%.2f picture_ms=%.2f]",
		     hold, hold == 1 ? "" : "s", hold * period_ms, sound_ms, picture_ms, hold, gap_ms,
		     sound_ms, picture_ms);
}

/*
 * One line about the audio clock (OBS-07): what the two clocks are doing
 * and what the resampler is doing about it. The bracketed tail is for a
 * script reading the log afterwards; the sentence is for a person.
 */
static void log_drift(const struct lunalux_drift_report *r, bool whole_run, double obs_wait_ms)
{
	const double drift = whole_run ? r->run_drift_ppm : r->drift_ppm;
	const double correction = whole_run ? r->run_correction_ppm : r->correction_ppm;
	const double seconds = whole_run ? r->run_seconds : r->window_seconds;
	blog(LOG_INFO,
	     "[lunalux] audio clock%s: OBS's sound runs %+.2f ppm against the media clock "
	     "(measured over %.0f s); the resampler corrects %+.2f ppm; low-water %.1f ms, "
	     "lowest %.1f ms; OBS's longest wait between blocks %.1f ms; "
	     "gaps %" PRIu64 " (%" PRIu64 " frames), lost %" PRIu64 "; events set aside %" PRIu64
	     " (%.0f frames)%s "
	     "[drift_ppm=%+.3f correction_ppm=%+.3f seconds=%.0f level_ms=%.1f lowest_ms=%.1f "
	     "obs_wait_ms=%.1f gaps=%" PRIu64 " gap_frames=%" PRIu64 " lost=%" PRIu64
	     " events=%" PRIu64 " loop_ppm=%+.2f test_ppm=%+.1f]",
	     whole_run ? " over the run" : "", drift, seconds, correction, r->level_ms,
	     r->lowest_ms, obs_wait_ms, r->gaps, r->gap_frames, r->lost_frames, r->events,
	     r->event_frames, r->test_ppm != 0.0 ? " (TEST OFFSET IN FORCE)" : "", drift,
	     correction, seconds, r->level_ms, r->lowest_ms, obs_wait_ms, r->gaps, r->gap_frames,
	     r->lost_frames, r->events, r->integral_ppm, r->test_ppm);
}

/*
 * One block of OBS's program audio, handed to the 2110-30 essence.
 *
 * Called on libobs's own audio thread, about every 21 ms. Everything here
 * is bounded work on buffers that already exist: the drift loop resamples
 * the block into its queue, and the FFI's ring takes as much of the queue
 * as it has room for, converting to wire samples on this thread. Nothing
 * allocates, nothing waits — a callback that blocked here would stall
 * OBS's whole audio pipeline, which is the failure this path's landmine
 * test is named after. `lunalux_sender_stats` is a handful of atomic
 * loads.
 *
 * Until OBS-07 each block went straight into the ring, and a full ring
 * refused it whole. OBS makes its sound on this Mac's clock, the wire
 * takes it on the media clock, and nothing held the level between them:
 * the 2026-09-23 bench refused 123,904 frames and sent 131,760 of silence
 * over 9.3 hours, a ~21 ms hole every few minutes. Now the ring is handed
 * only what it has room for, and the loop keeps its level where neither
 * wall is near (see `audio-drift.h`).
 */
static void take_sound(void *data, struct audio_data *frames)
{
	struct lunalux_output *ctx = data;

	pthread_mutex_lock(&ctx->frame_lock);
	if (!ctx->sender || !ctx->audio_channels || !ctx->drift_on || ctx->drift_frozen ||
	    !frames->data[0] || !frames->frames) {
		pthread_mutex_unlock(&ctx->frame_lock);
		return;
	}

	/* OBS-15's landmine, on purpose: AUDIO_TEST_STALL_ENV holds this real
	 * callback — libobs's own audio thread — for as long as it says,
	 * once, proving the safety margin against exactly the failure this
	 * function's own doc comment above warns a bug would cause. Unlocked
	 * for the sleep itself, so a concurrent stop is not held up by a
	 * test hook nobody but this one script sets. */
	if (ctx->audio_test_stall_ms && !ctx->audio_test_stall_fired && ctx->started_ns &&
	    os_gettime_ns() - ctx->started_ns >= (uint64_t)(AUDIO_TEST_STALL_AT_SECONDS * 1e9)) {
		const uint32_t stall_ms = ctx->audio_test_stall_ms;
		ctx->audio_test_stall_fired = true;
		pthread_mutex_unlock(&ctx->frame_lock);
		blog(LOG_WARNING, "[lunalux] TEST: stalling OBS's own audio thread for %u ms now (%s).",
		     stall_ms, AUDIO_TEST_STALL_ENV);
		os_sleep_ms(stall_ms);
		pthread_mutex_lock(&ctx->frame_lock);
		if (!ctx->sender || !ctx->audio_channels || !ctx->drift_on || ctx->drift_frozen) {
			pthread_mutex_unlock(&ctx->frame_lock);
			return;
		}
	}

	ctx->audio_blocks_in++;
	const uint64_t now_ns = os_gettime_ns();
	if (ctx->audio_last_block_ns && now_ns - ctx->audio_last_block_ns > ctx->audio_longest_wait_ns)
		ctx->audio_longest_wait_ns = now_ns - ctx->audio_last_block_ns;
	ctx->audio_last_block_ns = now_ns;
	/* Interleaved float, because that is what the conversion asked libobs
	 * for: one plane, `frames × channels` values. */
	const float *samples = (const float *)frames->data[0];

	/* OBS-06: is the programme making any sound? Measured on the mix as
	 * OBS handed it over, before any carve, because the question is about
	 * OBS's scene rather than about the wire. Exact zero is the test —
	 * that is what libobs mixes when no source is producing anything, and
	 * a quiet-but-live source is not this warning's business. */
	const float block_peak =
		lunalux_audio_peak(samples, (size_t)frames->frames * ctx->source_channels);
	if (block_peak > ctx->audio_peak)
		ctx->audio_peak = block_peak;
	bool say_silent = false, say_back = false;
	if (block_peak == 0.0f) {
		ctx->audio_silent_frames += frames->frames;
		if (!ctx->audio_silence_reported &&
		    ctx->audio_silent_frames >=
			    (uint64_t)SILENCE_REPORT_SECONDS * ctx->info.audio_sample_rate) {
			ctx->audio_silence_reported = true;
			say_silent = true;
		}
	} else {
		say_back = ctx->audio_silence_reported;
		ctx->audio_silent_frames = 0;
		ctx->audio_silence_reported = false;
	}

	/* A block bigger than anything was sized for is refused whole and
	 * counted — half a block is a click. libobs hands out 1024 frames;
	 * this is room for four times that. */
	if (frames->frames > (uint32_t)AUDIO_OUTPUT_FRAMES * 4) {
		const bool first = ctx->audio_blocks_oversized++ == 0;
		pthread_mutex_unlock(&ctx->frame_lock);
		if (first)
			blog(LOG_WARNING,
			     "[lunalux] an audio block of %u frames is larger than this output "
			     "was sized for (%u) and was dropped whole. The count is in the "
			     "panel.",
			     (unsigned)frames->frames, (unsigned)AUDIO_OUTPUT_FRAMES * 4);
		return;
	}

	/* The ring's level and its count of silence sent, just before this
	 * block: the loop's two observations of the wire. */
	LlSenderStats stats = {0};
	lunalux_sender_stats(ctx->sender, &stats);
	lunalux_drift_take(&ctx->drift, samples, frames->frames, stats.audio_buffer_frames,
			   stats.audio_frames_silence);

	/* Hand the ring what it has room for. The embed carve fans the mix
	 * out on the way (see `audio-fan.h` for the mapping); what does not
	 * go in now waits in the loop's queue for the next block. */
	const float *ready = NULL;
	const size_t count = lunalux_drift_ready(&ctx->drift, stats.audio_buffer_frames,
						 ctx->fan_buffer ? ctx->fan_buffer_frames : SIZE_MAX,
						 &ready);
	int rc = LL_OK;
	if (count) {
		const float *wire = ready;
		if (ctx->fan_buffer) {
			if (ctx->replicate)
				lunalux_replicate_audio(ready, ctx->fan_buffer, count,
							ctx->source_channels, ctx->audio_channels);
			else
				lunalux_fan_out_audio(ready, ctx->fan_buffer, count,
						      ctx->source_channels, ctx->audio_channels);
			wire = ctx->fan_buffer;
		}
		rc = lunalux_sender_audio_push(ctx->sender, wire, (uint32_t)count);
		if (rc == LL_OK)
			lunalux_drift_release(&ctx->drift, count);
	}
	/* OBS-19: this block's age as libobs hands it over, and how long its
	 * last sample now waits before it leaves — everything queued ahead of
	 * it, here and in the engine's ring, and the sender's lead. */
	if (frames->timestamp && now_ns > frames->timestamp && ctx->info.audio_sample_rate) {
		const uint64_t rate = ctx->info.audio_sample_rate;
		const uint64_t waiting = (uint64_t)stats.audio_buffer_frames +
					 (rc == LL_OK ? count : 0) + ctx->drift.queue_frames;
		const int64_t block_ns = (int64_t)((uint64_t)frames->frames * 1000000000ULL / rate);
		const int64_t in_ns = (int64_t)(now_ns - frames->timestamp) - block_ns;
		/* The ring's level, and then how far ahead of its departure the
		 * sender takes sound out of it (`audio_lead_mean_ns`): about half
		 * a burst period since LAT-03, a frame period before. */
		const int64_t wait_ns = (int64_t)(waiting * 1000000000ULL / rate) +
					(int64_t)stats.audio_lead_mean_ns;
		ctx->av_sound_in_ns += in_ns;
		ctx->av_sound_wait_ns += wait_ns;
		ctx->av_sound_blocks++;
		ll_lipsync_sound(&ctx->lipsync, in_ns + wait_ns, now_ns);
	}
	const bool first_refusal = rc == LL_AGAIN && ctx->audio_blocks_refused++ == 0;

	/* Once a second, whether the audio clock has something to say. */
	struct lunalux_drift_report report;
	bool say_drift = false, say_trace = false;
	if (ctx->drift_trace && ctx->drift.steps != ctx->drift_traced_steps) {
		ctx->drift_traced_steps = ctx->drift.steps;
		lunalux_drift_report(&ctx->drift, &report);
		say_trace = true;
	}
	const double obs_wait_ms = (double)ctx->audio_longest_wait_ns / 1e6;
	ctx->drift_frames_since_report += frames->frames;
	if (ctx->drift_frames_since_report >= ctx->info.audio_sample_rate) {
		ctx->drift_frames_since_report = 0;
		lunalux_drift_report(&ctx->drift, &report);
		if (report.measured && report.run_seconds >= ctx->drift_next_log) {
			say_drift = true;
			ctx->drift_next_log = report.run_seconds + DRIFT_LOG_SECONDS;
		}
	}
	pthread_mutex_unlock(&ctx->frame_lock);

	if (first_refusal)
		blog(LOG_WARNING,
		     "[lunalux] the engine's audio buffer refused a hand-off it should have had "
		     "room for. Nothing is lost — the sound waits and goes in with the next "
		     "block — but the engine's buffer is smaller than this output assumes (%d "
		     "ms), and its 'dropped' count now counts retries.",
		     LUNALUX_DRIFT_HANDOFF_MS);
	if (say_trace)
		blog(LOG_INFO,
		     "[lunalux] audio trace: step %" PRIu64 " mean %.2f ms (target %.2f) low %.2f ms "
		     "lowest %.2f ms | I %+.1f applied %+.1f ppm | drift %+.1f corr %+.1f over %.0f s "
		     "| wait %.1f ms gaps %" PRIu64 " events %" PRIu64,
		     report.steps, report.mean_ms, report.target_mean_ms, report.level_ms,
		     report.lowest_ms, report.integral_ppm, report.applied_ppm, report.drift_ppm,
		     report.correction_ppm, report.window_seconds, obs_wait_ms, report.gaps,
		     report.events);
	if (say_drift)
		log_drift(&report, false, obs_wait_ms);
	if (say_silent)
		blog(LOG_WARNING,
		     "[lunalux] OBS's programme audio has been digital silence for %d s. "
		     "The audio flow is running and carrying nothing: no source in this "
		     "scene collection is making sound, or every one is muted. Check the "
		     "Audio Mixer.",
		     SILENCE_REPORT_SECONDS);
	if (say_back)
		blog(LOG_INFO, "[lunalux] OBS's programme audio has sound again.");
}

/* libobs's raw output's sound — taken only when the mix is not connected
 * (LUNALUX_OBS_AUDIO_FROM_RAW=1), or not at all. */
static void output_raw_audio(void *data, struct audio_data *frames)
{
	struct lunalux_output *ctx = data;
	if (ctx->mix_connected)
		return;
	take_sound(data, frames);
}

/* OBS-20: OBS's mix, block by block as it is mixed (`audio_output_connect`
 * in `output_start`). The same handling as ever; only the door differs. */
static void output_mix_audio(void *param, size_t mix_idx, struct audio_data *frames)
{
	UNUSED_PARAMETER(mix_idx);
	take_sound(param, frames);
}

static void output_update(void *data, obs_data_t *settings)
{
	UNUSED_PARAMETER(data);
	/* Re-advertised on every change, and `advertise` decides what that
	 * means: stopped, the node learns what the next start will send;
	 * sending, it goes on hearing what the wire carries, renamed if the
	 * name changed (OBS-13). Whether a change restarts the stream is the
	 * panel's business (`apply_settings`), not this callback's — a
	 * controller's own changes come through here too. */
	advertise(settings);
}

static void output_destroy(void *data)
{
	struct lunalux_output *ctx = data;
	lunalux_sender_free(ctx->twin);
	ctx->twin = NULL;
	lunalux_sender_free(ctx->sender);
	ctx->sender = NULL;
	/* After the sender, for the same reason `stop` does it in that
	 * order: a sender must not outlive the engine it was opened on. */
	lunalux_engine_free(ctx->clock_engine);
	ctx->clock_engine = NULL;
	bfree(ctx->fan_buffer);
	ctx->fan_buffer = NULL;
	if (ctx->drift_on)
		lunalux_drift_free(&ctx->drift);
	ctx->drift_on = false;
	ll_frame_hold_free(&ctx->held);
	pthread_mutex_destroy(&ctx->frame_lock);
	pthread_mutex_destroy(&ctx->twin_lock);
	bfree(ctx->destination);
	bfree(ctx->audio_destination);
	bfree(ctx->iface);
	bfree(ctx->label);
	bfree(ctx->sdp);
	if (the_context == ctx)
		the_context = NULL;
	bfree(ctx);
}

static uint64_t output_total_bytes(void *data)
{
	struct lunalux_output *ctx = data;
	LlSenderStats stats = {0};
	if (!ctx->sender || lunalux_sender_stats(ctx->sender, &stats) != LL_OK)
		return 0;
	return stats.payload_bytes;
}

static int output_dropped_frames(void *data)
{
	struct lunalux_output *ctx = data;
	LlSenderStats stats = {0};
	if (!ctx->sender || lunalux_sender_stats(ctx->sender, &stats) != LL_OK)
		return (int)ctx->frames_no_buffer;
	return (int)(ctx->frames_no_buffer + stats.frames_dropped_queue_full);
}

/* ------------------------------------------------------------------ */
/* Starting and stopping, from all three directions                    */
/* ------------------------------------------------------------------ */

static void pump_audio_node(void);
static void persist_settings(obs_data_t *settings);

/*
 * Start the transmission. `by_controller` records who asked, which is what
 * decides whether a controller may later stop it (decision 4).
 */
static bool start_sending(bool by_controller)
{
	if (!the_output || obs_output_active(the_output))
		return true;
	if (the_context)
		the_context->started_by_controller = by_controller;
	if (obs_output_start(the_output))
		return true;

	const char *problem = obs_output_get_last_error(the_output);
	blog(LOG_WARNING, "[lunalux] the output would not start: %s",
	     problem ? problem : "no reason given");
	if (the_context)
		the_context->started_by_controller = false;
	/* The node must not be left saying this machine is transmitting
	 * something it could not start — the sender-side twin of the
	 * source's `receiver_closed`. */
	if (lunalux_node()) {
		if (nmos_key)
			lunalux_node_sender_transmitting(lunalux_node(), nmos_key, 0);
		if (audio_nmos_key && audio_advertised)
			lunalux_node_sender_transmitting(lunalux_node(), audio_nmos_key, 0);
	}
	return false;
}

static void stop_sending(void)
{
	if (the_output && obs_output_active(the_output))
		obs_output_stop(the_output);
}

/* How long a restart waits for libobs to finish stopping. The wait is for
 * one thread to disconnect the raw callbacks, which takes milliseconds. */
#define RESTART_WAIT_MS 3000

/*
 * Stop the transmission and start it again with the settings as they are
 * now, keeping who started it. `why` goes in the log and, as `note`, in
 * the new transmission's status.
 *
 * The wait is load-bearing. `output_stop` returns with libobs's `active`
 * flag still set: `obs_output_end_data_capture` clears it on a thread of
 * its own (`end_data_capture_thread`). `start_sending` reads an active
 * output as already started, so starting straight after a stop could do
 * nothing at all and leave the output stopped.
 */
static void restart_sending(const char *why, const char *note)
{
	if (!the_output || !obs_output_active(the_output))
		return;
	const bool theirs = the_context && the_context->started_by_controller;
	blog(LOG_INFO, "[lunalux] restarting the transmission %s — the picture will break for a "
		       "moment",
	     why);
	stop_sending();
	for (int waited = 0; obs_output_active(the_output) && waited < RESTART_WAIT_MS;
	     waited += 10)
		os_sleep_ms(10);
	if (obs_output_active(the_output)) {
		blog(LOG_WARNING, "[lunalux] the output did not finish stopping within %d ms; "
				  "not restarting it",
		     RESTART_WAIT_MS);
		if (the_context)
			set_status(the_context, "Stopped to restart, and OBS did not finish "
						"stopping in time.\nStart the output again.");
		panel_redraw_due = true;
		return;
	}
	if (the_context)
		snprintf(the_context->restart_note, sizeof(the_context->restart_note), "%s",
			 note ? note : "");
	start_sending(theirs);
}

/*
 * Take what a controller now wants of this output, and make it so.
 *
 * A *state*, not an event (ADR 0022), reconciled against what this machine
 * is actually doing — so a message lost to a Bench restart costs a resync
 * and never a wrong send state.
 *
 *   transmitting      -> start, and remember a controller asked
 *   not transmitting  -> stop, but only a transmission a controller started
 *
 * The second half is the rule the source learned the hard way: a fresh
 * attachment resyncs by reading the node's own view, which for a sender
 * nobody has routed says "not transmitting". Acting on that blindly would
 * stop a stream the operator started by hand, which is the one thing the
 * manual path must never suffer for the automatic one existing.
 */
static void pump_node(void)
{
	if (!nmos_key || !lunalux_node())
		return;

	LlNodeChange change;
	if (lunalux_node_take_sender_change(lunalux_node(), nmos_key, &change) == LL_OK) {
		obs_data_t *settings = obs_output_get_settings(the_output);
		const bool video_set = settings && obs_data_get_bool(settings, S_VIDEO);
		const bool active = obs_output_active(the_output);
		if (change.transmitting && !video_set && settings) {
			/* OBS-17: the video sender stays on the node while Send
			 * video is off (`advertise_video_off`), and enabling it is
			 * how a controller turns the picture back on: a restart
			 * while the sound is going, a start when nothing is. */
			blog(LOG_INFO, "[lunalux] a controller switched this machine's video essence on");
			obs_data_set_bool(settings, S_VIDEO, true);
			persist_settings(settings);
			if (active)
				restart_sending("for a controller switching the video on",
						"Restarted: a controller switched the video on.");
			else
				start_sending(true);
			panel_redraw_due = true;
		} else if (change.transmitting) {
			if (!active) {
				blog(LOG_INFO,
				     "[lunalux] a controller started this machine's output%s%s",
				     change.group ? " to " : "", change.group ? change.group : "");
				start_sending(true);
			}
		} else if (the_context && the_context->started_by_controller &&
			   the_context->video_on) {
			/* Only a transmission carrying the picture: the video sender
			 * of the sound alone is inactive already, and a resync saying
			 * so must not stop the sound. */
			blog(LOG_INFO, "[lunalux] a controller stopped this machine's output");
			stop_sending();
		}
		obs_data_release(settings);
		lunalux_node_change_release(&change);
	}

	pump_audio_node();
}

/*
 * The audio sender's own half of the same question.
 *
 * A controller enabling or disabling the *audio* sender changes what the
 * transmission carries, and the only way to change that is to restart it
 * (decision 6 in this file's header). So this writes the operator's setting
 * and restarts, which is honest — the audio group really does go quiet, and
 * a controller reading `active` sees the truth — at the cost of a break in
 * the video for the length of one restart. The break is logged when it
 * happens, because an unexplained glitch on a program feed is the worst
 * thing a plugin can do quietly.
 *
 * With nothing transmitting, switching it on starts the output and
 * switching it off only writes the setting (OBS-16).
 *
 * This only works because the audio sender stays on the node while audio
 * is off (`advertise_audio_off`): before OBS-16 a controller's disable
 * removed it, and the enable that should have come back here answered 404.
 */
static void pump_audio_node(void)
{
	if (!audio_nmos_key || !the_output)
		return;

	LlNodeChange change;
	if (lunalux_node_take_sender_change(lunalux_node(), audio_nmos_key, &change) != LL_OK)
		return;
	const bool wanted = change.transmitting != 0;
	lunalux_node_change_release(&change);

	obs_data_t *settings = obs_output_get_settings(the_output);
	if (!settings)
		return;
	const bool carrying = the_context && the_context->audio_channels != 0;
	const bool configured = obs_data_get_bool(settings, S_AUDIO);

	/* A controller may only switch audio *off* if it is the reason it is
	 * on — the same manual-path rule the video half follows, and the same
	 * reason: a fresh attachment's resync says "not transmitting" about a
	 * sender nobody has routed, and acting on that would silence an
	 * operator's own audio. */
	if (!wanted && !(the_context && the_context->started_by_controller)) {
		obs_data_release(settings);
		return;
	}
	if (wanted == configured && wanted == carrying) {
		obs_data_release(settings);
		return;
	}

	blog(LOG_INFO, "[lunalux] a controller switched this machine's audio essence %s",
	     wanted ? "on" : "off");
	obs_data_set_bool(settings, S_AUDIO, wanted);
	persist_settings(settings);

	/*
	 * Nothing transmitting (OBS-16). Switching the sound on is a start —
	 * the sound has no session of its own to live in, and a sender a
	 * controller enabled that then sends nothing would be the node saying
	 * something untrue. The picture comes with it, as a controller
	 * started it. Switching it off has nothing to stop: the node is told,
	 * and the setting waits for the next start.
	 */
	if (!obs_output_active(the_output)) {
		if (wanted) {
			blog(LOG_INFO, "[lunalux] a controller switched the audio on with nothing "
				       "sending, so the output starts");
			start_sending(true);
		} else {
			advertise_current();
		}
		panel_redraw_due = true;
		obs_data_release(settings);
		return;
	}

	/*
	 * Audio on or off restarts the stream, from the panel and from a
	 * controller alike (OBS-13, `ll_field_effect`): a controller asked for
	 * a *state*, and "it will happen next time" is not that state. The
	 * video goes with it for the length of one restart; that cost is
	 * decision 6, and it is said out loud.
	 */
	restart_sending(wanted ? "for a controller switching the audio on"
			       : "for a controller switching the audio off",
			wanted ? "Restarted: a controller switched the audio on."
			       : "Restarted: a controller switched the audio off.");
	obs_data_release(settings);
}

/*
 * OBS-10: hold a compressed transmission to its frame rate.
 *
 * The engine's compressed session unpacks and encodes each frame on one
 * thread, one after the other. If that takes longer than a frame, it
 * cannot keep the rate — it skips slots and the far end sees missing
 * frames, with nothing here saying why. So once a second the last
 * interval's cost is judged against the frame period, and a transmission
 * over it for LL_ENCODE_STRIKES seconds running is **stopped, with the
 * reason in the panel and the log**, and the Send setting unticked so the
 * next launch does not do the same thing again. An operator can lower the
 * resolution or the rate, or choose uncompressed.
 *
 * Runs on the node thread, the only regular thread this output has; the
 * sender is read under `frame_lock` so `stop` cannot free it mid-read.
 */
static void watch_encoder(void)
{
	struct lunalux_output *ctx = the_context;
	if (!ctx)
		return;
	const uint64_t now = os_gettime_ns();

	pthread_mutex_lock(&ctx->frame_lock);
	if (!ctx->sender || !ctx->codec[0] || now < ctx->next_encode_check_ns) {
		pthread_mutex_unlock(&ctx->frame_lock);
		return;
	}
	ctx->next_encode_check_ns = now + (uint64_t)ENCODE_CHECK_MS * 1000000ULL;
	LlCodecInterval interval;
	if (lunalux_sender_take_interval(ctx->sender, &interval) != LL_OK) {
		pthread_mutex_unlock(&ctx->frame_lock);
		return;
	}
	if (interval.frames) {
		ctx->last_interval = interval;
		ctx->have_interval = true;
	}
	/* OBS-11: this output's own share of the same second. */
	if (ctx->pixel_frames > ctx->pixel_frames_checked)
		ctx->last_pixel_ms = (double)(ctx->pixel_ns - ctx->pixel_ns_checked) /
				     (double)(ctx->pixel_frames - ctx->pixel_frames_checked) / 1e6;
	ctx->pixel_ns_checked = ctx->pixel_ns;
	ctx->pixel_frames_checked = ctx->pixel_frames;
	const uint64_t cost = interval.mean_ns + interval.unpack_mean_ns;
	const enum ll_encode_verdict verdict =
		ll_encode_watch_step(&ctx->encode_watch, interval.frames, cost, ctx->encode_budget_ns);
	if (verdict == LL_ENCODE_REFUSE)
		snprintf(ctx->refused, sizeof(ctx->refused),
			 "Stopped: %s cannot keep up with this canvas.\n"
			 "Each frame took %.1f ms to encode (%.1f ms of it unpacking),\n"
			 "and a frame at %" PRIu32 "/%" PRIu32 " fps has %.1f ms.\n"
			 "It was over for %d seconds running, so frames were being skipped.\n"
			 "Lower the resolution or frame rate in Settings → Video,\n"
			 "or choose Uncompressed, then start the output again.",
			 ctx->codec, (double)cost / 1e6, (double)interval.unpack_mean_ns / 1e6,
			 ctx->info.fps_num, ctx->info.fps_den,
			 (double)ctx->encode_budget_ns / 1e6, LL_ENCODE_STRIKES);
	pthread_mutex_unlock(&ctx->frame_lock);

	if (verdict == LL_ENCODE_BEHIND)
		blog(LOG_WARNING,
		     "[lunalux] %s is behind: %.2f ms a frame against %.2f ms (%d of %d)",
		     ctx->codec, (double)cost / 1e6, (double)ctx->encode_budget_ns / 1e6,
		     ctx->encode_watch.strikes, LL_ENCODE_STRIKES);
	if (verdict != LL_ENCODE_REFUSE)
		return;

	blog(LOG_WARNING, "[lunalux] refusing the transmission: %s", ctx->refused);
	obs_data_t *settings = obs_output_get_settings(the_output);
	if (settings) {
		obs_data_set_bool(settings, S_SEND, false);
		send_applied = false;
		persist_settings(settings);
		obs_data_release(settings);
	}
	stop_sending();
}

/*
 * OBS-22: the twin held to the frame rate as the picture's codec is — but
 * a twin that cannot keep up stops alone. The uncompressed picture is the
 * programme; the twin is a comparison beside it, and is never the reason
 * the programme stops. The box is unticked so the next start does not do
 * the same again. On the node thread.
 */
static void watch_twin(void)
{
	struct lunalux_output *ctx = the_context;
	if (!ctx)
		return;
	const uint64_t now = os_gettime_ns();
	pthread_mutex_lock(&ctx->frame_lock);
	if (!ctx->twin || now < ctx->twin_next_check_ns) {
		pthread_mutex_unlock(&ctx->frame_lock);
		return;
	}
	ctx->twin_next_check_ns = now + (uint64_t)ENCODE_CHECK_MS * 1000000ULL;
	LlCodecInterval interval;
	if (lunalux_sender_take_interval(ctx->twin, &interval) != LL_OK) {
		pthread_mutex_unlock(&ctx->frame_lock);
		return;
	}
	if (interval.frames) {
		ctx->twin_interval = interval;
		ctx->twin_have_interval = true;
	}
	const uint64_t cost = interval.mean_ns + interval.unpack_mean_ns;
	const enum ll_encode_verdict verdict =
		ll_encode_watch_step(&ctx->twin_watch, interval.frames, cost, ctx->twin_budget_ns);
	pthread_mutex_unlock(&ctx->frame_lock);

	if (verdict == LL_ENCODE_BEHIND)
		blog(LOG_WARNING,
		     "[lunalux] the PyroWave twin is behind: %.2f ms a frame against %.2f ms (%d of %d)",
		     (double)cost / 1e6, (double)ctx->twin_budget_ns / 1e6, ctx->twin_watch.strikes,
		     LL_ENCODE_STRIKES);
	if (verdict != LL_ENCODE_REFUSE)
		return;

	char note[sizeof(ctx->twin_note)];
	snprintf(note, sizeof(note),
		 "Stopped the PyroWave twin: it cannot keep up with this canvas.\n"
		 "Each frame took %.1f ms to encode (%.1f ms of it unpacking), and a frame has "
		 "%.1f ms.\n"
		 "The uncompressed picture goes on.\n"
		 "Lower the resolution or frame rate, then tick Also send PyroWave again.",
		 (double)cost / 1e6, (double)interval.unpack_mean_ns / 1e6,
		 (double)ctx->twin_budget_ns / 1e6);
	blog(LOG_WARNING, "[lunalux] %s", note);
	obs_data_t *settings = obs_output_get_settings(the_output);
	if (settings) {
		obs_data_set_bool(settings, S_TWIN, false);
		persist_settings(settings);
	}
	pthread_mutex_lock(&ctx->twin_lock);
	twin_close_locked(ctx);
	snprintf(ctx->twin_note, sizeof(ctx->twin_note), "%s", note);
	pthread_mutex_unlock(&ctx->twin_lock);
	if (settings) {
		advertise(settings);
		obs_data_release(settings);
	}
	panel_redraw_due = true;
}

#define PANEL_TEXT_BYTES 8192
static void panel_text(char *out, size_t len);
static bool save_output_report(bool reveal, char *path, size_t path_len);
static bool restart_clicked(obs_properties_t *props, obs_property_t *property, void *data);
static void open_settings(void *unused);
static obs_properties_t *output_properties(void *data);
static void apply_settings(obs_data_t *settings);

/*
 * LUNALUX_OBS_TEST_SETTINGS, on OBS's UI thread: merge the file's settings
 * into the output's and apply them the way the settings window does —
 * the window edits the output's own settings object and then calls
 * `apply_settings` with it — then log what the panel would now say, so a
 * script can read the status and the pending line.
 */
static void apply_test_settings(void *param)
{
	obs_data_t *changes = param;
	if (!the_output) {
		obs_data_release(changes);
		return;
	}
	/* OBS-14: `"test_save_report": true` presses Save report…, after the
	 * rest is applied, and is not itself a setting. OBS-17's two the same
	 * way: `"test_restart": true` presses Restart now, before the report;
	 * `"test_open_panel": true` opens the settings window, last. */
	const bool save_report = obs_data_get_bool(changes, TEST_SAVE_REPORT);
	const bool press_restart = obs_data_get_bool(changes, TEST_RESTART);
	const bool open_panel = obs_data_get_bool(changes, TEST_OPEN_PANEL);
	const bool dump_panel = obs_data_get_bool(changes, TEST_DUMP_PANEL);
	char dump_source[256];
	snprintf(dump_source, sizeof(dump_source), "%s",
		 obs_data_get_string(changes, TEST_DUMP_SOURCE));
	obs_data_erase(changes, TEST_DUMP_SOURCE);
	obs_data_erase(changes, TEST_SAVE_REPORT);
	obs_data_erase(changes, TEST_RESTART);
	obs_data_erase(changes, TEST_OPEN_PANEL);
	obs_data_erase(changes, TEST_DUMP_PANEL);
	blog(LOG_WARNING, "[lunalux] TEST: applying settings as the panel would (%s): %s",
	     TEST_SETTINGS_ENV, obs_data_get_json(changes));
	obs_data_t *settings = obs_output_get_settings(the_output);
	obs_data_apply(settings, changes);
	apply_settings(settings);
	obs_data_release(settings);
	obs_data_release(changes);
	if (press_restart) {
		blog(LOG_WARNING, "[lunalux] TEST: pressing Restart now");
		restart_clicked(NULL, NULL, NULL);
	}

	char *panel = bmalloc(PANEL_TEXT_BYTES);
	panel_text(panel, PANEL_TEXT_BYTES);
	blog(LOG_INFO, "[lunalux] TEST: the panel says:\n%s\n[end of panel]", panel);
	bfree(panel);
	if (save_report) {
		char path[1024];
		if (save_output_report(false, path, sizeof(path)))
			blog(LOG_INFO, "[lunalux] TEST: the report is at %s", path);
	}
	if (dump_panel) {
		obs_properties_t *props = output_properties(NULL);
		obs_data_t *now = obs_output_get_settings(the_output);
		char *tree = lunalux_panel_dump(props, now);
		blog(LOG_INFO, "[lunalux] TEST: the panel is drawn as:\n%s[end of panel tree]",
		     tree ? tree : "");
		bfree(tree);
		obs_data_release(now);
		obs_properties_destroy(props);
	}
	obs_source_t *source = dump_source[0] ? obs_get_source_by_name(dump_source) : NULL;
	if (source) {
		obs_properties_t *props = obs_source_properties(source);
		obs_data_t *now = obs_source_get_settings(source);
		char *tree = props ? lunalux_panel_dump(props, now) : NULL;
		blog(LOG_INFO, "[lunalux] TEST: the source '%s' panel is drawn as:\n%s[end of panel tree]",
		     dump_source, tree ? tree : "");
		bfree(tree);
		obs_data_release(now);
		obs_properties_destroy(props);
		obs_source_release(source);
	}
	if (open_panel) {
		blog(LOG_WARNING, "[lunalux] TEST: opening the settings window");
		open_settings(NULL);
	}
}

/*
 * The one way an unattended run can edit a running output's settings. The
 * panel is a private source, which obs-websocket cannot see, and writing
 * `output.json` is read only at launch — so OBS-13's acceptance, which is
 * about what happens when a setting changes *while sending*, had no way in.
 * Off unless the variable is set; the file is read on this thread and
 * applied on OBS's UI thread, where the panel's own edits run.
 */
static void watch_test_settings(void)
{
	static const char *path = NULL;
	static bool looked = false;
	if (!looked) {
		looked = true;
		const char *env = getenv(TEST_SETTINGS_ENV);
		path = env && *env ? env : NULL;
		if (path)
			blog(LOG_WARNING,
			     "[lunalux] TEST: a settings file at %s will be applied as a panel edit "
			     "(%s). Unset it for real use.",
			     path, TEST_SETTINGS_ENV);
	}
	if (!path || !os_file_exists(path))
		return;
	obs_data_t *changes = obs_data_create_from_json_file(path);
	os_unlink(path);
	if (!changes) {
		blog(LOG_WARNING, "[lunalux] TEST: %s is not a JSON object; ignored", path);
		return;
	}
	obs_queue_task(OBS_TASK_UI, apply_test_settings, changes, false);
}

/*
 * Redraw the settings window when what it says has changed under it — a
 * start, a stop, a restart. The panel is drawn when it opens; without this
 * an operator who changed the Picture read the old transmission's status
 * until they closed and reopened it.
 *
 * On this thread, never the one that asked: see `panel_redraw_due`.
 */
static void redraw_panel(void)
{
	if (!panel_redraw_due)
		return;
	panel_redraw_due = false;
	pthread_mutex_lock(&window_lock);
	obs_source_t *window = settings_window ? obs_source_get_ref(settings_window) : NULL;
	pthread_mutex_unlock(&window_lock);
	if (!window)
		return;
	obs_source_update_properties(window);
	obs_source_release(window);
}

static void *node_loop(void *unused)
{
	UNUSED_PARAMETER(unused);
	os_set_thread_name("lunalux-output-node");
	while (!node_thread_stop) {
		pump_node();
		watch_encoder();
		watch_twin();
		redraw_panel();
		watch_test_settings();
		os_sleep_ms(NODE_POLL_MS);
	}
	return NULL;
}

/* ------------------------------------------------------------------ */
/* Properties — the panel behind the Tools menu                        */
/* ------------------------------------------------------------------ */

/*
 * Take the next tab-separated field off a line, NUL-terminating it and
 * leaving *cursor on the one after it. The last field is whatever remains.
 */
static char *next_field(char **cursor)
{
	char *field = *cursor;
	char *tab = strchr(field, '\t');
	if (tab) {
		*tab = '\0';
		*cursor = tab + 1;
	} else {
		*cursor = field + strlen(field);
	}
	return field;
}

/*
 * The same NIC picker the source has (N-02), for the same reason: `en5` on
 * its own does not answer the question the operator is asking, which is
 * which of these is the media network. Editable, because manual paths are
 * first-class here — an operator may type a name or an address the
 * enumeration did not offer.
 */
/*
 * OBS-18: the MTU of the interface the stream will leave by — the one the
 * settings name, or the one this machine's default route leaves by when
 * they name none. 0 when it cannot be told; the engine then has the last
 * word when the transmission starts (it refuses a budget that cannot fit).
 */
static uint32_t media_mtu(obs_data_t *settings)
{
	char scratch[64];
	const char *want = lunalux_normalize_interface(obs_data_get_string(settings, S_INTERFACE),
						       scratch, sizeof(scratch));
	char *listing = lunalux_interface_list();
	if (!listing)
		return 0;
	uint32_t mtu = 0;
	char *cursor = listing;
	while (*cursor) {
		char *line = cursor;
		char *newline = strchr(cursor, '\n');
		if (newline) {
			*newline = '\0';
			cursor = newline + 1;
		} else {
			cursor = line + strlen(line);
		}
		char *fields = line;
		const char *name = next_field(&fields);
		const char *usable = next_field(&fields);
		const char *addresses = next_field(&fields);
		const char *mtu_text = next_field(&fields);
		if (!*name || !mtu_text || !*mtu_text)
			continue;
		const bool chosen = want ? (strcmp(name, want) == 0 ||
					    (addresses && strstr(addresses, want) != NULL))
					 : (usable[0] == '1' &&
					    lunalux_interface_has_default_route(name) == 1);
		if (chosen) {
			mtu = (uint32_t)strtoul(mtu_text, NULL, 10);
			break;
		}
	}
	lunalux_string_free(listing);
	return mtu;
}

/* Large packets need an MTU that carries the datagram; unknown is allowed
 * (the engine decides at start). */
static bool mtu_allows_large_packets(uint32_t mtu)
{
	return mtu == 0 || mtu >= LARGE_PACKET_BUDGET + PACKET_OVERHEAD;
}

/* The Large packets box is greyed, with the reason beside it, when the
 * media interface is at 1500. Redrawn when the interface changes. */
static void large_packets_availability(obs_properties_t *props, obs_data_t *settings)
{
	const uint32_t mtu = media_mtu(settings);
	const bool allowed = mtu_allows_large_packets(mtu);
	obs_property_set_enabled(obs_properties_get(props, S_LARGE_PACKETS), allowed);
	obs_property_t *why = obs_properties_get(props, "large_packets_why");
	obs_property_set_visible(why, !allowed);
	if (!allowed) {
		char text[320];
		snprintf(text, sizeof(text), obs_module_text("Output.LargePackets.Mtu"), mtu);
		obs_property_set_description(why, text);
	}
}

static bool interface_modified(obs_properties_t *props, obs_property_t *property,
			       obs_data_t *settings)
{
	UNUSED_PARAMETER(property);
	large_packets_availability(props, settings);
	return true;
}

static void fill_interfaces(obs_property_t *list)
{
	obs_property_list_add_string(list, obs_module_text("Interface.Default"), "");

	char *listing = lunalux_interface_list();
	if (!listing) {
		blog(LOG_WARNING, "[lunalux] could not list interfaces: %s", lunalux_last_error());
		return;
	}
	char *cursor = listing;
	while (*cursor) {
		char *line = cursor;
		char *newline = strchr(cursor, '\n');
		if (newline) {
			*newline = '\0';
			cursor = newline + 1;
		} else {
			cursor = line + strlen(line);
		}
		if (!*line)
			continue;

		char *fields = line;
		const char *name = next_field(&fields);
		const char *usable = next_field(&fields);
		(void)next_field(&fields); /* addresses */
		(void)next_field(&fields); /* MTU */
		(void)next_field(&fields); /* link state */
		const char *note = fields;
		if (!*name)
			continue;

		char label[512];
		snprintf(label, sizeof(label), "%s — %s%s", name, note,
			 usable[0] == '1' ? "" : "  (not usable)");
		obs_property_list_add_string(list, label, name);
	}
	lunalux_string_free(listing);
}

/* The running transmission's whole description, or NULL: a copy, taken
 * under the lock every write of it holds. */
static char *sdp_copy(void)
{
	pthread_mutex_lock(&advert.lock);
	char *copy = (the_context && the_context->sdp) ? bstrdup(the_context->sdp) : NULL;
	pthread_mutex_unlock(&advert.lock);
	return copy;
}

static bool is_sending(void)
{
	pthread_mutex_lock(&advert.lock);
	const bool sending = advert.sending;
	pthread_mutex_unlock(&advert.lock);
	return sending;
}

/* Whether this output is on NMOS, in a few words for the Where line; the
 * whole sentence is in Details. */
static void nmos_brief(char *out, size_t len)
{
	int32_t attached = 0;
	char *presence = lunalux_node() ? lunalux_node_presence(lunalux_node(), &attached) : NULL;
	ll_presence_brief(presence, attached != 0, out, len);
	lunalux_string_free(presence);
}

/* How long a reason may be on the Status line before it is cut to its
 * first line (`ll_brief`). */
#define BRIEF_CHARS 160

/* What a transmission is, for the What line. */
struct what {
	uint32_t width, height, fps_num, fps_den;
	/* OBS-17: false for the sound alone. */
	bool video;
	/* NULL or "" for uncompressed. */
	const char *codec;
	double bpp;
	/* OBS-18: large packets are on the wire. */
	bool large_packets;
	/* OBS-22: the PyroWave twin's rate when it is beside the picture, 0
	 * when it is not; and its box ticked with no twin sending. */
	double twin_bpp;
	bool twin_missing;
	bool audio;
	/* The mix's channels, and how it is carved onto the wire. */
	long mix;
	bool embed, every_pair;
	bool silent;
};

static void what_line(const struct what *w, char *out, size_t len)
{
	char rate[16];
	ll_rate_text(w->fps_num, w->fps_den, rate, sizeof(rate));
	char picture[128];
	if (w->codec && w->codec[0])
		snprintf(picture, sizeof(picture), "%s at %.1f bpp (ST 2110-22)", w->codec, w->bpp);
	else
		snprintf(picture, sizeof(picture), "uncompressed (ST 2110-20)");
	if (w->large_packets) {
		const size_t used = strlen(picture);
		snprintf(picture + used, sizeof(picture) - used, ", large packets");
	}
	if (w->twin_bpp > 0.0 || w->twin_missing) {
		const size_t used = strlen(picture);
		if (w->twin_missing)
			snprintf(picture + used, sizeof(picture) - used, " + PyroWave twin NOT SENDING");
		else
			snprintf(picture + used, sizeof(picture) - used, " + PyroWave at %.1f bpp",
				 w->twin_bpp);
	}
	char sound[128];
	if (!w->audio)
		snprintf(sound, sizeof(sound), "no audio");
	else if (w->embed && w->every_pair)
		snprintf(sound, sizeof(sound), "audio %ld ch on every pair of %d (SDI embed)", w->mix,
			 EMBED_CHANNELS);
	else if (w->embed)
		snprintf(sound, sizeof(sound), "audio %ld ch in %d (SDI embed)", w->mix,
			 EMBED_CHANNELS);
	else
		snprintf(sound, sizeof(sound), "audio %ld ch", w->mix);
	/* The two things on this line worth a warning: a converter will
	 * refuse the rate, and there is no sound in the sound. */
	const bool refused_rate = !(w->codec && w->codec[0]) &&
				  converter_refuses_rate(w->fps_num, w->fps_den);
	if (!w->video) {
		snprintf(out, len, "no picture · %s%s", sound,
			 w->audio && w->silent ? " — SILENT" : "");
		return;
	}
	snprintf(out, len, "%" PRIu32 "×%" PRIu32 " @ %s%s · %s · %s%s", w->width, w->height, rate,
		 refused_rate ? " (a converter refuses 30)" : "", picture, sound,
		 w->audio && w->silent ? " — SILENT" : "");
}

/* OBS-17: the Output interface line — which NIC the stream leaves by, and
 * the name a controller routes it by. Where it goes is the Stream
 * destination group's, field by field. */
static void where_line(const char *name, const struct ll_carriage *c, char *out, size_t len)
{
	char nmos[224];
	nmos_brief(nmos, sizeof(nmos));
	snprintf(out, len, "%s · \"%s\" %s",
		 c->interface[0] ? c->interface : "the system's choice of interface", name, nmos);
}

/*
 * The Status group (OBS-14's four lines; OBS-17's labels, note and
 * versions). Is it sending, and since when; its format; its interface and
 * NMOS name; what is waiting for a restart (OBS-13) — shown only when
 * something is; and the versions. Stopped, format and interface say what
 * the next start would send.
 */
static void output_top(struct ll_panel_top *top)
{
	memset(top, 0, sizeof(*top));
	top->fourth_label = LL_LABEL_PENDING;
	snprintf(top->fourth, sizeof(top->fourth), "nothing.");
	top->fourth_hidden = true;
	lunalux_panel_versions(top);
	struct lunalux_output *ctx = the_context;
	obs_data_t *settings = the_output ? obs_output_get_settings(the_output) : NULL;
	if (!ctx || !settings) {
		snprintf(top->state, sizeof(top->state),
			 "The LunaLux output did not start. See the OBS log.");
		snprintf(top->what, sizeof(top->what), "—");
		snprintf(top->where, sizeof(top->where), "—");
		obs_data_release(settings);
		return;
	}
	char scratch[160];
	const char *name = label_of(settings, scratch, sizeof(scratch));
	struct ll_carriage wanted;
	carriage_of(settings, &wanted);
	pthread_mutex_lock(&advert.lock);
	const bool sending = advert.sending;
	const struct ll_carriage running = advert.carriage;
	pthread_mutex_unlock(&advert.lock);

	char clock[16];
	ll_clock_text(ctx->since, clock, sizeof(clock));
	if (sending) {
		top->ok = true;
		snprintf(top->state, sizeof(top->state), "Sending since %s.%s", clock,
			 ctx->started_by_controller ? " Started by a controller." : "");
		snprintf(top->note, sizeof(top->note), "%s", ctx->last_restart);
		const struct what w = {
			.width = ctx->info.width,
			.height = ctx->info.height,
			.fps_num = ctx->info.fps_num,
			.fps_den = ctx->info.fps_den,
			.video = ctx->video_on,
			.codec = ctx->codec,
			.bpp = ctx->bpp,
			.large_packets = ctx->payload_budget != 0,
			.twin_bpp = running.twin ? running.twin_bpp : 0.0,
			.twin_missing = !running.twin && wanted.twin && ctx->video_on && !ctx->codec[0],
			.audio = ctx->audio_channels != 0,
			.mix = ctx->source_channels,
			.embed = ctx->audio_channels && ctx->source_channels != ctx->audio_channels,
			.every_pair = ctx->replicate,
			.silent = ctx->audio_silence_reported,
		};
		what_line(&w, top->what, sizeof(top->what));
		where_line(name, &running, top->where, sizeof(top->where));
		char line[480] = "";
		ll_pending_line(&running, &wanted, line, sizeof(line));
		/* The line reads "Pending — …" in text; the panel puts its label
		 * beside the rest. */
		static const char prefix[] = "Pending — ";
		if (line[0]) {
			snprintf(top->fourth, sizeof(top->fourth), "%s",
				 strncmp(line, prefix, sizeof(prefix) - 1) == 0
					 ? line + sizeof(prefix) - 1
					 : line);
			top->fourth_hidden = false;
		}
	} else {
		top->ok = false;
		/* A reason, when there is one: its first line here, the whole of
		 * it in Details. */
		if (ctx->status[0] && strcmp(ctx->status, "Not sending.") != 0) {
			char reason[400];
			ll_brief(ctx->status, BRIEF_CHARS, reason, sizeof(reason));
			snprintf(top->state, sizeof(top->state), "Not sending. %s", reason);
		} else if (ctx->since) {
			snprintf(top->state, sizeof(top->state), "Not sending since %s.", clock);
		} else {
			snprintf(top->state, sizeof(top->state), "Not sending.");
		}
		struct obs_video_info ovi = {0};
		obs_get_video_info(&ovi);
		const struct what w = {
			.width = ovi.output_width,
			.height = ovi.output_height,
			.fps_num = ovi.fps_num,
			.fps_den = ovi.fps_den,
			.video = wanted.video,
			.codec = wanted.codec,
			.bpp = wanted.bpp,
			.twin_bpp = wanted.twin ? wanted.twin_bpp : 0.0,
			.audio = wanted.audio,
			.mix = wanted.mix,
			.embed = embedding(settings),
			.every_pair = replicating(settings),
		};
		what_line(&w, top->what, sizeof(top->what));
		where_line(name, &wanted, top->where, sizeof(top->where));
	}
	obs_data_release(settings);
}

/*
 * OBS-22: the twin's paragraph in Details — "" when nothing was asked of it.
 * Read under `frame_lock`, which the twin is freed under.
 */
static void twin_details(struct lunalux_output *ctx, char *out, size_t len)
{
	out[0] = '\0';
	pthread_mutex_lock(&ctx->frame_lock);
	LlSenderStats stats = {0};
	const bool running = ctx->twin && lunalux_sender_stats(ctx->twin, &stats) == LL_OK;
	if (running) {
		const uint64_t now = os_gettime_ns();
		const double seconds = now > ctx->twin_started_ns
					       ? (double)(now - ctx->twin_started_ns) / 1e9
					       : 0.0;
		char second[160] = {0};
		if (ctx->twin_have_interval)
			snprintf(second, sizeof(second), "\nLast second: %.2f ms a frame, of %.2f ms.",
				 (double)(ctx->twin_interval.mean_ns +
					  ctx->twin_interval.unpack_mean_ns) / 1e6,
				 (double)ctx->twin_budget_ns / 1e6);
		char host[128];
		short_host(host, sizeof(host));
		char label[224];
		obs_data_t *settings = obs_output_get_settings(ctx->output);
		ll_twin_label(settings ? obs_data_get_string(settings, S_LABEL) : "", host, label,
			      sizeof(label));
		obs_data_release(settings);
		snprintf(out, len,
			 "\n\nPyroWave twin: %.1f bpp to %s, as \"%s\".\n"
			 "The same frames as the picture, compressed.\n"
			 "Frames %" PRIu64 " sent of %" PRIu64 " from OBS, dropped for want of a "
			 "buffer %" PRIu64 ", slots skipped %" PRIu64 ".\n"
			 "Encode %.2f ms a frame (worst %.2f), unpack %.2f ms, copy %.2f ms.%s\n"
			 "On the wire: %.1f Mbit/s. Packets %" PRIu64 ", late %" PRIu64 ".",
			 ctx->twin_bpp, ctx->twin_destination, label, stats.frames_sent,
			 ctx->twin_frames_in, ctx->twin_frames_no_buffer, stats.slots_skipped,
			 (double)stats.encode_mean_ns / 1e6, (double)stats.encode_worst_ns / 1e6,
			 (double)stats.unpack_mean_ns / 1e6,
			 ctx->twin_frames_in
				 ? (double)ctx->twin_copy_ns / (double)ctx->twin_frames_in / 1e6
				 : 0.0,
			 second,
			 seconds > 0.0 ? (double)stats.payload_bytes * 8.0 / seconds / 1e6 : 0.0,
			 stats.packets_sent, stats.packets_late);
	} else if (ctx->twin_note[0]) {
		snprintf(out, len, "\n\n%s", ctx->twin_note);
	}
	pthread_mutex_unlock(&ctx->frame_lock);
}

/* The NMOS sentence, whole, for Details. */
static void nmos_sentence(char *out, size_t len)
{
	char *presence = lunalux_node() ? lunalux_node_presence(lunalux_node(), NULL) : NULL;
	snprintf(out, len, "%s",
		 presence ? presence
			  : "NMOS: not available.\nThe LunaLux node client did not start; see the "
			    "OBS log.\nThe destination above works either way.");
	lunalux_string_free(presence);
}

/*
 * Everything the panel says below its four lines, behind Details: the
 * transmission in full, the counters, the codec's cost, the sound's
 * buffering and clock, and the NMOS sentence. The words every brief added,
 * kept, and moved off the top.
 */
static void details_text(char *out, size_t len)
{
	struct lunalux_output *ctx = the_context;
	char nmos[512];
	nmos_sentence(nmos, sizeof(nmos));
	if (!ctx) {
		snprintf(out, len, "%s", nmos);
		return;
	}
	/* Read under the lock the sender is freed under: a controller or the
	 * encoder watch can stop the output while the panel is being built. */
	LlSenderStats stats = {0};
	pthread_mutex_lock(&ctx->frame_lock);
	const bool running = ctx->sender && lunalux_sender_stats(ctx->sender, &stats) == LL_OK;
	pthread_mutex_unlock(&ctx->frame_lock);
	if (!running) {
		if (ctx->status[0] && strcmp(ctx->status, "Not sending.") != 0)
			snprintf(out, len, "%s\n\n%s", ctx->status, nmos);
		else
			snprintf(out, len, "%s", nmos);
		return;
	}
	/* OBS-06: whether there is any sound in it — the first question at a
	 * silent monitor, and one the counters above cannot answer. */
	char level[256] = {0};
	if (ctx->audio_channels && ctx->audio_silence_reported)
		snprintf(level, sizeof(level),
			 "\nProgramme audio: SILENT.\n"
			 "OBS is sending digital silence — nothing in this scene is making "
			 "sound, or every source is muted.\nCheck the Audio Mixer.");
	else if (ctx->audio_channels && ctx->audio_peak > 0.0f)
		snprintf(level, sizeof(level), "\nProgramme audio: peak %.1f dBFS since this started.",
			 peak_dbfs(ctx->audio_peak));
	else if (ctx->audio_channels)
		snprintf(level, sizeof(level),
			 "\nProgramme audio: no sound yet since this started.");

	/* OBS-07: the audio clock, stated so an operator can see the
	 * correction working rather than take it on trust. */
	char clock[512] = {0};
	struct lunalux_drift_report drift;
	if (ctx->audio_channels && drift_report_of(ctx, &drift)) {
		if (!drift.running)
			snprintf(clock, sizeof(clock), "\nAudio clock: starting.");
		else if (!drift.measured)
			snprintf(clock, sizeof(clock),
				 "\nAudio clock: measuring OBS against the media clock."
				 "\nThe first figure takes about %d s.",
				 LUNALUX_DRIFT_SETTLE_SECONDS + LUNALUX_DRIFT_MEASURE_SECONDS + 1);
		else
			snprintf(clock, sizeof(clock),
				 "\nAudio clock: OBS runs %+.1f ppm against the media clock."
				 "\nThe resampler corrects %+.1f ppm (last %.0f s)."
				 "\nLow-water %.1f ms. Gaps %" PRIu64 ", lost %" PRIu64
				 ", events set aside %" PRIu64 ".%s",
				 drift.drift_ppm, drift.correction_ppm, drift.window_seconds,
				 drift.level_ms, drift.gaps, drift.lost_frames, drift.events,
				 drift.test_ppm != 0.0 ? "\nTEST OFFSET IN FORCE." : "");
	}

	char sound[1024] = {0};
	if (ctx->audio_channels && ctx->info.audio_sample_rate)
		snprintf(sound, sizeof(sound),
			 "\n\nAudio sample frames %" PRIu64 ", dropped %" PRIu64
			 ", silence %" PRIu64 ", clipped samples %" PRIu64 ".\n"
			 "Buffered %.1f ms (peak %.1f ms) — that is how far this machine's "
			 "sound is behind its picture.%s%s",
			 stats.audio_frames_pushed, stats.audio_frames_dropped,
			 stats.audio_frames_silence, stats.audio_samples_clipped,
			 (double)stats.audio_buffer_frames * 1000.0 /
				 (double)ctx->info.audio_sample_rate,
			 (double)stats.audio_buffer_peak_frames * 1000.0 /
				 (double)ctx->info.audio_sample_rate,
			 clock, level);

	/* OBS-10: what compression is costing, beside what it saves. The
	 * last second's figure is the one the refusal judges; the run's mean
	 * and worst are for comparing machines. */
	char encode[768] = {0};
	if (stats.compressed) {
		char now[160] = {0};
		char frames[224] = {0};
		pthread_mutex_lock(&ctx->frame_lock);
		if (ctx->have_interval)
			snprintf(now, sizeof(now),
				 "\nLast second: %.2f ms a frame (unpack %.2f), of %.2f ms.",
				 (double)(ctx->last_interval.mean_ns +
					  ctx->last_interval.unpack_mean_ns) / 1e6,
				 (double)ctx->last_interval.unpack_mean_ns / 1e6,
				 (double)ctx->encode_budget_ns / 1e6);
		/* OBS-11: how OBS's pixels reach the codec, and what that costs
		 * on OBS's own video thread. */
		if (ctx->planar_from != VIDEO_FORMAT_NONE)
			snprintf(frames, sizeof(frames),
				 "\nFrames: 4:4:4 (%s from OBS), written straight into the "
				 "codec's %s: %.2f ms a frame.",
				 get_video_format_name(ctx->planar_from),
				 ctx->info.surface_path ? "surfaces" : "planes",
				 ctx->last_pixel_ms);
		else
			snprintf(frames, sizeof(frames),
				 "\nFrames: 4:2:2 pixel groups, packed from OBS's I210: %.2f ms "
				 "a frame.",
				 ctx->last_pixel_ms);
		pthread_mutex_unlock(&ctx->frame_lock);
		snprintf(encode, sizeof(encode),
			 "\n\nEncode: %.2f ms a frame (worst %.2f), unpack %.2f ms.%s%s\n"
			 "On the wire: %.1f Mbit/s. Frames the codec refused: %" PRIu64 ".\n"
			 "Frame slots skipped: %" PRIu64 " — a frame that took longer than its "
			 "slot.",
			 (double)stats.encode_mean_ns / 1e6, (double)stats.encode_worst_ns / 1e6,
			 (double)stats.unpack_mean_ns / 1e6, now, frames,
			 megabits_per_second(ctx, &stats), stats.frames_dropped_encode,
			 stats.slots_skipped);
	}

	/* OBS-15: whether the sender's thread actually got a real-time
	 * reservation inside this OBS process — logged once at start
	 * already; shown here too, since Details is where an operator looks
	 * to explain a symptom rather than take the log's word for it. */
	char reservation[224] = {0};
	if (ctx->info.realtime.granted)
		snprintf(reservation, sizeof(reservation),
			 "\n\nReal-time reservation: granted (%u \xc2\xb5s reserved per %u \xc2\xb5s "
			 "period, constraint %u \xc2\xb5s).",
			 ctx->info.realtime.computation_us, ctx->info.realtime.period_us,
			 ctx->info.realtime.constraint_us);
	else
		snprintf(reservation, sizeof(reservation),
			 "\n\nReal-time reservation: NOT granted. A busy Mac can starve the "
			 "sender's thread. See the OBS log at start for what to try.");

	/* OBS-19: how long the picture waits for its sound, and why. */
	char lipsync[384] = {0};
	pthread_mutex_lock(&ctx->frame_lock);
	if (ctx->sender && ctx->hold_on && ctx->lipsync.settled) {
		const double period_ms = (double)ctx->lipsync.period_ns / 1e6;
		/* OBS-21: what the whole frames left over. At Low the gap sits
		 * near half a frame, so one start waits 0 frames and the next 1;
		 * this line is what shows the sound still near its picture. */
		const double left_ms = ll_lipsync_left_ns(&ctx->lipsync) / 1e6;
		char left[64];
		if (fabs(left_ms) < 0.5)
			snprintf(left, sizeof(left), "with its picture");
		else
			snprintf(left, sizeof(left), "%.0f ms %s", fabs(left_ms),
				 left_ms > 0.0 ? "late" : "early");
		snprintf(lipsync, sizeof(lipsync),
			 "\n\nLip-sync: the picture waits %u frame%s (%.0f ms) for its sound.\n"
			 "OBS's sound leaves %.0f ms after OBS made it.\n"
			 "Its picture would leave after %.0f ms.\n"
			 "The wait is whole frames, so the sound leaves %s.",
			 ctx->lipsync.hold, ctx->lipsync.hold == 1 ? "" : "s",
			 ctx->lipsync.hold * period_ms, ctx->lipsync.sound_ns / 1e6,
			 (ctx->lipsync.picture_in_ns + ctx->lipsync.sender_wait_ns) / 1e6, left);
	} else if (ctx->sender && ctx->hold_on) {
		snprintf(lipsync, sizeof(lipsync),
			 "\n\nLip-sync: measuring how long the picture must wait for its sound.");
	} else if (ctx->sender && ctx->video_on && ctx->audio_channels) {
		snprintf(lipsync, sizeof(lipsync),
			 "\n\nLip-sync: the picture does not wait for its sound (%s=0).",
			 LIPSYNC_HOLD_ENV);
	}
	pthread_mutex_unlock(&ctx->frame_lock);

	/* OBS-20: which take, and what the live one passed over. */
	char take[256] = {0};
	if (ctx->video_on && ctx->take == LL_TAKE_LIVE)
		snprintf(take, sizeof(take),
			 "\n\nTake: lowest latency. Frames passed over for a newer one: %" PRIu64 ".",
			 stats.frames_superseded);
	else if (ctx->video_on)
		snprintf(take, sizeof(take), "\n\nTake: smoothest — every frame, in order.");
	/* LAT-02: where a frame's time goes on this machine, when the latency
	 * pattern is on the canvas. */
	char latency[2048];
	latency_text(ctx, &stats, latency, sizeof(latency));

	/* OBS-22: the twin, beside the picture — what it is, where it goes,
	 * and what it is costing; or why it is not sending. */
	char twin[1024] = {0};
	twin_details(ctx, twin, sizeof(twin));

	snprintf(out, len,
		 "%s\n\n"
		 "Frames sent %" PRIu64 ", dropped for want of a buffer %" PRIu64 ".\n"
		 "Packets %" PRIu64 ", late %" PRIu64 " (worst %" PRIu64 " ns), refused by the "
		 "kernel %" PRIu64 ".%s%s%s%s%s%s\n\n%s\n\n%s",
		 ctx->status, stats.frames_sent, ctx->frames_no_buffer, stats.packets_sent,
		 stats.packets_late, stats.late_ns_max, stats.drops_send_blocked, twin, take, encode,
		 sound, lipsync, reservation, latency, nmos);
}

/* The whole panel as text: the four lines, then Details. What the test
 * hook logs and a report carries. */
static void panel_text(char *out, size_t len)
{
	struct ll_panel_top top;
	output_top(&top);
	char *details = bmalloc(PANEL_TEXT_BYTES);
	details_text(details, PANEL_TEXT_BYTES);
	ll_panel_text(&top, details, out, len);
	bfree(details);
}

/* `Save report…`: the panel, the description on the wire, the versions
 * and the log, in a file beside the settings. */
static bool save_output_report(bool reveal, char *path, size_t path_len)
{
	char *panel = bmalloc(PANEL_TEXT_BYTES);
	panel_text(panel, PANEL_TEXT_BYTES);
	char *sdp = sdp_copy();
	const bool saved = lunalux_report_save("output", obs_module_text("Output.Name"), panel, sdp,
					       reveal, path, path_len);
	bfree(sdp);
	bfree(panel);
	return saved;
}

/* The codecs in `listing` that can encode, as picker entries: the codec
 * id is the value, "<id> — <what it is>" the label. */
static void fill_codecs(obs_property_t *list, char *listing)
{
	if (!listing)
		return;
	char *cursor = listing;
	while (cursor && *cursor) {
		char *line = cursor;
		char *end = strchr(cursor, '\n');
		if (end) {
			*end = '\0';
			cursor = end + 1;
		} else {
			cursor = NULL;
		}
		char *kind = next_field(&line);
		char *id = next_field(&line);
		next_field(&line); /* subtype */
		char *encodes = next_field(&line);
		next_field(&line); /* decodes */
		char *note = line;
		if (!kind || strcmp(kind, "codec") != 0 || !id || !encodes || strcmp(encodes, "1") != 0)
			continue;
		char label[256];
		snprintf(label, sizeof(label), "%s — %s (ST 2110-22)", id, note ? note : "");
		obs_property_list_add_string(list, label, id);
	}
}

/* Whether the canvas is already the 4:4:4 a codec is handed, so libobs has
 * nothing to convert (OBS-11) and the I444 note has nothing to say. */
static bool canvas_is_planar_444(void)
{
	struct obs_video_info ovi;
	if (!obs_get_video_info(&ovi))
		return false;
	return planar_format_for(ovi.output_format) == ovi.output_format;
}

/*
 * OBS-22: Also send PyroWave's rate only while it is ticked, and the line
 * under it — why there is no twin to send (PyroWave not installed, or the
 * picture PyroWave already), or why the twin stopped.
 */
static void twin_availability(obs_properties_t *props, obs_data_t *settings)
{
	const bool ticked = obs_data_get_bool(settings, S_TWIN);
	char *listing = lunalux_codec_list(ll_codec_dir());
	const bool installed = ll_codec_can_encode(listing, LL_TWIN_CODEC);
	lunalux_string_free(listing);
	obs_property_set_enabled(obs_properties_get(props, S_TWIN), installed || ticked);
	obs_property_set_visible(obs_properties_get(props, S_TWIN_BPP), ticked);
	const char *why = NULL;
	if (!installed)
		why = obs_module_text("Output.Twin.NotInstalled");
	else if (ticked && codec_of(settings))
		why = obs_module_text("Output.Twin.NotRaw");
	else if (ticked && the_context && the_context->twin_note[0])
		why = the_context->twin_note;
	obs_property_t *line = obs_properties_get(props, "twin_why");
	obs_property_set_visible(line, why != NULL);
	if (why)
		obs_property_set_description(line, why);
}

static bool twin_modified(obs_properties_t *props, obs_property_t *property, obs_data_t *settings)
{
	UNUSED_PARAMETER(property);
	twin_availability(props, settings);
	return true;
}

/* Show the rate only for a compressed choice, and mark a chosen codec this
 * machine does not have. */
static bool codec_modified(obs_properties_t *props, obs_property_t *property,
			   obs_data_t *settings)
{
	twin_availability(props, settings);
	const char *chosen = codec_of(settings);
	obs_property_set_visible(obs_properties_get(props, S_BPP), chosen != NULL);
	/* OBS-14's line beside Picture, always shown with a codec since OBS-17
	 * (bench 2026-09-27: a rule the operator cannot see reads as a bug) —
	 * the advice when the canvas is not I444, the tick when it is. */
	const bool planar = canvas_is_planar_444();
	obs_property_set_visible(obs_properties_get(props, "picture_note"),
				 chosen != NULL && !planar);
	obs_property_set_visible(obs_properties_get(props, "picture_ok"), chosen != NULL && planar);
	if (!chosen)
		return true;
	char *listing = lunalux_codec_list(ll_codec_dir());
	const bool have = ll_codec_can_encode(listing, chosen);
	lunalux_string_free(listing);
	if (!have) {
		bool listed = false;
		for (size_t i = 0; i < obs_property_list_item_count(property); i++)
			if (strcmp(obs_property_list_item_string(property, i), chosen) == 0)
				listed = true;
		if (!listed) {
			char label[160];
			snprintf(label, sizeof(label), "%s — not installed on this machine",
				 chosen);
			obs_property_list_add_string(property, label, chosen);
		}
	}
	return true;
}

/* Whether Debug was open at the last look (`lunalux_panel_add_debug`). */
static bool details_were_open = false;

/* Details was just opened: redraw from the node thread, so the figures are
 * now rather than as of when the window opened (`panel_redraw_due` says
 * why not from here). */
static void details_opened(void *unused)
{
	UNUSED_PARAMETER(unused);
	panel_redraw_due = true;
}

/*
 * Start and Stop, at the top of the panel and global (OBS-17: "the start
 * and stop are global and should be outside of that at the top"). The
 * output sends whichever essences Send video and Send audio say. Start
 * sets the saved Send state and starts; Stop clears it and stops — a
 * transmission a controller started as well, because a person here asked
 * (decision 4). The saved state is what a relaunch resumes; the box it
 * used to be is gone from the panel. The Tools-menu entries stay.
 */
static bool start_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	if (!the_output)
		return false;
	obs_data_t *settings = obs_output_get_settings(the_output);
	obs_data_set_bool(settings, S_SEND, true);
	apply_settings(settings);
	obs_data_release(settings);
	return true;
}

/* N-29: the first free group of the site's pool, as this machine's engine
 * offers it, into the destination box — for the next start. */
static bool suggest_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	if (!the_output)
		return false;
	obs_data_t *settings = obs_output_get_settings(the_output);
	char scratch[128];
	char group[128] = {0};
	const int code =
		lunalux_group_suggest(label_of(settings, scratch, sizeof(scratch)), group, sizeof(group));
	if (the_context) {
		the_context->group_refused = false;
		snprintf(the_context->group_note, sizeof(the_context->group_note), "%s",
			 code == LL_OK ? "" : group);
	}
	if (code == LL_OK) {
		obs_data_set_string(settings, S_DESTINATION, group);
		apply_settings(settings);
	}
	obs_data_release(settings);
	return true;
}

/* N-29: the operator read who has the group and means it: start on it. */
static bool anyway_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	if (!the_output)
		return false;
	obs_data_t *settings = obs_output_get_settings(the_output);
	obs_data_set_string(settings, S_GROUP_ANYWAY, obs_data_get_string(settings, S_DESTINATION));
	obs_data_set_bool(settings, S_SEND, true);
	apply_settings(settings);
	obs_data_release(settings);
	return true;
}

static bool stop_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	if (!the_output)
		return false;
	obs_data_t *settings = obs_output_get_settings(the_output);
	obs_data_set_bool(settings, S_SEND, false);
	apply_settings(settings);
	obs_data_release(settings);
	/* `apply_settings` stops only on a change to Send, and a controller's
	 * transmission runs with it already unticked. */
	stop_sending();
	return true;
}

static bool save_report_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	save_output_report(true, NULL, 0);
	return false;
}

/* OBS-17: the button under the Pending line — the stop-and-start it asks
 * for, in one click, taking everything pending with it. */
static bool restart_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	restart_sending("to send what was pending", "Restarted to send what was pending.");
	return true;
}

static obs_properties_t *output_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();

	/*
	 * OBS-17, the owner's layout (bench 2026-09-27): Start and Stop at the
	 * top, outside any group; then Status — everything read, nothing
	 * edited, all above the fold; then the groups of like controls OBS's
	 * own panels draw as lighter rectangles: Video, Audio, Stream
	 * destination; and Debug, collapsed.
	 */
	const bool sending = is_sending();
	obs_property_t *start = obs_properties_add_button2(props, "start",
							   obs_module_text("Output.Start"),
							   start_clicked, NULL);
	obs_property_set_long_description(start, obs_module_text("Output.Start.Hint"));
	obs_property_set_enabled(start, !sending);
	obs_property_t *stop = obs_properties_add_button2(props, "stop",
							  obs_module_text("Output.Stop"),
							  stop_clicked, NULL);
	obs_property_set_long_description(stop, obs_module_text("Output.Stop.Hint"));
	obs_property_set_enabled(stop, sending);

	struct ll_panel_top top;
	output_top(&top);
	lunalux_panel_add_status(props, &top, sending ? restart_clicked : NULL, NULL);

	obs_properties_t *video_group =
		lunalux_panel_add_group(props, "video_group", obs_module_text("Group.Video"));
	obs_properties_t *audio_group =
		lunalux_panel_add_group(props, "audio_group", obs_module_text("Group.Audio"));
	obs_properties_t *where_group = lunalux_panel_add_group(
		props, "destination_group", obs_module_text("Group.Destination"));

	obs_property_t *destination = obs_properties_add_text(
		where_group, S_DESTINATION, obs_module_text("Output.Destination"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(destination, obs_module_text("Output.Destination.Hint"));
	/* N-29 (ADR 0037): "on what group am I sending" — the engine offers a
	 * free one, and says who has a typed one at the next start. */
	obs_property_t *suggest = obs_properties_add_button2(
		where_group, "suggest_group", obs_module_text("Output.Suggest"), suggest_clicked, NULL);
	obs_property_set_long_description(suggest, obs_module_text("Output.Suggest.Hint"));
	{
		const bool noted = the_context && the_context->group_note[0];
		obs_property_t *note = obs_properties_add_text(
			where_group, "group_note", noted ? the_context->group_note : "", OBS_TEXT_INFO);
		obs_property_text_set_info_type(note, OBS_TEXT_INFO_WARNING);
		obs_property_set_visible(note, noted);
		obs_property_t *anyway = obs_properties_add_button2(where_group, "group_anyway_button",
								    obs_module_text("Output.UseAnyway"),
								    anyway_clicked, NULL);
		obs_property_set_long_description(anyway, obs_module_text("Output.UseAnyway.Hint"));
		obs_property_set_visible(anyway, noted && the_context->group_refused);
	}

	/*
	 * OBS-10: what the picture leaves as. Uncompressed first — it is what
	 * every receiver on a plant takes — then every codec in the codec
	 * directory that can encode. A codec the settings name but this
	 * machine does not have is still listed, marked, so a setting is never
	 * silently lost and the reason a start fails is on the panel.
	 */
	obs_property_t *video =
		obs_properties_add_bool(video_group, S_VIDEO, obs_module_text("Output.Video"));
	obs_property_set_long_description(video, obs_module_text("Output.Video.Hint"));
	obs_property_t *codec = obs_properties_add_list(video_group, S_CODEC,
							obs_module_text("Output.Codec"),
							OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(codec, obs_module_text("Output.Codec.Raw"), CODEC_RAW);
	char *listing = lunalux_codec_list(ll_codec_dir());
	fill_codecs(codec, listing);
	lunalux_string_free(listing);
	obs_property_set_long_description(codec, obs_module_text("Output.Codec.Hint"));
	obs_property_set_modified_callback(codec, codec_modified);
	obs_property_t *advice = obs_properties_add_text(
		video_group, "picture_note", obs_module_text("Output.Codec.I444"), OBS_TEXT_INFO);
	obs_property_text_set_info_type(advice, OBS_TEXT_INFO_WARNING);
	obs_properties_add_text(video_group, "picture_ok", obs_module_text("Output.Codec.I444.Ok"),
				OBS_TEXT_INFO);

	obs_property_t *bpp = obs_properties_add_float_slider(
		video_group, S_BPP, obs_module_text("Output.Bpp"), 0.5, 12.0, 0.1);
	obs_property_set_long_description(bpp, obs_module_text("Output.Bpp.Hint"));

	/* OBS-22: the PyroWave twin, beside the codec setting — a second
	 * sender of the same canvas, for a difference tile's A and B. */
	obs_property_t *twin = obs_properties_add_bool(video_group, S_TWIN,
						       obs_module_text("Output.Twin"));
	obs_property_set_long_description(twin, obs_module_text("Output.Twin.Hint"));
	obs_property_set_modified_callback(twin, twin_modified);
	obs_property_t *twin_bpp = obs_properties_add_float_slider(
		video_group, S_TWIN_BPP, obs_module_text("Output.TwinBpp"), 0.5, 12.0, 0.1);
	obs_property_set_long_description(twin_bpp, obs_module_text("Output.TwinBpp.Hint"));
	obs_property_t *twin_why = obs_properties_add_text(video_group, "twin_why", "", OBS_TEXT_INFO);
	obs_property_text_set_info_type(twin_why, OBS_TEXT_INFO_WARNING);
	obs_property_set_visible(twin_why, false);

	/* OBS-20: the take (LAT-03). The live take sends the newest frame as
	 * late as it can; the queued one every frame, in order. */
	obs_property_t *take = obs_properties_add_list(video_group, S_TAKE,
						       obs_module_text("Output.Take"),
						       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(take, obs_module_text("Output.Take.Live"), TAKE_LIVE);
	obs_property_list_add_string(take, obs_module_text("Output.Take.Queued"), TAKE_QUEUED);
	obs_property_set_long_description(take, obs_module_text("Output.Take.Help"));

	obs_property_t *audio =
		obs_properties_add_bool(audio_group, S_AUDIO, obs_module_text("Output.Audio"));
	obs_property_set_long_description(audio, obs_module_text("Output.Audio.Hint"));

	obs_property_t *audio_destination =
		obs_properties_add_text(where_group, S_AUDIO_DESTINATION,
					obs_module_text("Output.Audio.Destination"),
					OBS_TEXT_DEFAULT);
	obs_property_set_long_description(audio_destination,
					  obs_module_text("Output.Audio.Destination.Hint"));

	obs_property_t *iface = obs_properties_add_list(where_group, S_INTERFACE,
							obs_module_text("Output.Interface"),
							OBS_COMBO_TYPE_EDITABLE,
							OBS_COMBO_FORMAT_STRING);
	obs_property_set_long_description(iface, obs_module_text("Output.Interface.Hint"));
	fill_interfaces(iface);
	obs_property_set_modified_callback(iface, interface_modified);

	/* OBS-18: a sender's setting, never automatic (ADR 0035). */
	obs_property_t *large = obs_properties_add_bool(where_group, S_LARGE_PACKETS,
							obs_module_text("Output.LargePackets"));
	obs_property_set_long_description(large, obs_module_text("Output.LargePackets.Hint"));
	obs_property_t *large_why = obs_properties_add_text(
		where_group, "large_packets_why", "", OBS_TEXT_INFO);
	obs_property_text_set_info_type(large_why, OBS_TEXT_INFO_WARNING);
	{
		obs_data_t *current = the_output ? obs_output_get_settings(the_output) : NULL;
		if (current) {
			large_packets_availability(props, current);
			obs_data_release(current);
		}
	}

	obs_property_t *label = obs_properties_add_text(where_group, S_LABEL,
						       obs_module_text("Output.Label"),
						       OBS_TEXT_DEFAULT);
	obs_property_set_long_description(label, obs_module_text("Output.Label.Hint"));

	/* A list rather than a range, because the counts OBS can lay out are
	 * not a range: there is no seven-channel layout. Offering one would
	 * be offering a setting that could not work. */
	obs_property_t *channels = obs_properties_add_list(audio_group, S_AUDIO_CHANNELS,
							   obs_module_text("Output.Audio.Channels"),
							   OBS_COMBO_TYPE_LIST,
							   OBS_COMBO_FORMAT_INT);
	static const struct {
		const char *label;
		long count;
	} layouts[] = {
		{"1 — mono", 1},   {"2 — stereo", 2},  {"3 — 2.1", 3}, {"4 — 4.0", 4},
		{"5 — 4.1", 5},    {"6 — 5.1", 6},     {"8 — 7.1", 8},
	};
	for (size_t i = 0; i < sizeof(layouts) / sizeof(layouts[0]); i++)
		obs_property_list_add_int(channels, layouts[i].label, layouts[i].count);

	/*
	 * OBS-05. The shape on the wire, which is a different question from
	 * what OBS mixes — and the answer a Blackmagic converter cares
	 * about. It advertises 2ch/1ms, answers 200 to that carve, and then
	 * embeds nothing; only its native 16ch/125us reaches the SDI output
	 * (bench, 2026-09-21).
	 */
	obs_property_t *shape = obs_properties_add_list(audio_group, S_AUDIO_SHAPE,
							obs_module_text("Output.Audio.Shape"),
							OBS_COMBO_TYPE_LIST,
							OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(shape, obs_module_text("Output.Audio.Shape.2110"),
				     AUDIO_SHAPE_2110);
	obs_property_list_add_string(shape, obs_module_text("Output.Audio.Shape.Embed"),
				     AUDIO_SHAPE_EMBED);
	obs_property_list_add_string(shape, obs_module_text("Output.Audio.Shape.EmbedAll"),
				     AUDIO_SHAPE_EMBED_ALL);
	obs_property_set_long_description(shape, obs_module_text("Output.Audio.Shape.Help"));
	obs_property_set_long_description(channels, obs_module_text("Output.Audio.Channels.Hint"));

	/*
	 * OBS-15. How much of a pause on OBS's own audio thread — the
	 * 2026-09-26 soak found up to 351 ms — the output banks enough sound
	 * to shrug off before it costs a counted, audible hole. Higher is
	 * more latency for more safety; each option says how much. The
	 * picture's queue is one frame whatever this says (LAT-02).
	 */
	obs_property_t *margin = obs_properties_add_list(audio_group, S_AUDIO_MARGIN,
							 obs_module_text("Output.Audio.Margin"),
							 OBS_COMBO_TYPE_LIST,
							 OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(margin, obs_module_text("Output.Audio.Margin.Low"),
				     AUDIO_MARGIN_LOW);
	obs_property_list_add_string(margin, obs_module_text("Output.Audio.Margin.Normal"),
				     AUDIO_MARGIN_NORMAL);
	obs_property_list_add_string(margin, obs_module_text("Output.Audio.Margin.High"),
				     AUDIO_MARGIN_HIGH);
	obs_property_set_long_description(margin, obs_module_text("Output.Audio.Margin.Help"));

	/*
	 * OBS-14's Details, as OBS-17's Debug: everything else — the words
	 * every brief added, kept as they were — collapsed. The description on
	 * the wire is here too, and `Save report…`, which is how it leaves the
	 * panel.
	 */
	obs_properties_t *details = obs_properties_create();
	char *body = bmalloc(PANEL_TEXT_BYTES);
	details_text(body, PANEL_TEXT_BYTES);
	obs_properties_add_text(details, "details_text", body, OBS_TEXT_INFO);
	bfree(body);
	char *sdp = sdp_copy();
	if (sdp) {
		obs_property_t *described = obs_properties_add_text(
			details, "details_sdp", obs_module_text("StreamDescription"), OBS_TEXT_INFO);
		obs_property_set_long_description(described, sdp);
		bfree(sdp);
	}
	lunalux_panel_add_debug(props, details, &details_were_open, details_opened,
				save_report_clicked, NULL);

	return props;
}

/*
 * Apply what the panel was left showing.
 *
 * Persisted first, then handed to the output, then acted on: an operator
 * who changes the destination and ticks Send in one visit gets both, in
 * that order, and a crash between them loses nothing they typed.
 */
/*
 * Write the settings down and hand them to the output, and nothing else.
 *
 * Separate from [`apply_settings`] because "what this output is" and
 * "whether it is sending" are two questions, and only the panel asks both
 * at once. A controller changing what the transmission *carries* must not
 * have its change read as an answer to whether the transmission should be
 * running — which is a real bug this had: the send setting says what the
 * *operator* last asked for, and a transmission a controller started is
 * running with that setting still false.
 */
static void persist_settings(obs_data_t *settings)
{
	if (!the_output)
		return;

	obs_data_t *stored = obs_data_create();
	obs_data_apply(stored, settings);
	/* Whether Details is open is this session's, not the machine's: the
	 * panel opens collapsed at every launch (OBS-14). */
	obs_data_erase(stored, S_DETAILS);
	if (nmos_key)
		obs_data_set_string(stored, S_NMOS_KEY, nmos_key);
	save_settings(stored);
	obs_data_release(stored);

	obs_output_update(the_output, settings);
}

/*
 * OBS-13: a change to a field that restarts the stream (`ll_field_effect`)
 * made while sending restarts it now, so the wire and the node carry what
 * the panel shows. The Picture restarts like the Audio does — one rule for
 * both. A typed field or a slider waits for the next start and is shown as
 * pending instead: restarting on every keystroke would be a stream that
 * never settles.
 *
 * Decided against what the transmission was started with, not against the
 * previous settings, so reverting a change before anything restarted is no
 * change, and a restart picks up everything pending with it.
 */
static void restart_for(obs_data_t *settings)
{
	struct ll_carriage wanted;
	carriage_of(settings, &wanted);
	pthread_mutex_lock(&advert.lock);
	const unsigned diff = advert.sending ? ll_carriage_diff(&advert.carriage, &wanted) : 0;
	pthread_mutex_unlock(&advert.lock);
	if (!ll_carriage_needs_restart(diff))
		return;

	char names[128];
	ll_fields_named(diff, LL_EFFECT_RESTARTS, names, sizeof(names));
	char also[160];
	ll_fields_named(diff, LL_EFFECT_NEXT_START, also, sizeof(also));
	const bool several = strstr(names, " and ") != NULL;
	char why[192];
	snprintf(why, sizeof(why), "to send the new %s", names);
	char note[sizeof(the_context->restart_note)];
	if (also[0])
		snprintf(note, sizeof(note), "Restarted for the %s change%s.\n%s went with it.",
			 names, several ? "s" : "", also);
	else
		snprintf(note, sizeof(note), "Restarted for the %s change%s.", names,
			 several ? "s" : "");
	restart_sending(why, note);
}

static void apply_settings(obs_data_t *settings)
{
	if (!the_output)
		return;

	const bool wanted = obs_data_get_bool(settings, S_SEND);
	/* Only a change to Send starts or stops anything. The panel's Send is
	 * the operator's own switch, and it reads unticked through a
	 * transmission a controller started — so acting on its value rather
	 * than on its change stopped that transmission whenever the operator
	 * touched any other field. */
	const bool send_changed = wanted != send_applied;
	send_applied = wanted;
	const bool active = obs_output_active(the_output);

	persist_settings(settings);

	if (wanted && !active)
		start_sending(false);
	else if (!wanted && active && send_changed)
		stop_sending();
	else if (active)
		restart_for(settings);
	/* OBS-22: the twin's box applies now, on its own. */
	twin_follow(settings);
}

/* ------------------------------------------------------------------ */
/* The settings source: a panel borrowed from OBS's source machinery   */
/* ------------------------------------------------------------------ */

static const char *settings_get_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Output.Name");
}

static void *settings_create(obs_data_t *settings, obs_source_t *source)
{
	UNUSED_PARAMETER(settings);
	UNUSED_PARAMETER(source);
	/* Not NULL: libobs reads a null return as a failed creation. There is
	 * nothing to keep — the settings live in the output. */
	return bzalloc(1);
}

static void settings_destroy(void *data)
{
	bfree(data);
}

static void settings_update(void *data, obs_data_t *settings)
{
	UNUSED_PARAMETER(data);
	apply_settings(settings);
}

static obs_properties_t *settings_properties(void *data)
{
	return output_properties(data);
}

struct obs_source_info lunalux_output_settings_info = {
	.id = SETTINGS_ID,
	.type = OBS_SOURCE_TYPE_INPUT,
	/* No video, no audio, and never offered in the add-source list: this
	 * source exists to have a properties window, and nothing else. */
	.output_flags = OBS_SOURCE_CAP_DISABLED,
	.get_name = settings_get_name,
	.create = settings_create,
	.destroy = settings_destroy,
	.update = settings_update,
	.get_defaults = output_defaults,
	.get_properties = settings_properties,
};

struct obs_output_info lunalux_output_info = {
	.id = OUTPUT_ID,
	/* Both essences, always declared. Whether a *transmission* carries
	 * audio is a setting; what the output type can do is not. */
	.flags = OBS_OUTPUT_AV,
	.get_name = output_get_name,
	.create = output_create,
	.destroy = output_destroy,
	.start = output_start,
	.stop = output_stop,
	.raw_video = output_raw_video,
	.raw_audio = output_raw_audio,
	.update = output_update,
	.get_defaults = output_defaults,
	.get_properties = output_properties,
	.get_total_bytes = output_total_bytes,
	.get_dropped_frames = output_dropped_frames,
};

/* ------------------------------------------------------------------ */
/* The Tools menu, and module load                                     */
/* ------------------------------------------------------------------ */

static void open_settings(void *unused)
{
	UNUSED_PARAMETER(unused);
	if (!the_output)
		return;

	/* One window at a time: the previous source is released here rather
	 * than when its window closed, because nothing tells a plugin that it
	 * did. The window holds its own reference while it is open, so this
	 * is safe even if the operator left it open. */
	obs_data_t *settings = obs_output_get_settings(the_output);
	obs_source_t *window = obs_source_create_private(SETTINGS_ID, obs_module_text("Output.Name"),
							 settings);
	obs_data_release(settings);
	pthread_mutex_lock(&window_lock);
	obs_source_t *previous = settings_window;
	settings_window = window;
	pthread_mutex_unlock(&window_lock);
	obs_source_release(previous);
	if (!window) {
		blog(LOG_WARNING, "[lunalux] could not open the output settings");
		return;
	}
	obs_frontend_open_source_properties(window);
}

static void menu_start(void *unused)
{
	UNUSED_PARAMETER(unused);
	start_sending(false);
}

static void menu_stop(void *unused)
{
	UNUSED_PARAMETER(unused);
	stop_sending();
}

/*
 * Everything that needs OBS to be up rather than merely loading.
 *
 * The output is created here — not in `obs_module_load` — because it needs
 * this machine's video output to exist to be attached to it, and because
 * auto-starting a transmission before the scene collection has loaded would
 * put a frame or two of an empty canvas on somebody's network.
 */
static void frontend_event(enum obs_frontend_event event, void *unused)
{
	UNUSED_PARAMETER(unused);
	if (event != OBS_FRONTEND_EVENT_FINISHED_LOADING)
		return;

	obs_data_t *settings = load_settings();
	output_defaults(settings);

	the_output = obs_output_create(OUTPUT_ID, "LunaLux 2110 Output", settings, NULL);
	if (!the_output) {
		blog(LOG_ERROR, "[lunalux] could not create the ST 2110 output");
		obs_data_release(settings);
		return;
	}
	obs_output_set_media(the_output, obs_get_video(), obs_get_audio());

	advertise(settings);
	log_presence();

	node_thread_stop = false;
	node_thread_running = pthread_create(&node_thread, NULL, node_loop, NULL) == 0;
	if (!node_thread_running)
		blog(LOG_WARNING, "[lunalux] no NMOS poller: a controller cannot start this "
				  "machine's output");

	send_applied = obs_data_get_bool(settings, S_SEND);
	if (send_applied) {
		blog(LOG_INFO, "[lunalux] the output was left on; starting it");
		start_sending(false);
	}
	obs_data_release(settings);
}

void lunalux_output_load(void)
{
	obs_register_output(&lunalux_output_info);
	obs_register_source(&lunalux_output_settings_info);

	/* The identity this output keeps for ever, read back or minted once.
	 * Done at load rather than at first use so that a machine which has
	 * never sent anything still advertises the same resource every
	 * launch. */
	obs_data_t *settings = load_settings();
	const char *stored = obs_data_get_string(settings, S_NMOS_KEY);
	if (stored && stored[0]) {
		nmos_key = bstrdup(stored);
	} else {
		char *minted = os_generate_uuid();
		nmos_key = bstrdup(minted ? minted : "lunalux-obs-output");
		bfree(minted);
		obs_data_set_string(settings, S_NMOS_KEY, nmos_key);
		save_settings(settings);
	}
	/* Derived rather than stored: there is one identity here and two
	 * flows, so a second minted UUID would be a second thing to keep in
	 * step for no gain. */
	struct dstr audio_key;
	dstr_init_copy(&audio_key, nmos_key);
	dstr_cat(&audio_key, "-audio");
	audio_nmos_key = bstrdup(audio_key.array);
	dstr_free(&audio_key);
	/* OBS-22: the twin's, the same way. */
	struct dstr twin_key;
	dstr_init_copy(&twin_key, nmos_key);
	dstr_cat(&twin_key, LL_TWIN_KEY_SUFFIX);
	twin_nmos_key = bstrdup(twin_key.array);
	dstr_free(&twin_key);
	obs_data_release(settings);

	obs_frontend_add_event_callback(frontend_event, NULL);
	obs_frontend_add_tools_menu_item(obs_module_text("Output.Menu.Settings"), open_settings,
					 NULL);
	obs_frontend_add_tools_menu_item(obs_module_text("Output.Menu.Start"), menu_start, NULL);
	obs_frontend_add_tools_menu_item(obs_module_text("Output.Menu.Stop"), menu_stop, NULL);
}

void lunalux_output_unload(void)
{
	obs_frontend_remove_event_callback(frontend_event, NULL);

	if (node_thread_running) {
		node_thread_stop = true;
		pthread_join(node_thread, NULL);
		node_thread_running = false;
	}

	stop_sending();

	/*
	 * Off the node now rather than in thirty seconds: a controller should
	 * not be offered a sender that is not there. Its identity is kept, so
	 * the same machine next launch is the same NMOS resource.
	 *
	 * *Leaving*, not removed (N-08, ADR 0022 addendum §3): OBS quitting is
	 * not the operator deleting the output, so if a controller had it
	 * started, the node starts it again when OBS comes back — as a
	 * hardware sender comes back from a power cycle.
	 */
	if (lunalux_node()) {
		if (nmos_key)
			lunalux_node_leave(lunalux_node(), nmos_key);
		if (audio_nmos_key && audio_advertised)
			lunalux_node_leave(lunalux_node(), audio_nmos_key);
		if (twin_nmos_key && twin_advertised)
			lunalux_node_leave(lunalux_node(), twin_nmos_key);
	}
	audio_advertised = false;
	twin_advertised = false;

	pthread_mutex_lock(&window_lock);
	obs_source_t *window = settings_window;
	settings_window = NULL;
	pthread_mutex_unlock(&window_lock);
	obs_source_release(window);
	obs_output_release(the_output);
	the_output = NULL;
	bfree(nmos_key);
	nmos_key = NULL;
	bfree(audio_nmos_key);
	audio_nmos_key = NULL;
	bfree(twin_nmos_key);
	twin_nmos_key = NULL;
}
