/*
 * LunaLux OBS — the ST 2110-20 source.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * An OBS async video source that receives one ST 2110-20 flow and hands its
 * frames to OBS — and, since OBS-09, the stream's ST 2110-30 audio with it.
 *
 * The shape is the simplest surface OBS has, and that is the point (O-01
 * recon §5): register an `obs_source_info` with OBS_SOURCE_ASYNC_VIDEO,
 * pull on the tick, call `obs_source_output_video2`. No output lifecycle,
 * no encoder interaction, no "Start Streaming" semantics to fight, no SDP
 * to generate, no pacing.
 *
 * Three decisions are worth knowing before reading:
 *
 * 1. **Pulling on the tick, not pushing from a thread.** The engine already
 *    has a receive thread; a second one here would only move frames between
 *    two queues. `lunalux_receiver_try_recv_latest` never blocks and is
 *    newest-wins, so a tick that runs slower than the stream gets the
 *    current picture rather than a backlog, and a tick that runs faster
 *    gets LL_AGAIN and returns. That is exactly the mismatch behaviour a
 *    source wants, and it comes for free.
 *
 * 2. **libobs does the colour.** We hand it I210 and it converts YCbCr to
 *    RGB on the GPU, in its own compositor, where the texture is wanted.
 *    The plugin creates no GPU device and does no readback; its whole pixel
 *    path is one repack (see repack.c).
 *
 * 3. **Nothing about the picture is assumed.** Geometry, rate, colorimetry
 *    and scan mode are read off the SDP through the ABI, and a stream this
 *    source cannot label honestly to OBS is refused with a message rather
 *    than displayed with the wrong colour.
 *
 * N-03 added a fourth: **this source advertises itself** on the machine's
 * NMOS node (ADR 0022), so a controller anywhere on the plant can see it by
 * the name it has in OBS and route a stream to it with nobody pasting
 * anything. A patch is a state to reconcile, not an event to catch, so a
 * lost message costs a resync rather than a wrong picture.
 *
 * OBS-08 made that the front door. A source has a **mode**, chosen at the
 * top of its properties:
 *
 * - **NMOS** (the default): a controller routes a stream here — Bench's
 *   Connections page, or any NMOS controller. The source is on the node,
 *   says whether it is and why not, and keeps trying by itself; a panel
 *   left open redraws when that changes.
 * - **SDP**: the operator pastes a stream description. The manual path is
 *   permanent and first-class in this project; it is behind the switch,
 *   not removed. A source in SDP mode is *off* the node, because a
 *   controller routing to a receiver that ignores it is worse than a
 *   receiver the controller cannot see. Its identity is kept, so switching
 *   back brings the same NMOS resource back.
 *
 * N-10 gave it a second destination: **its sound**. A converter publishes
 * its picture and its sound as two NMOS senders, so the source registers
 * two receivers, in the converter's own shape — `Cam 1` and `Cam 1/Audio` —
 * and a controller routes each. The audio is then opened from one
 * description joined out of both (`ll_sdp_combine`), because that is what
 * lets the engine line it up with the picture. See `reopen_audio`.
 *
 * And a new source joins on **the machine's media interface** — the one
 * Bench's settings name, else the route-free NIC — never "the kernel's
 * choice", which on a two-NIC machine is the management network (OBS-08
 * finding 4: a second source, routed correctly, received nothing).
 */

#include "lunalux-source.h"
#include "audio-fan.h"
#include "repack.h"
#include "interface-name.h"
#include "codec-choice.h"
#include "source-state.h"
#include "panel.h"
#include "latency-trace.h"

#include <obs-module.h>
#include <graphics/vec2.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define S_MODE "mode"
#define S_SDP "sdp"
#define S_INTERFACE "interface"
#define S_AUDIO_PAIR "audio_pair"
/* OBS-14: the size the last stream gave this source, kept in its settings
 * so it has that size from the moment the scene collection opens. Not
 * properties. */
#define S_LAST_WIDTH "last_width"
#define S_LAST_HEIGHT "last_height"

/*
 * OBS-09 — the audio, in one paragraph, because it is the part of this file
 * that is not obvious from reading it.
 *
 * A description with an `m=audio` line opens a second receiver beside the
 * picture's, from the same text. On every tick the source tells it which
 * video frame it just showed (`lunalux_audio_receiver_note_video`), pulls
 * every run of audio that is waiting, and hands each to OBS stamped on
 * OBS's own clock for the moment the picture of the same instant is shown
 * (OBS-19, `audio_stamp`): its `present_ns` — the arrival stamp of the
 * video made at the same instant — moved onto OBS's clock, plus how long a
 * frame takes from its first packet to OBS. The picture is drawn unbuffered
 * by the render that pulls it, so that is lip-sync in OBS's timeline.
 *
 * OBS takes the first block's stamp and snaps later ones to contiguous
 * (see `ll_audio_may_start`), so the first block waits — at most two
 * seconds — for the pairing to be measured and the show lag to settle. Lost audio arrives filled with
 * silence of its own length, and is counted in the panel. OBS hears one
 * *pair* of the essence, 1–2 unless the panel says otherwise
 * (`audio-fan.h` has the mapping and why).
 *
 * What is not done: the sender's clock and this Mac's drift apart by
 * whatever their crystals do, and nothing resamples. OBS absorbs it until
 * the two are 70 ms apart and then re-places the audio, which is a click.
 * Against a plant clock this Mac's 0.2 ppm (the 2026-09-23 bench) is a
 * click every four days; the counters say when it happens.
 */

/* How much one read can hold: 100 ms of the widest essence. A tick drains
 * the queue in as many reads as it takes. */
#define AUDIO_READ_FRAMES 4800
/* OBS-19: the picture's show lag (see `show_lag_ns`): smoothed over this
 * many frames, measured over at least this many before the sound starts,
 * and a reading this long is a stall, not a lag. */
#define SHOW_LAG_SMOOTHING 16
#define SHOW_LAG_SETTLE_FRAMES 30
#define SHOW_LAG_MAX_NS 500000000LL
/* OBS-19: how often the sound's own thread hands OBS what has arrived. */
#define AUDIO_PUMP_MS 2

/*
 * How long without a frame before the source goes blank.
 *
 * An async source that simply stops calling `obs_source_output_video` keeps
 * showing its last frame for ever, which is the worst thing a monitoring
 * path can do: a frozen picture looks like a working one. Clearing the
 * async frame is OBS's own "no signal" — the source renders nothing, which
 * in a scene reads immediately as dead. Two seconds is long enough that no
 * ordinary hiccup trips it and short enough that nobody watches a stale
 * frame through a commercial break.
 */
#define NO_SIGNAL_NS (2ULL * 1000000000ULL)

/*
 * LAT-02: libobs's buffered playout, brought back for a comparison run.
 *
 * An async source is buffered by default: libobs anchors the first
 * frame's stamp to its own clock and shows every later frame when its
 * stamp comes due, so whatever wait the first frame happened to have is
 * kept for the whole run, and a late frame makes it wait longer. On the
 * 2026-10-01 runs that was 1.8–3.7 frames between the source handing a
 * frame over and the canvas drawing it, where one tick is the floor. This
 * source is unbuffered (`obs_source_set_async_unbuffered`): each tick
 * draws the newest frame it has. Its sound stays on the picture — libobs
 * moves an unbuffered, coupled source's audio by the same adjustment it
 * makes to the video (`timing_adjust`). Any non-empty value other than
 * "0" restores the buffering, which is how its cost is measured.
 */
#define SOURCE_BUFFERED_ENV "LUNALUX_OBS_SOURCE_BUFFERED"

/*
 * LAT-02: the picture is pulled before libobs looks for it, not after.
 *
 * libobs ticks an async source in two steps, in this order: `async_tick`
 * picks the frame this render will draw, then the source's own
 * `video_tick` runs. A frame pulled in `video_tick` therefore waits for the
 * *next* render — a whole frame, every frame. So the pull is a tick
 * callback (`obs_add_tick_callback`): libobs runs those before it ticks any
 * source, on the same graphics thread, and the frame handed over there is
 * the one this render draws. Everything else — the node, the panel, the
 * sound, which still follows the picture — stays in `video_tick`. Any
 * non-empty value other than "0" pulls in `video_tick` again, to measure
 * the difference.
 */
#define SOURCE_PULL_ON_TICK_ENV "LUNALUX_OBS_SOURCE_PULL_ON_TICK"

struct lunalux_source {
	obs_source_t *source;

	/* NULL whenever the source is not receiving — no SDP yet, or the
	 * last open failed. `status` says which. */
	LlReceiver *receiver;
	LlStreamInfo info;
	enum video_colorspace colorspace;

	struct ll_i210 image;

	/* Owned copies of the settings the current receiver was opened
	 * with, so `update` can tell a real change from a redundant call.
	 * OBS calls `update` for any settings change, including ones that
	 * are not ours. */
	enum ll_source_mode mode;
	char *sdp;
	char *iface;

	/* This source's identity on the machine's NMOS node: `obs_source_get_uuid`,
	 * which is stable across renames and across OBS restarts because it
	 * is saved in the scene collection. Set once at create and never
	 * changed — the label follows the source's name, the key never does.
	 * NULL if there is no NMOS client at all. */
	char *nmos_key;

	/* The stream a controller routed here, owned; NULL whenever what is
	 * showing (or not showing) came from the properties panel instead.
	 * Deliberately not persisted: a route is the controller's to make
	 * again, and writing it into the operator's SDP box would overwrite
	 * something they typed. */
	char *patched_sdp;

	/* N-10: the sound's own destination on the node, `<nmos_key>-audio`
	 * (the output names its sound the same way), and the description a
	 * controller routed to it — owned, not persisted, NULL when nothing
	 * is. */
	char *audio_key;
	char *patched_audio_sdp;

	/* Whether this source is registered on the node right now — true
	 * only in NMOS mode — and what the node last said about it, so a
	 * change is logged and an open panel redrawn. */
	bool on_node;
	struct ll_presence_watch presence;

	/* What the properties panel shows and the log said. Always a
	 * complete sentence; never empty. */
	char status[512];
	/* Wide enough for a fallback's reason, which names the setup
	 * script's full path (R-40). */
	char path_report[640];
	/* R-40: why this session is on the socket fallback, with the fix —
	 * `lunalux_receiver_capture_fallback`. Empty when it is not. */
	char fallback[512];
	/* OBS-10: what this source is receiving, as a sentence —
	 * "ST 2110-20, uncompressed" or "ST 2110-22, decoded by PyroWave…". */
	char essence[256];

	uint64_t frames_out;
	uint64_t frames_skipped;
	uint64_t last_frame_ns;
	bool blanked;

	/* LAT-02: the engine's clock against OBS's — `os_gettime_ns` minus the
	 * engine's reading, taken once a second — so a frame's first-packet
	 * stamp can be put on OBS's clock. 0 until the first reading. */
	int64_t engine_offset_ns;
	bool have_engine_offset;
	/* OBS-19: how long after its first packet a frame is handed to OBS —
	 * reassembly, then the wait for the render tick that pulls it —
	 * smoothed, on OBS's clock. A frame pulled ahead of the render is
	 * drawn by that render (LAT-02), so this is when OBS *shows* the
	 * picture of an instant, and the sound of that instant is stamped
	 * for the same moment. */
	int64_t show_lag_ns;
	uint64_t show_lag_frames;

	/* OBS-19: the sound is handed to OBS from a thread of its own, every
	 * AUDIO_PUMP_NS, never from the render tick. libobs mixes in 21.3 ms
	 * ticks, and a source whose sound is not in by its tick is mixed
	 * without it for that tick; the late sound then goes in contiguously
	 * after, a whole tick later, for good. Pumped from the render tick,
	 * every render stall longer than the slack (a busy Mac's are tens of
	 * milliseconds) slipped the sound a tick against the picture.
	 * `audio_lock` is held by that thread while it pumps, and by anything
	 * that opens or closes the sound, tells it about a frame, or writes the
	 * clock offset and show lag it stamps with. */
	pthread_mutex_t audio_lock;
	pthread_t audio_thread;
	bool audio_thread_started;
	volatile bool audio_thread_stop;
	uint64_t trace_due_ns;
	/* TOOL-08: first packet → in OBS on every frame, and the totals at
	 * the last `stages` record. Graphics thread only. */
	struct ll_meter run_receive;
	struct ll_source_window run_window;
	/* LAT-02: the picture is pulled by `pull_picture`, a tick callback,
	 * ahead of libobs's `async_tick`; false is the comparison run's
	 * pull in `video_tick`. */
	bool pull_early;

	/* OBS-09: the stream's audio, NULL when it has none or it would not
	 * open — `audio_status` says which. */
	LlAudioReceiver *audio;
	LlAudioInfo audio_info;
	/* One read of the essence at its own width, and the pair OBS hears. */
	float *audio_wire;
	float audio_heard[AUDIO_READ_FRAMES * 2];
	/* The pair the operator picked, 1-based first channel (1 = 1–2). */
	int audio_pair;
	/* N-10: whether the open audio came from the route to the sound's own
	 * receiver, rather than from the picture's description. */
	bool audio_routed;
	bool audio_started;
	uint64_t audio_opened_ns;
	uint64_t audio_frames_out;
	uint64_t audio_frames_waited;
	char audio_status[384];

	/* OBS-14: when what the Status line says began — receiving, no
	 * signal — for its "since". */
	time_t since;
	/* What `get_width`/`get_height` say, packed width << 32 | height, or
	 * 0 for the canvas's size: a source has a size before its stream
	 * arrives, so it can be placed in a scene. Written on the tick and in
	 * `update`, read on the graphics thread. */
	volatile long size;
	/* The last size a stream gave this source, remembered in its settings
	 * (`save`); 0 until one has. */
	uint32_t last_width, last_height;
	/* Debug: open at the last look (`lunalux_panel_add_debug`), and a
	 * redraw asked for from the UI thread, done on the tick. */
	bool details_were_open;
	volatile bool redraw_due;
};

/* ------------------------------------------------------------------ */
/* Colour                                                             */
/* ------------------------------------------------------------------ */

/*
 * Map the SDP's colorimetry onto something OBS can be told truthfully.
 *
 * ST 2110-20 video is narrow range, always, so the range half is not a
 * question. The colorimetry half is, and it has exactly one wrong answer:
 * labelling pixels with a colorimetry they do not have. OBS's async source
 * can express 601 and 709; it has no SDR BT.2020, and its two BT.2100
 * colorspaces are distinguished by transfer function (PQ or HLG), which the
 * SDP carries in a field the engine does not surface today. So those are
 * refused by name rather than guessed at.
 *
 * Returns false and fills `why` if the stream cannot be labelled honestly.
 */
static bool colorspace_for(LlColorimetry declared, enum video_colorspace *out, char *why,
			   size_t why_len)
{
	switch (declared) {
	case LlColorimetry_Bt709:
		*out = VIDEO_CS_709;
		return true;
	case LlColorimetry_Bt601:
		*out = VIDEO_CS_601;
		return true;
	case LlColorimetry_Unspecified:
		/* The SDP named none. BT.709 is what every HD 2110 device on
		 * a normal plant emits, and what the geometry implies, so
		 * assume it — but say so, because an assumption an operator
		 * cannot see is one they cannot correct. */
		*out = VIDEO_CS_709;
		return true;
	case LlColorimetry_Bt2020:
		snprintf(why, why_len,
			 "This stream declares BT.2020 colorimetry.\n"
			 "OBS has no SDR BT.2020 colorspace for an async source, so LunaLux "
			 "cannot label these pixels honestly and will not guess.\n"
			 "BT.709 and BT.601 streams work today.");
		return false;
	case LlColorimetry_Bt2100:
		snprintf(why, why_len,
			 "This stream declares BT.2100 colorimetry (HDR).\n"
			 "OBS needs to know whether the transfer function is PQ or HLG, and "
			 "LunaLux does not carry that yet, so it will not guess.\n"
			 "BT.709 and BT.601 streams work today.");
		return false;
	}
	snprintf(why, why_len, "This stream declares a colorimetry LunaLux does not recognise.");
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
		return "unspecified (assuming BT.709)";
	}
	return "unknown";
}

/* ------------------------------------------------------------------ */
/* Opening and closing                                                */
/* ------------------------------------------------------------------ */

/*
 * Which stream this source is meant to be showing: what a controller routed
 * here in NMOS mode, what the operator pasted in SDP mode. The mode is the
 * operator's own statement of which, so nothing a controller does can take
 * a pasted stream away, and nothing in a hidden SDP box can override a
 * route.
 */
static const char *active_sdp(const struct lunalux_source *ctx)
{
	return ctx->mode == LL_MODE_SDP ? ctx->sdp : ctx->patched_sdp;
}

/* The source's name in OBS, for log lines: with several sources in one
 * scene collection, a line that does not say which is a line nobody can
 * use. */
static const char *name_of(const struct lunalux_source *ctx)
{
	const char *name = obs_source_get_name(ctx->source);
	return name ? name : "LunaLux 2110 Source";
}

/*
 * Tell the machine's node what this source is called.
 *
 * Called at create and again on every rename, with the same key both times:
 * the key is identity and keeps the NMOS UUID a controller has routed to,
 * the label is the name a person reads and is restamped so controllers
 * notice. The call never blocks and never fails in a way worth showing —
 * with no node service on this machine it simply records what this source
 * would be, and registers it if one appears.
 */
static void register_with_node(struct lunalux_source *ctx, const char *name)
{
	if (!ctx->nmos_key || !lunalux_node())
		return;
	if (ctx->mode != LL_MODE_NMOS) {
		/* SDP mode: off the node, identity kept (see the top of this
		 * file). */
		if (ctx->on_node) {
			lunalux_node_remove(lunalux_node(), ctx->nmos_key);
			lunalux_node_remove(lunalux_node(), ctx->audio_key);
		}
		ctx->on_node = false;
		return;
	}
	if (!ctx->on_node)
		ctx->presence.known = false; /* log the state it is in from here */
	/* OBS-10: what it can be given — uncompressed always, and every
	 * compressed type a decoder in the codec directory handles, because
	 * that is exactly what `open_receiver` will manage to open. A
	 * controller routes by it: listing a codec nothing here decodes would
	 * be a route that shows nothing, and leaving one out would hide this
	 * source from the PyroWave senders it can show. */
	char *listing = lunalux_codec_list(ll_codec_dir());
	char accepts[256];
	ll_decodable_media_types(listing, accepts, sizeof(accepts));
	lunalux_string_free(listing);
	/* N-10: the picture and the sound are named as a converter names
	 * them, `Cam 1` and `Cam 1/Audio`, description and label alike. That
	 * is what pairs them for a controller that carries the sound along
	 * with the picture (Bench's Connections page does): the same device
	 * and the same name before the slash. Every source on this machine
	 * hangs off one device, so a description they all shared would pair
	 * one source's picture with another's sound. */
	const char *label = name ? name : "LunaLux 2110 Source";
	const char *iface = (ctx->iface && ctx->iface[0]) ? ctx->iface : NULL;
	lunalux_node_register_receiver_accepting(lunalux_node(), ctx->nmos_key, label, label, iface,
						 accepts);
	/* What `lunalux_audio_receiver_open_sdp` takes: ST 2110-30's two
	 * sample formats. */
	char audio_label[256];
	snprintf(audio_label, sizeof(audio_label), "%s/Audio", label);
	lunalux_node_register_receiver_accepting(lunalux_node(), ctx->audio_key, audio_label,
						 audio_label, iface, "audio/L24,audio/L16");
	ctx->on_node = true;
}

/*
 * The source was renamed in OBS. The owner's requirement, in one callback:
 * *"the name of the source in OBS should enumerate in NMOS even if the user
 * changes the source name after creation."*
 *
 * Runs on whichever thread renamed the source (OBS's UI thread); the call
 * it makes writes to the client's own state and returns, so there is
 * nothing here for a UI thread to wait on.
 */
static void on_rename(void *data, calldata_t *calldata)
{
	struct lunalux_source *ctx = data;
	register_with_node(ctx, calldata_string(calldata, "new_name"));
}

static void set_status(struct lunalux_source *ctx, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vsnprintf(ctx->status, sizeof(ctx->status), fmt, args);
	va_end(args);
}

/* OBS-17: one scene item's box kept through a change of raster. */
struct fit_job {
	obs_weak_source_t *source;
	/* The size the source had, as OBS drew it, before the change. */
	uint32_t width, height;
};

static bool fit_item(obs_scene_t *scene, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(scene);
	const struct fit_job *job = param;
	obs_source_t *source = obs_weak_source_get_source(job->source);
	const bool ours = source && obs_sceneitem_get_source(item) == source;
	obs_source_release(source);
	/* Bounds the operator chose are theirs; only an item with none is
	 * given its own box to keep. */
	if (!ours || obs_sceneitem_get_bounds_type(item) != OBS_BOUNDS_NONE)
		return true;
	struct vec2 scale;
	obs_sceneitem_get_scale(item, &scale);
	struct obs_sceneitem_crop crop;
	obs_sceneitem_get_crop(item, &crop);
	const float width = (float)((int)job->width - crop.left - crop.right);
	const float height = (float)((int)job->height - crop.top - crop.bottom);
	if (width <= 0.0f || height <= 0.0f)
		return true;
	struct vec2 bounds;
	vec2_set(&bounds, width * fabsf(scale.x), height * fabsf(scale.y));
	/* The box it is drawn in now, anchored where it is: the item's
	 * position is its top-left either way, so nothing moves. */
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds(item, &bounds);
	struct vec2 unit;
	vec2_set(&unit, 1.0f, 1.0f);
	obs_sceneitem_set_scale(item, &unit);
	blog(LOG_INFO, "[lunalux] a scene item keeps its %.0f×%.0f box through a change of raster",
	     bounds.x, bounds.y);
	return true;
}

static bool fit_in_scene(void *param, obs_source_t *scene_source)
{
	obs_scene_t *scene = obs_scene_from_source(scene_source);
	if (scene)
		obs_scene_enum_items(scene, fit_item, param);
	return true;
}

/* On OBS's UI thread, where its own frontend moves scene items. */
static void fit_task(void *param)
{
	struct fit_job *job = param;
	obs_enum_scenes(fit_in_scene, job);
	obs_weak_source_release(job->source);
	bfree(job);
}

/*
 * OBS-17: a source that changes raster fills its scene item. At the
 * 2026-09-27 bench an existing item showed a 720p stream in the top-left of
 * the 1080p box it had been drawn at, because an item with no bounds is
 * drawn at its source's own size. Each item of this source with no bounds
 * of its own is given *Scale to inner bounds* at the size it was drawn at,
 * so the new raster scales into the same box. `before` is the size OBS saw
 * until now (`size`'s encoding; 0 is the canvas's).
 */
static void fit_scene_items(struct lunalux_source *ctx, long before)
{
	struct fit_job *job = bzalloc(sizeof(*job));
	job->source = obs_source_get_weak_source(ctx->source);
	if (before) {
		job->width = (uint32_t)((uint64_t)before >> 32);
		job->height = (uint32_t)((uint64_t)before & 0xffffffffu);
	} else {
		struct obs_video_info ovi;
		if (obs_get_video_info(&ovi)) {
			job->width = ovi.base_width;
			job->height = ovi.base_height;
		}
	}
	obs_queue_task(OBS_TASK_UI, fit_task, job, false);
}

/*
 * Tell OBS what size this source is (OBS-14). An async source with no frame
 * is 0×0 to OBS, and a 0×0 source cannot be placed in a scene — so a fresh
 * source, or one whose stream has gone, would have to be routed before it
 * could be positioned. Instead: the stream's raster while one is open, else
 * the last size a stream gave it, else the canvas's (`size` 0).
 */
static void publish_size(struct lunalux_source *ctx)
{
	uint32_t width = ctx->last_width, height = ctx->last_height;
	if (ctx->receiver) {
		width = ctx->info.width;
		height = ctx->info.height;
	}
	const long after = (width && height) ? (long)(((uint64_t)width << 32) | height) : 0;
	const long before = os_atomic_exchange_long(&ctx->size, after);
	/* A new raster: every box this source is drawn in stays that box. */
	if (after && after != before)
		fit_scene_items(ctx, before);
}

static uint32_t lunalux_source_width(void *data)
{
	const struct lunalux_source *ctx = data;
	const uint64_t size = (uint64_t)os_atomic_load_long(&ctx->size);
	if (size)
		return (uint32_t)(size >> 32);
	struct obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_width : 0;
}

static uint32_t lunalux_source_height(void *data)
{
	const struct lunalux_source *ctx = data;
	const uint64_t size = (uint64_t)os_atomic_load_long(&ctx->size);
	if (size)
		return (uint32_t)(size & 0xffffffffu);
	struct obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_height : 0;
}

/*
 * One line saying what the session did, written when it ends.
 *
 * The properties panel shows these numbers while a source is open; this is
 * the same numbers where they survive the window being closed and OBS being
 * quit. It is what a support question ("it looked fine but something was
 * wrong") gets answered from, and it separates the three things an operator
 * would otherwise blame on each other: the network losing packets, the tick
 * being slower than the stream, and a frame buffer never coming back.
 */
static void log_session_summary(const struct lunalux_source *ctx)
{
	LlReceiverStats stats = {0};
	if (lunalux_receiver_stats(ctx->receiver, &stats) != LL_OK)
		return;
	blog(LOG_INFO,
	     "[lunalux] '%s': session ended: shown %" PRIu64 ", skipped by newest-wins %" PRIu64
	     " | complete %" PRIu64 ", damaged %" PRIu64 ", dropped-consumer %" PRIu64
	     ", dropped-no-buffer %" PRIu64 " | packets placed %" PRIu64 ", lost %" PRIu64
	     " in %" PRIu64 " gaps",
	     name_of(ctx), ctx->frames_out, ctx->frames_skipped, stats.frames_completed,
	     stats.frames_damaged,
	     stats.frames_dropped_consumer, stats.frames_dropped_no_buffer, stats.packets_placed,
	     stats.packets_lost, stats.loss_events);
	if (stats.compressed)
		blog(LOG_INFO,
		     "[lunalux] '%s': decode %.2f ms a frame (worst %.2f), pack %.2f ms | "
		     "refused by the codec %" PRIu64 ", coded units lost %" PRIu64,
		     name_of(ctx), (double)stats.decode_mean_ns / 1e6,
		     (double)stats.decode_worst_ns / 1e6, (double)stats.pack_mean_ns / 1e6,
		     stats.frames_dropped_decode, stats.units_lost);
}

/* The audio's half of the session summary, and the handle closed. */
static void close_audio_locked(struct lunalux_source *ctx)
{
	if (!ctx->audio)
		return;
	LlAudioStats stats;
	if (lunalux_audio_receiver_stats(ctx->audio, &stats) == LL_OK)
		blog(LOG_INFO,
		     "[lunalux] '%s': audio session ended: %" PRIu64 " frames to OBS (%" PRIu64
		     " dropped while aligning) | packets %" PRIu64 ", lost %" PRIu64 " in %" PRIu64
		     " gaps, %" PRIu64 " late, %" PRIu64 " dropped by a slow tick | %" PRIu64
		     " frames of silence filled in, %" PRIu64 " restarts | skew %.3f ms over %" PRIu64
		     " measurements",
		     name_of(ctx), ctx->audio_frames_out, ctx->audio_frames_waited,
		     stats.packets_delivered, stats.packets_lost, stats.loss_events,
		     stats.packets_late, stats.packets_dropped_consumer, stats.frames_filled,
		     stats.resyncs, (double)stats.skew_mean_ns / 1e6, stats.skew_samples);
	lunalux_audio_receiver_free(ctx->audio);
	ctx->audio = NULL;
	bfree(ctx->audio_wire);
	ctx->audio_wire = NULL;
}

static void close_audio(struct lunalux_source *ctx)
{
	pthread_mutex_lock(&ctx->audio_lock);
	close_audio_locked(ctx);
	pthread_mutex_unlock(&ctx->audio_lock);
}

/*
 * Open the stream's audio, if it has any. Never a reason the picture does
 * not play: an audio essence this source cannot hear is a sentence in the
 * panel, and the video goes on.
 */
static void open_audio_locked(struct lunalux_source *ctx, LlEngine *engine, const char *sdp,
			      const char *iface)
{
	ctx->audio_started = false;
	ctx->audio_frames_out = 0;
	ctx->audio_frames_waited = 0;
	ctx->show_lag_frames = 0;
	if (!ll_sdp_has_audio(sdp)) {
		if (ctx->mode == LL_MODE_NMOS)
			snprintf(ctx->audio_status, sizeof(ctx->audio_status),
				 "Audio: none routed here.\nRoute a sound to %s/Audio.", name_of(ctx));
		else
			snprintf(ctx->audio_status, sizeof(ctx->audio_status),
				 "Audio: none in this stream.\nThe source is video-only.");
		return;
	}
	LlAudioReceiver *audio = NULL;
	if (lunalux_audio_receiver_open_sdp(engine, sdp, iface, &audio) != LL_OK) {
		snprintf(ctx->audio_status, sizeof(ctx->audio_status),
			 "Audio: this stream has audio, but it would not open.\n%s\n"
			 "The picture is unaffected.",
			 lunalux_last_error());
		blog(LOG_WARNING, "[lunalux] '%s': audio would not open: %s", name_of(ctx),
		     lunalux_last_error());
		return;
	}
	LlAudioInfo info;
	lunalux_audio_receiver_info(audio, &info);
	ctx->audio_wire = bmalloc(sizeof(float) * AUDIO_READ_FRAMES * (info.channels ? info.channels : 1));
	ctx->audio = audio;
	ctx->audio_info = info;
	ctx->audio_opened_ns = os_gettime_ns();
	ctx->audio_status[0] = '\0';
	blog(LOG_INFO,
	     "[lunalux] '%s': audio %" PRIu16 " ch L%" PRIu16 " at %" PRIu32
	     " Hz, %" PRIu32 " sample frames a packet; aligning with the picture",
	     name_of(ctx), info.channels, info.bits, info.sample_rate, info.packet_frames);
}

static void open_audio(struct lunalux_source *ctx, LlEngine *engine, const char *sdp,
		       const char *iface)
{
	pthread_mutex_lock(&ctx->audio_lock);
	open_audio_locked(ctx, engine, sdp, iface);
	pthread_mutex_unlock(&ctx->audio_lock);
}

/*
 * (Re)open the audio from whatever this source is now meant to hear
 * (N-10), leaving the picture alone.
 *
 * In NMOS mode a sound routed to this source's own audio receiver wins: a
 * controller routing it is the operator saying which sound goes with this
 * picture. It is opened joined to the picture's description, because the
 * engine lines the two up only from one description that carries both —
 * an audio-only file has no picture in it, and `note_video` would have
 * nothing to pair against. With no picture routed, the sound plays on its
 * own, placed by when it arrives.
 *
 * With no sound routed, the picture's own description is heard, as OBS-09
 * built it: a pasted SDP, or a stream that carries both essences.
 */
static void reopen_audio(struct lunalux_source *ctx)
{
	close_audio(ctx);
	LlEngine *engine = lunalux_engine();
	if (!engine)
		return;
	const char *iface = (ctx->iface && ctx->iface[0]) ? ctx->iface : NULL;
	const char *video = active_sdp(ctx);
	const char *routed = ctx->mode == LL_MODE_NMOS ? ctx->patched_audio_sdp : NULL;
	char *joined = routed ? ll_sdp_combine(video, routed) : NULL;
	ctx->audio_routed = routed != NULL;
	open_audio(ctx, engine, joined ? joined : routed ? routed : video, iface);
	free(joined);
}

static void close_receiver(struct lunalux_source *ctx)
{
	close_audio(ctx);
	if (!ctx->receiver)
		return;
	log_session_summary(ctx);
	lunalux_receiver_free(ctx->receiver);
	ctx->receiver = NULL;
	ctx->path_report[0] = '\0';
	ctx->fallback[0] = '\0';
	publish_size(ctx);

	/* Blank immediately rather than leaving the last frame frozen on a
	 * source the operator has just reconfigured. */
	obs_source_output_video2(ctx->source, NULL);
	ctx->blanked = true;
}

/*
 * A sentence when the interface this source joins on is probably not the
 * media network, or empty when it is fine. Two cases, both OBS-08 finding 4:
 * no interface at all (the system chooses, which on a two-NIC machine is
 * the management NIC, and BPF cannot be used), and an interface that holds
 * the machine's default route (a media network is an island; the NIC with
 * the gateway is the one that reaches the world). A warning, never a
 * refusal: it is the operator's choice to make, and manual choices are
 * first-class.
 */
static void interface_warning(const char *iface, char *out, size_t len)
{
	out[0] = '\0';
	if (!iface || !iface[0]) {
		snprintf(out, len, "No network interface is set, so the system chooses.\n"
				   "That is often the management network.\n"
				   "Pick the media network below.");
		return;
	}
	if (lunalux_interface_has_default_route(iface))
		snprintf(out, len,
			 "%s has this machine's default route.\n"
			 "That is usually the management network, not the media network.",
			 iface);
}

/* Say it in the log when the interface is chosen — at create, and when it
 * changes — rather than only when a stream opens, so a source that is
 * waiting for a route is already warned about. */
static void log_interface_warning(const struct lunalux_source *ctx)
{
	char note[256];
	interface_warning(ctx->iface, note, sizeof(note));
	if (!note[0])
		return;
	for (char *p = note; *p; p++)
		if (*p == '\n')
			*p = ' ';
	blog(LOG_WARNING, "[lunalux] '%s': %s", name_of(ctx), note);
}

/*
 * Open the picture from the current settings.
 *
 * Every failure path leaves `ctx->receiver` NULL and `ctx->status` a
 * sentence an operator can act on — which is the whole point of the ABI's
 * thread-local error string. Nothing here can crash on a bad SDP: the
 * parse, the config and the socket open are three separate refusals on the
 * Rust side, and each names what was wrong.
 */
static void open_video(struct lunalux_source *ctx)
{
	LlEngine *engine = lunalux_engine();
	if (!engine) {
		set_status(ctx, "The LunaLux engine is not running. See the OBS log.");
		return;
	}
	const char *sdp = active_sdp(ctx);
	if (!sdp || sdp[0] == '\0') {
		if (ctx->mode == LL_MODE_SDP)
			set_status(ctx, "Paste the stream's SDP into the box above.\n"
					"A converter or `lunalux-pattern` will give you one.");
		else
			set_status(ctx, "Waiting for a stream.\n"
					"Route one here from LunaLux Settings' Connections page,\n"
					"or from any NMOS controller.");
		return;
	}

	const char *iface = (ctx->iface && ctx->iface[0]) ? ctx->iface : NULL;
	LlReceiver *receiver = NULL;
	/* OBS-10: compressed or not — the engine reads which from the SDP and
	 * decodes a -22 stream through the codec plugin that answers to it. */
	int rc = lunalux_receiver_open_sdp_with_codecs(engine, sdp, iface, ll_codec_dir(),
						       &receiver);
	if (rc != LL_OK) {
		set_status(ctx, "Could not open the stream.\n%s", lunalux_last_error());
		blog(LOG_WARNING, "[lunalux] '%s': open failed (%d): %s", name_of(ctx), rc,
		     lunalux_last_error());
		return;
	}

	LlStreamInfo info;
	if (lunalux_receiver_info(receiver, &info) != LL_OK) {
		lunalux_receiver_free(receiver);
		set_status(ctx, "The stream opened but would not describe itself.");
		return;
	}

	/*
	 * Two refusals, both after the open rather than before it, because
	 * the engine's own validation is the authority on what the SDP said
	 * and this is only about what *OBS* can be told.
	 */
	if (info.interlaced) {
		lunalux_receiver_free(receiver);
		set_status(ctx, "This stream is interlaced.\n"
				"LunaLux's OBS source carries progressive video only today.");
		blog(LOG_WARNING, "[lunalux] '%s': refusing an interlaced stream", name_of(ctx));
		return;
	}

	char why[384];
	enum video_colorspace colorspace;
	if (!colorspace_for(info.colorimetry, &colorspace, why, sizeof(why))) {
		lunalux_receiver_free(receiver);
		set_status(ctx, "%s", why);
		blog(LOG_WARNING, "[lunalux] '%s': refusing %s: cannot label it to OBS",
		     name_of(ctx), colorimetry_name(info.colorimetry));
		return;
	}

	if (!ll_i210_resize(&ctx->image, info.width, info.height)) {
		lunalux_receiver_free(receiver);
		set_status(ctx, "Could not allocate a %" PRIu32 "x%" PRIu32 " frame buffer.",
			   info.width, info.height);
		return;
	}

	ctx->receiver = receiver;
	ctx->info = info;
	ctx->colorspace = colorspace;
	ctx->frames_out = 0;
	ctx->frames_skipped = 0;
	ctx->last_frame_ns = os_gettime_ns();
	ctx->blanked = false;
	ctx->since = time(NULL);
	publish_size(ctx);

	/*
	 * Which receive path was selected is not a detail on Darwin: BPF and
	 * the socket path are the difference between a clean 1080p60 and
	 * half of it (ADR 0012). A plugin inherits its *host's* entitlements
	 * rather than its own app's, so the answer inside OBS is not
	 * knowable in advance — it has to be read and reported, which is why
	 * the ABI carries it at all.
	 */
	char *path = lunalux_receiver_receive_path(receiver);
	if (path) {
		snprintf(ctx->path_report, sizeof(ctx->path_report), "%s", path);
		lunalux_string_free(path);
	}
	/* R-40: and when that is the socket fallback, the Status line says so
	 * in red — the log line alone went unread at the bench while a source
	 * lost 84% of its packets. */
	char *fallback = lunalux_receiver_capture_fallback(receiver);
	snprintf(ctx->fallback, sizeof(ctx->fallback), "%s", fallback ? fallback : "");
	lunalux_string_free(fallback);
	if (ctx->fallback[0])
		blog(LOG_WARNING, "[lunalux] '%s': on the socket fallback: %s", name_of(ctx),
		     ctx->fallback);
	/* OBS-10: the source says which it is receiving. Two streams that look
	 * the same once decoded are not the same stream: one cost 3 Gbit/s and
	 * no GPU, the other a tenth of that and a decode every frame. */
	char *essence = lunalux_receiver_essence(receiver);
	snprintf(ctx->essence, sizeof(ctx->essence), "%s",
		 essence ? essence : "ST 2110-20, uncompressed");
	lunalux_string_free(essence);

	set_status(ctx,
		   "Receiving %" PRIu32 "x%" PRIu32 " @ %" PRIu32 "/%" PRIu32 ", %s, on %s.\n%s.\n%s%s",
		   info.width, info.height, info.fps_num, info.fps_den,
		   colorimetry_name(info.colorimetry), iface ? iface : "the system's choice",
		   ctx->essence, ctx->path_report,
		   ctx->mode == LL_MODE_NMOS ? "\nRouted here by a controller." : "");
	blog(LOG_INFO,
	     "[lunalux] '%s': receiving %" PRIu32 "x%" PRIu32 " @ %" PRIu32 "/%" PRIu32
	     " %s on %s — %s — receive path: %s",
	     name_of(ctx), info.width, info.height, info.fps_num, info.fps_den,
	     colorimetry_name(info.colorimetry), iface ? iface : "the default interface",
	     ctx->essence, ctx->path_report);
}

/*
 * (Re)open the picture and the sound from the current settings. The sound
 * opens whether or not the picture did: a routed sound is heard with no
 * picture routed, and a picture this source refuses is not a reason to
 * stay silent.
 */
static void open_receiver(struct lunalux_source *ctx)
{
	close_receiver(ctx);
	open_video(ctx);
	reopen_audio(ctx);
}

/* ------------------------------------------------------------------ */
/* The tick                                                            */
/* ------------------------------------------------------------------ */

/*
 * Take whatever a controller is now asking of this source, and make it so.
 *
 * A *state*, not an event (ADR 0022): three cases, each reconciled against
 * what this source is actually doing, so that a message lost to a Bench
 * restart costs a resync and never a wrong picture.
 *
 *   receiving + a stream description  -> show that stream
 *   receiving + no description        -> say why not; tell the node
 *   not receiving                     -> give the controller's stream back,
 *                                        and fall back to the pasted one
 *
 * The last case checks `patched_sdp` first, and that check is load-bearing:
 * a fresh attachment resyncs by reading the node's own view, which for a
 * source nobody has routed to says "not receiving". Acting on that blindly
 * would stop a stream the operator had pasted in, which is the one thing
 * the manual path must never suffer for the automatic one existing.
 *
 * Called from the tick — the only regular callback an async source gets —
 * so it must be cheap when there is nothing to do, which `LL_AGAIN` makes
 * it. Opening a receiver here costs the milliseconds a socket and a group
 * join cost, on the same thread an `update` would have done it on.
 */
static void pump_node(struct lunalux_source *ctx)
{
	if (!ctx->nmos_key || !lunalux_node() || !ctx->on_node)
		return;

	LlNodeChange change;
	if (lunalux_node_take_change(lunalux_node(), ctx->nmos_key, &change) != LL_OK)
		return;

	if (change.receiving && change.sdp && change.sdp[0]) {
		if (!ctx->patched_sdp || strcmp(ctx->patched_sdp, change.sdp) != 0) {
			bfree(ctx->patched_sdp);
			ctx->patched_sdp = bstrdup(change.sdp);
			blog(LOG_INFO, "[lunalux] '%s': a controller routed %s here", name_of(ctx),
			     change.group ? change.group : "a stream");
			open_receiver(ctx);
			if (!ctx->receiver) {
				/* The node must not go on saying this machine is
				 * receiving something it could not open. */
				lunalux_node_receiver_closed(lunalux_node(), ctx->nmos_key);
			}
			obs_source_update_properties(ctx->source);
		}
	} else if (change.receiving) {
		/* Transport parameters with no stream description: enough to
		 * join a group, not enough to decode a picture. The same real
		 * limitation Bench's own viewer slots report, said plainly
		 * rather than shown as a black rectangle. */
		lunalux_node_receiver_closed(lunalux_node(), ctx->nmos_key);
		set_status(ctx, "A controller routed a stream here, but sent no stream "
				"description.\nLunaLux cannot tell what shape the picture "
				"is.\nRoute it from a controller that sends the SDP,\n"
				"or switch to SDP and paste one.");
		obs_source_update_properties(ctx->source);
	} else if (ctx->patched_sdp) {
		/* Unrouted: back to waiting for one. */
		bfree(ctx->patched_sdp);
		ctx->patched_sdp = NULL;
		blog(LOG_INFO, "[lunalux] '%s': a controller unrouted this source", name_of(ctx));
		open_receiver(ctx);
		obs_source_update_properties(ctx->source);
	}

	lunalux_node_change_release(&change);
}

/*
 * The sound's half of `pump_node` (N-10): the same three states, reconciled
 * the same way, against the sound's own receiver. A change here reopens the
 * audio only — the picture carries on untouched.
 */
static void pump_node_audio(struct lunalux_source *ctx)
{
	if (!ctx->audio_key || !lunalux_node() || !ctx->on_node)
		return;

	LlNodeChange change;
	if (lunalux_node_take_change(lunalux_node(), ctx->audio_key, &change) != LL_OK)
		return;

	if (change.receiving && change.sdp && change.sdp[0]) {
		if (!ctx->patched_audio_sdp || strcmp(ctx->patched_audio_sdp, change.sdp) != 0) {
			bfree(ctx->patched_audio_sdp);
			ctx->patched_audio_sdp = bstrdup(change.sdp);
			blog(LOG_INFO, "[lunalux] '%s': a controller routed sound (%s) here",
			     name_of(ctx), change.group ? change.group : "a stream");
			reopen_audio(ctx);
			if (!ctx->audio)
				lunalux_node_receiver_closed(lunalux_node(), ctx->audio_key);
			obs_source_update_properties(ctx->source);
		}
	} else if (change.receiving) {
		/* As for the picture: a group with no description says nothing
		 * of the channels or the sample format. */
		lunalux_node_receiver_closed(lunalux_node(), ctx->audio_key);
		snprintf(ctx->audio_status, sizeof(ctx->audio_status),
			 "Audio: a controller routed sound here with no stream description.\n"
			 "Route it from a controller that sends the SDP.");
		obs_source_update_properties(ctx->source);
	} else if (ctx->patched_audio_sdp) {
		bfree(ctx->patched_audio_sdp);
		ctx->patched_audio_sdp = NULL;
		blog(LOG_INFO, "[lunalux] '%s': a controller unrouted this source's sound",
		     name_of(ctx));
		reopen_audio(ctx);
		obs_source_update_properties(ctx->source);
	}

	lunalux_node_change_release(&change);
}

/*
 * Notice when the node's answer about this source changes, and show it.
 *
 * The node client keeps trying by itself — every two seconds while there is
 * no node, and again after one goes away — so a source registers as soon
 * as a current Bench is running, with no OBS restart. What was missing
 * (OBS-08 finding 2) was the operator *seeing* that: the panel said what
 * was true when it opened, and nothing was logged. Once a second, cheaply;
 * a change is one log line and a redraw of any open panel.
 */
static void watch_presence(struct lunalux_source *ctx)
{
	if (!ctx->on_node || !lunalux_node() ||
	    !ll_presence_watch_due(&ctx->presence, os_gettime_ns()))
		return;
	int32_t attached = 0;
	char *note = lunalux_node_presence(lunalux_node(), &attached);
	if (note && ll_presence_watch_changed(&ctx->presence, attached != 0, note)) {
		char line[512];
		snprintf(line, sizeof(line), "%s", note);
		for (char *p = line; *p; p++)
			if (*p == '\n')
				*p = ' ';
		blog(LOG_INFO, "[lunalux] '%s': %s", name_of(ctx), line);
		obs_source_update_properties(ctx->source);
	}
	lunalux_string_free(note);
}

/*
 * OBS-19: the stamp a run of audio goes to OBS with — on OBS's own clock,
 * at the moment the picture of the same instant is shown.
 *
 * `present_ns` is on the engine's clock: the first-packet arrival of the
 * video made at the same instant. Until OBS-19 it went to libobs as it
 * was. A stamp that far from `os_gettime_ns` is not one libobs can use
 * directly, so libobs placed the first block at the moment it was handed
 * over and every later one contiguous with it — with no slack at all.
 * Whenever this source was a little late for one of libobs's 21.3 ms mix
 * ticks, the sound slipped a whole tick, and stayed slipped: +21 and
 * +43 ms steps against the picture within half a minute, measured on the
 * wire and inside OBS (OBS-09's seven-second recording ended first).
 *
 * On OBS's clock, within two seconds of its own, libobs uses a stamp as it
 * is. And stamped for when its picture is *shown* — reassembly and the
 * wait for the render tick after the first packet, `show_lag_ns` — the
 * sound sits on its picture in OBS's timeline and reaches libobs before
 * its own moment rather than after it.
 */
static uint64_t audio_stamp(const struct lunalux_source *ctx, int64_t present_ns, bool unpaired)
{
	if (!ctx->have_engine_offset)
		return (uint64_t)present_ns;
	int64_t at = present_ns + ctx->engine_offset_ns;
	if (!unpaired && ctx->show_lag_frames)
		at += ctx->show_lag_ns;
	return at > 0 ? (uint64_t)at : (uint64_t)present_ns;
}

/*
 * Hand OBS every run of audio that is waiting (OBS-09; see the top of this
 * file). Runs after the picture on the same tick, so the pairing has heard
 * about the frame just shown.
 */
static void pump_audio(struct lunalux_source *ctx)
{
	if (!ctx->audio || !ctx->audio_wire)
		return;
	uint16_t heard = 0;
	const uint16_t first =
		lunalux_audio_pair_first(ctx->audio_info.channels, ctx->audio_pair, &heard);
	for (;;) {
		LlAudioRead run;
		int rc = lunalux_audio_receiver_read(ctx->audio, ctx->audio_wire, AUDIO_READ_FRAMES,
						     ctx->audio_info.channels, &run);
		if (rc != LL_OK) {
			if (rc != LL_AGAIN)
				blog(LOG_WARNING, "[lunalux] '%s': audio read failed: %s",
				     name_of(ctx), lunalux_last_error());
			return;
		}
		const bool unpaired = run.alignment == LlAvAlignment_Unpaired;
		if (!ctx->audio_started) {
			/* A sound with no picture in its description has nothing
			 * to wait for (N-10: routed with no picture). OBS-19: one
			 * with a picture also waits for when that picture is
			 * shown, which takes the clock offset and a few frames. */
			const bool measured = run.alignment == LlAvAlignment_Measured;
			const uint64_t waited = os_gettime_ns() - ctx->audio_opened_ns;
			const bool shown_known = ctx->have_engine_offset &&
						 ctx->show_lag_frames >= SHOW_LAG_SETTLE_FRAMES;
			if (!unpaired && (!ll_audio_may_start(measured, waited) ||
					  (!shown_known && waited < LL_AUDIO_ALIGN_WAIT_NS))) {
				ctx->audio_frames_waited += run.frames;
				continue;
			}
			ctx->audio_started = true;
			blog(LOG_INFO, "[lunalux] '%s': audio starts, %s; stamped on OBS's clock %s",
			     name_of(ctx),
			     unpaired   ? "on its own — there is no picture to align it with"
			     : measured ? "aligned to the picture by measurement"
					: "aligned by what the stream declares — nothing was measured "
					  "in two seconds",
			     !ctx->have_engine_offset ? "— not: the engine's clock could not be read"
			     : unpaired || !ctx->show_lag_frames
				     ? "at its own instant"
				     : "for when its picture is shown");
			if (!unpaired && ctx->show_lag_frames)
				blog(LOG_INFO,
				     "[lunalux] '%s': the picture is shown %.1f ms after its first "
				     "packet arrives, and the sound is stamped for then",
				     name_of(ctx), (double)ctx->show_lag_ns / 1e6);
		}
		lunalux_take_audio_channels(ctx->audio_wire, ctx->audio_heard, run.frames,
					    ctx->audio_info.channels, first, heard);
		struct obs_source_audio out = {0};
		out.data[0] = (const uint8_t *)ctx->audio_heard;
		out.frames = (uint32_t)run.frames;
		out.speakers = heard == 1 ? SPEAKERS_MONO : SPEAKERS_STEREO;
		out.format = AUDIO_FORMAT_FLOAT;
		out.samples_per_sec = run.sample_rate;
		out.timestamp = audio_stamp(ctx, run.present_ns, unpaired);
		obs_source_output_audio(ctx->source, &out);
		ctx->audio_frames_out += run.frames;
	}
}

static void tick_video(struct lunalux_source *ctx);

/*
 * N-13: what this source is getting, told to the machine's node on every
 * tick — its receiver's counters, or NULL when it shows nothing. The
 * engine reports it once a second, so a controller judges NO SIGNAL from
 * the frames that arrived here rather than from the sender's word: a
 * source patched to a live sender that gets nothing reads no signal, not
 * "receiving". Only in NMOS mode — a source nothing can route to has
 * nobody to tell. Cheap: a lock and a few counter reads, no socket.
 *
 * N-14: the sound reports the same way, under its own `<nmos_key>-audio`
 * key (N-10), through the engine's audio twin of this entry point —
 * `ctx->audio` is NULL whenever no sound is routed, which the engine
 * reports as no signal rather than this source omitting the key.
 */
static void report_to_node(struct lunalux_source *ctx)
{
	if (!ctx->nmos_key || !lunalux_node() || !ctx->on_node)
		return;
	lunalux_node_receiver_report(lunalux_node(), ctx->nmos_key, ctx->receiver);
	lunalux_node_receiver_report_audio(lunalux_node(), ctx->audio_key, ctx->audio);
}

/* LAT-02: see SOURCE_PULL_ON_TICK_ENV. */
static void pull_picture(void *data, float seconds)
{
	UNUSED_PARAMETER(seconds);
	struct lunalux_source *ctx = data;
	if (ctx->receiver)
		tick_video(ctx);
}

static void lunalux_source_tick(void *data, float seconds)
{
	UNUSED_PARAMETER(seconds);
	struct lunalux_source *ctx = data;

	/* Before the receiver check, not after: a source showing nothing is
	 * exactly the one a controller is most likely to be routing to. */
	pump_node(ctx);
	pump_node_audio(ctx);
	report_to_node(ctx);
	watch_presence(ctx);
	if (ctx->redraw_due) {
		ctx->redraw_due = false;
		obs_source_update_properties(ctx->source);
	}

	/* The picture was pulled already, ahead of this render
	 * (`pull_picture`), unless this is the comparison run. The sound is
	 * pumped by its own thread (OBS-19, `audio_thread`). */
	if (ctx->receiver && !ctx->pull_early)
		tick_video(ctx);
}

/* OBS-19: see `audio_lock`. Also pumps a sound routed with no picture
 * (N-10). */
static void *audio_thread(void *data)
{
	struct lunalux_source *ctx = data;
	os_set_thread_name("lunalux: source audio");
	while (!ctx->audio_thread_stop) {
		pthread_mutex_lock(&ctx->audio_lock);
		pump_audio(ctx);
		pthread_mutex_unlock(&ctx->audio_lock);
		os_sleep_ms(AUDIO_PUMP_MS);
	}
	return NULL;
}

/*
 * TOOL-08: this source's `stages` record for the run log — what the last
 * second cost, on the graphics thread once a second. With no log open the
 * engine's call is one load; the window moves on regardless, so the first
 * record after logging is switched on is a second, not the run.
 */
static void log_stages(struct lunalux_source *ctx, const LlReceiverStats *stats)
{
	const struct ll_source_meters now = {
		.receive = ctx->run_receive,
		.compressed = stats->compressed != 0,
		.frames_delivered = stats->frames_completed + stats->frames_damaged,
		.decode_wait_mean_ns = stats->decode_wait_mean_ns,
		.decode_mean_ns = stats->decode_mean_ns,
	};
	struct ll_stages record;
	ll_source_stages(&ctx->run_window, &now, &record);
	if (!record.n)
		return;
	const double frame_ms =
		ctx->info.fps_num ? 1000.0 * ctx->info.fps_den / ctx->info.fps_num : 0.0;
	lunalux_log_stages(name_of(ctx), frame_ms, record.names, record.ms, record.n);
}

/*
 * LAT-02: the frame just handed to OBS, noted by its latency-pattern
 * counter (`latency-trace.h`) with when its first packet arrived — on OBS's
 * clock, through the engine-clock offset this keeps — and when OBS was
 * given it. Once a second, the offset is read again and the receiver's own
 * figures are noted. A frame without the strip costs the read and nothing
 * else.
 */
static void trace_frame(struct lunalux_source *ctx, int64_t arrival_ns)
{
	const uint64_t pushed_ns = os_gettime_ns();
	if (pushed_ns >= ctx->trace_due_ns) {
		ctx->trace_due_ns = pushed_ns + 1000000000ULL;
		LlEngine *engine = lunalux_engine();
		int64_t engine_now = 0;
		const uint64_t before = os_gettime_ns();
		if (engine && lunalux_engine_now_ns(engine, &engine_now) == LL_OK) {
			const uint64_t after = os_gettime_ns();
			pthread_mutex_lock(&ctx->audio_lock);
			ctx->engine_offset_ns = (int64_t)(before + (after - before) / 2) - engine_now;
			ctx->have_engine_offset = true;
			pthread_mutex_unlock(&ctx->audio_lock);
		}
		LlReceiverStats stats;
		if (lunalux_receiver_stats(ctx->receiver, &stats) == LL_OK) {
			const struct ll_trace_receive receive = {
				.compressed = stats.compressed != 0,
				.latency_mean_ns = stats.latency_mean_ns,
				.decode_wait_mean_ns = stats.decode_wait_mean_ns,
				.decode_mean_ns = stats.decode_mean_ns,
				.pack_mean_ns = stats.pack_mean_ns,
			};
			ll_trace_source_receive(&receive);
			log_stages(ctx, &stats);
		}
	}
	/* OBS-19: when this picture is shown, against its first packet. */
	pthread_mutex_lock(&ctx->audio_lock);
	if (ctx->have_engine_offset) {
		const int64_t lag = (int64_t)pushed_ns - (arrival_ns + ctx->engine_offset_ns);
		if (lag >= 0 && lag < SHOW_LAG_MAX_NS) {
			ctx->run_receive.frames++;
			ctx->run_receive.total_ns += (uint64_t)lag;
			if (ctx->show_lag_frames == 0)
				ctx->show_lag_ns = lag;
			else
				ctx->show_lag_ns += (lag - ctx->show_lag_ns) / SHOW_LAG_SMOOTHING;
			ctx->show_lag_frames++;
		}
	}
	pthread_mutex_unlock(&ctx->audio_lock);
	uint32_t counter;
	if (!ll_strip_read(ctx->image.plane[0], ctx->image.linesize[0], ctx->image.width,
			   ctx->image.height, LL_STRIP_U16_10BIT, &counter))
		return;
	const int64_t first_packet = ctx->have_engine_offset ? arrival_ns + ctx->engine_offset_ns
							      : 0;
	ll_trace_source_frame(counter, first_packet > 0 ? (uint64_t)first_packet : 0, pushed_ns);
}

static void tick_video(struct lunalux_source *ctx)
{
	LlVideoFrame frame;
	size_t skipped = 0;
	int rc = lunalux_receiver_try_recv_latest(ctx->receiver, &frame, &skipped);

	if (rc != LL_OK) {
		/*
		 * LL_AGAIN is the ordinary case whenever the tick runs faster
		 * than the stream, and means nothing on its own. A *run* of
		 * it does: blank the source so a dead stream cannot masquerade
		 * as a frozen picture.
		 */
		if (!ctx->blanked && os_gettime_ns() - ctx->last_frame_ns > NO_SIGNAL_NS) {
			obs_source_output_video2(ctx->source, NULL);
			ctx->blanked = true;
			/* Since the last frame, which was NO_SIGNAL_NS ago. */
			ctx->since = time(NULL) - (time_t)(NO_SIGNAL_NS / 1000000000ULL);
			blog(LOG_INFO, "[lunalux] '%s': no frames for %.0f s — blanking",
			     name_of(ctx), (double)NO_SIGNAL_NS / 1e9);
			obs_source_update_properties(ctx->source);
		}
		return;
	}

	ctx->frames_skipped += skipped;

	/* The pairing is told about every frame this source shows, with the
	 * two numbers it needs — whole or not, because the first packet's
	 * arrival is what the stamp below is, either way. */
	pthread_mutex_lock(&ctx->audio_lock);
	if (ctx->audio)
		lunalux_audio_receiver_note_video(ctx->audio, frame.rtp_time, frame.arrival_ns);
	pthread_mutex_unlock(&ctx->audio_lock);

	/*
	 * Geometry can change under us only if the stream did, which the
	 * engine would have declined; this is the belt to that braces, and
	 * it is cheap. A mismatch is dropped rather than written past the
	 * end of a buffer sized for something else.
	 */
	if (frame.width != ctx->image.width || frame.height != ctx->image.height) {
		lunalux_video_frame_release(&frame);
		return;
	}

	if (!ll_i210_unpack_pgroups(&ctx->image, frame.data, frame.len, frame.row_bytes)) {
		lunalux_video_frame_release(&frame);
		return;
	}

	struct obs_source_frame2 out = {0};
	out.width = frame.width;
	out.height = frame.height;
	out.format = VIDEO_FORMAT_I210;
	/* ST 2110-20 is narrow range, always. */
	out.range = VIDEO_RANGE_PARTIAL;
	out.trc = VIDEO_TRC_DEFAULT;
	out.flip = false;
	/*
	 * The frame's own arrival stamp, not the tick's. libobs anchors an
	 * async source's first timestamp against its own clock and paces the
	 * rest by the deltas between them, so what matters is that these
	 * come from one monotonic clock at the stream's spacing — which is
	 * exactly what the engine stamps them with, and is strictly better
	 * than the tick, whose spacing is OBS's rate rather than the
	 * stream's.
	 */
	out.timestamp = (uint64_t)frame.arrival_ns;

	for (size_t i = 0; i < 3; i++) {
		out.data[i] = ctx->image.plane[i];
		out.linesize[i] = ctx->image.linesize[i];
	}

	video_format_get_parameters_for_format(ctx->colorspace, out.range, out.format,
					       out.color_matrix, out.color_range_min,
					       out.color_range_max);

	/* libobs copies the frame into its own async cache, so the image
	 * buffer is reusable the moment this returns. */
	obs_source_output_video2(ctx->source, &out);
	trace_frame(ctx, frame.arrival_ns);

	/* The first frame of a stream, or the first since it went: the
	 * Status line changes, and this is the size to remember. */
	const bool arrived = ctx->frames_out == 0 || ctx->blanked;
	ctx->frames_out++;
	ctx->last_frame_ns = os_gettime_ns();
	ctx->blanked = false;
	if (arrived) {
		ctx->since = time(NULL);
		ctx->last_width = frame.width;
		ctx->last_height = frame.height;
		obs_source_update_properties(ctx->source);
	}

	lunalux_video_frame_release(&frame);
}

/* ------------------------------------------------------------------ */
/* Lifecycle                                                           */
/* ------------------------------------------------------------------ */

static const char *lunalux_source_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Source.Name");
}

/* The mode the settings say, including for a source saved before there was
 * one (see `ll_source_mode_of`). */
static enum ll_source_mode mode_in(obs_data_t *settings)
{
	return ll_source_mode_of(obs_data_has_user_value(settings, S_MODE)
					 ? obs_data_get_string(settings, S_MODE)
					 : NULL,
				 obs_data_get_string(settings, S_SDP));
}

static void settings_to_context(struct lunalux_source *ctx, obs_data_t *settings)
{
	bfree(ctx->sdp);
	bfree(ctx->iface);
	ctx->mode = mode_in(settings);
	ctx->sdp = bstrdup(obs_data_get_string(settings, S_SDP));
	/* The resolved kernel name, not the raw setting: the same editable
	 * combo bug as the output (OBS-FIX-01) — a picked entry round-trips
	 * through settings as its whole decorated label. */
	char iface_scratch[64];
	ctx->iface = bstrdup(lunalux_normalize_interface(obs_data_get_string(settings, S_INTERFACE),
							 iface_scratch, sizeof(iface_scratch)));
	ctx->audio_pair = (int)obs_data_get_int(settings, S_AUDIO_PAIR);
}

static void *lunalux_source_create(obs_data_t *settings, obs_source_t *source)
{
	struct lunalux_source *ctx = bzalloc(sizeof(struct lunalux_source));
	ctx->source = source;
	pthread_mutex_init(&ctx->audio_lock, NULL);
	/* A source saved before OBS-08 has no mode. Write down the one it was
	 * effectively in, so the switch shows it and nothing changes under
	 * the operator. */
	if (!obs_data_has_user_value(settings, S_MODE))
		obs_data_set_string(settings, S_MODE,
				    mode_in(settings) == LL_MODE_SDP ? LL_MODE_SDP_VALUE
								     : LL_MODE_NMOS_VALUE);
	settings_to_context(ctx, settings);
	log_interface_warning(ctx);
	/* OBS-14: the size the last stream gave it, so it can be placed before
	 * one arrives; and Details closed, as every panel opens. */
	ctx->last_width = (uint32_t)obs_data_get_int(settings, S_LAST_WIDTH);
	ctx->last_height = (uint32_t)obs_data_get_int(settings, S_LAST_HEIGHT);
	publish_size(ctx);
	obs_data_erase(settings, LL_DETAILS_KEY);

	/* LAT-02: the newest frame each tick, not a schedule. See the define. */
	const char *buffered = getenv(SOURCE_BUFFERED_ENV);
	if (buffered && *buffered && strcmp(buffered, "0") != 0)
		blog(LOG_WARNING, "[lunalux] TEST: this source keeps libobs's buffered playout (%s).",
		     SOURCE_BUFFERED_ENV);
	else
		obs_source_set_async_unbuffered(source, true);
	const char *late_pull = getenv(SOURCE_PULL_ON_TICK_ENV);
	ctx->pull_early = !(late_pull && *late_pull && strcmp(late_pull, "0") != 0);
	if (ctx->pull_early)
		obs_add_tick_callback(pull_picture, ctx);
	else
		blog(LOG_WARNING, "[lunalux] TEST: this source pulls its picture in video_tick (%s).",
		     SOURCE_PULL_ON_TICK_ENV);

	/*
	 * Identity first, then the name. OBS has given this source both by
	 * the time `create` runs, and the uuid is the one thing about it
	 * that survives a rename, a restart and a scene-collection reload —
	 * which is exactly what an NMOS resource key has to be.
	 */
	ctx->nmos_key = bstrdup(obs_source_get_uuid(source));
	if (ctx->nmos_key) {
		char audio_key[128];
		snprintf(audio_key, sizeof(audio_key), "%s-audio", ctx->nmos_key);
		ctx->audio_key = bstrdup(audio_key);
	}
	register_with_node(ctx, obs_source_get_name(source));
	signal_handler_connect(obs_source_get_signal_handler(source), "rename", on_rename, ctx);

	open_receiver(ctx);
	ctx->audio_thread_started = pthread_create(&ctx->audio_thread, NULL, audio_thread, ctx) == 0;
	if (!ctx->audio_thread_started)
		blog(LOG_WARNING, "[lunalux] '%s': the sound's thread would not start; it is silent",
		     name_of(ctx));
	return ctx;
}

static void lunalux_source_destroy(void *data)
{
	struct lunalux_source *ctx = data;
	/* First: libobs holds its tick-callback lock while it calls them, so
	 * once this returns no pull is running and none will start. */
	if (ctx->pull_early)
		obs_remove_tick_callback(pull_picture, ctx);
	/* OBS-19: and the sound's thread, before anything it reads goes. */
	if (ctx->audio_thread_started) {
		ctx->audio_thread_stop = true;
		pthread_join(ctx->audio_thread, NULL);
		ctx->audio_thread_started = false;
	}
	signal_handler_disconnect(obs_source_get_signal_handler(ctx->source), "rename", on_rename,
				  ctx);
	/*
	 * Off the node now rather than in thirty seconds. An OBS source is an
	 * application's resource, not a standing offer by the machine, so one
	 * that is gone stops being somewhere a controller can route to (ADR
	 * 0022 §5). Its identity is kept either way.
	 *
	 * Which way it goes is N-08 (ADR 0022 addendum §3). OBS quitting, or
	 * closing this scene collection, is the source *leaving*: the node
	 * keeps a controller's route, and the same source next launch — or
	 * this collection opened again — comes back with its picture. The
	 * operator deleting it is a *removal*, and the route is forgotten.
	 */
	if (ctx->nmos_key && lunalux_node() && ctx->on_node) {
		if (lunalux_scenes_leaving()) {
			blog(LOG_INFO,
			     "[lunalux] '%s': off the node while OBS closes its scenes; "
			     "a controller's route to it is kept",
			     name_of(ctx));
			lunalux_node_leave(lunalux_node(), ctx->nmos_key);
			lunalux_node_leave(lunalux_node(), ctx->audio_key);
		} else {
			blog(LOG_INFO,
			     "[lunalux] '%s': deleted, so it is off the node and "
			     "a controller's route to it is forgotten",
			     name_of(ctx));
			lunalux_node_remove(lunalux_node(), ctx->nmos_key);
			lunalux_node_remove(lunalux_node(), ctx->audio_key);
		}
	}

	close_receiver(ctx);
	ll_i210_free(&ctx->image);
	bfree(ctx->nmos_key);
	bfree(ctx->audio_key);
	bfree(ctx->patched_sdp);
	bfree(ctx->patched_audio_sdp);
	bfree(ctx->sdp);
	bfree(ctx->iface);
	pthread_mutex_destroy(&ctx->audio_lock);
	bfree(ctx);
}

static bool same_string(const char *a, const char *b)
{
	return strcmp(a ? a : "", b ? b : "") == 0;
}

static void lunalux_source_update(void *data, obs_data_t *settings)
{
	struct lunalux_source *ctx = data;
	enum ll_source_mode mode = mode_in(settings);
	const char *sdp = obs_data_get_string(settings, S_SDP);
	/* Normalized the same way `ctx->iface` is (below), or every call here
	 * would compare a decorated label against the kernel name already
	 * resolved into `ctx->iface` and see a "change" that never happened —
	 * reopening the receiver, and the group with it, on every unrelated
	 * settings update. */
	char iface_scratch[64];
	const char *iface = lunalux_normalize_interface(obs_data_get_string(settings, S_INTERFACE),
							iface_scratch, sizeof(iface_scratch));

	/*
	 * OBS calls `update` for any settings change, and reopening a
	 * working receiver costs a group leave, a rejoin and a second of
	 * black. Only the settings that define the stream trigger one — and
	 * in NMOS mode the SDP box is hidden and not one of them.
	 */
	/* Which pair OBS hears is not the stream: it takes effect on the next
	 * tick, with nothing reopened. */
	ctx->audio_pair = (int)obs_data_get_int(settings, S_AUDIO_PAIR);

	bool same_stream = mode == ctx->mode &&
			   (mode == LL_MODE_NMOS || same_string(ctx->sdp, sdp)) &&
			   same_string(ctx->iface, iface);
	/* The sound alone counts as playing: a settings change that is not
	 * the stream must not reopen a sound routed with no picture. */
	if ((ctx->receiver || ctx->audio) && same_stream)
		return;

	/* Leaving NMOS mode lets go of whatever a controller had routed. */
	if (mode != LL_MODE_NMOS) {
		bfree(ctx->patched_sdp);
		ctx->patched_sdp = NULL;
		bfree(ctx->patched_audio_sdp);
		ctx->patched_audio_sdp = NULL;
	}

	bool iface_changed = !same_string(ctx->iface, iface);
	settings_to_context(ctx, settings);
	if (iface_changed)
		log_interface_warning(ctx);
	/* The mode decides whether this source is on the node, and the
	 * interface is part of what it offers a controller, so either change
	 * is re-registered as well as reopened. */
	register_with_node(ctx, obs_source_get_name(ctx->source));
	open_receiver(ctx);
}

/* ------------------------------------------------------------------ */
/* Properties — NMOS or SDP, the interface, and what is happening      */
/* ------------------------------------------------------------------ */

/*
 * What a source OBS has just made starts with — and a fresh source's
 * defaults have to be a *working* configuration, because every test before
 * OBS-08 used a configured one and the unconfigured one was the one that
 * failed.
 *
 * NMOS, because being routed is the normal way a source gets its stream.
 * And the machine's media interface, the same choice Bench makes: the NIC
 * its Settings page named, else the route-free one (LX-03). Never "let the
 * system choose", which joins on the management NIC of a two-NIC machine.
 * A default only fills what a source has not saved, so an interface an
 * operator picked — "let the system choose" included — is kept.
 */
static void lunalux_source_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, S_MODE, LL_MODE_NMOS_VALUE);
	obs_data_set_default_string(settings, S_SDP, "");
	obs_data_set_default_int(settings, S_AUDIO_PAIR, 1);
	char *media = lunalux_media_interface();
	obs_data_set_default_string(settings, S_INTERFACE, media ? media : "");
	if (!media)
		blog(LOG_WARNING, "[lunalux] no media interface for a new source: %s",
		     lunalux_last_error());
	lunalux_string_free(media);
}

/*
 * Show the SDP box only in SDP mode: one choice, and below it only what that
 * choice uses. Whether NMOS mode is on the node is on the Where line.
 */
static bool mode_modified(obs_properties_t *props, obs_property_t *property,
			  obs_data_t *settings)
{
	UNUSED_PARAMETER(property);
	bool sdp = mode_in(settings) == LL_MODE_SDP;
	obs_property_set_visible(obs_properties_get(props, S_SDP), sdp);
	obs_property_set_visible(obs_properties_get(props, "sdp_note"), sdp);
	return true;
}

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
 * Fill the interface list from the host's own interfaces, plus the
 * kernel's-choice entry.
 *
 * Every interface is listed and each is described the way Bench's Settings
 * picker describes it — `en5 — 10.0.0.100 · MTU 9000 · up` — because `en5`
 * on its own does not answer the question the operator is actually asking,
 * which is which of these is the media network (N-02, and R-26 before it).
 * The two pickers share one sentence, built in the engine; the only thing
 * written twice is this label, and it is written the same way in both.
 *
 * An interface that cannot carry media — no address, no carrier, no
 * multicast — stays in the list and is marked. Hiding it sends whoever is
 * looking for it hunting for a NIC that "isn't there"; showing it marked
 * answers them.
 *
 * The list is `OBS_COMBO_TYPE_EDITABLE` on purpose: an operator can type an
 * interface the enumeration did not offer, or an IPv4 address instead of a
 * name. Manual paths are first-class in this project, not a fallback for
 * when the automatic thing fails.
 */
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

		/* name, usable, addresses, MTU, link, note — see lunalux.h.
		 * The three in the middle are the same facts the note spells
		 * out in words, and the words are what a dropdown row has
		 * room for. */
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

static bool reconnect_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	struct lunalux_source *ctx = data;
	/* `get_properties` is also reachable with no instance behind it —
	 * `obs_get_source_properties()` builds the panel from the source *type*
	 * to populate the add-source dialog. There is nothing to reconnect
	 * then. */
	if (!ctx)
		return false;
	open_receiver(ctx);
	/* true redraws the panel, so the status text below shows what just
	 * happened rather than what happened last time. */
	return true;
}

/* Which channels OBS hears of the essence, as a person says it. */
static void hearing_text(const struct lunalux_source *ctx, char *out, size_t len)
{
	const LlAudioInfo *info = &ctx->audio_info;
	uint16_t heard = 0;
	const uint16_t first = lunalux_audio_pair_first(info->channels, ctx->audio_pair, &heard);
	if (heard == 1)
		snprintf(out, len, "heard as mono");
	else if (ctx->audio_pair >= 1 && first + 1 != (uint16_t)ctx->audio_pair && info->channels > 2)
		snprintf(out, len, "hearing %u–%u (the stream has no %d–%d)", first + 1, first + 2,
			 ctx->audio_pair, ctx->audio_pair + 1);
	else
		snprintf(out, len, "hearing %u–%u", first + 1, first + 2);
}

/*
 * The panel's audio paragraph: what the essence is, which pair OBS hears,
 * whether it is in step with the picture and on what evidence, and what was
 * lost. Short lines — it sits under the video's.
 */
static void audio_summary(const struct lunalux_source *ctx, char *out, size_t len)
{
	if (!ctx->audio) {
		snprintf(out, len, "%s", ctx->audio_status[0] ? ctx->audio_status : "Audio: none.");
		return;
	}
	const LlAudioInfo *info = &ctx->audio_info;
	char hearing[96];
	hearing_text(ctx, hearing, sizeof(hearing));

	LlAudioStats stats;
	memset(&stats, 0, sizeof(stats));
	lunalux_audio_receiver_stats(ctx->audio, &stats);
	char *sync = lunalux_audio_receiver_sync_note(ctx->audio);
	const double lost_ms =
		info->sample_rate ? (double)stats.frames_filled * 1000.0 / info->sample_rate : 0.0;
	snprintf(out, len,
		 "Audio: %" PRIu16 " ch L%" PRIu16 " at %" PRIu32 " Hz, %s.\n"
		 "%s%s\n"
		 "%s.\n"
		 "Lost %.1f ms, filled with silence, in %" PRIu64 " gap(s).",
		 info->channels, info->bits, info->sample_rate, hearing,
		 ctx->audio_started ? "Playing" : "Aligning with the picture…",
		 !ctx->audio_started ? ""
		 : ctx->audio_routed ? ", routed to its own receiver."
				     : ", from the picture's stream.",
		 sync ? sync : "No sync figure", lost_ms, stats.gaps_filled);
	lunalux_string_free(sync);
}

/* How long a reason may be on the Status line before it is cut to its first
 * line (`ll_brief`). */
#define BRIEF_CHARS 160

/*
 * OBS-14: the four lines at the top of the panel — receiving or not, and
 * since when; what; where from, and by what name a controller routes here;
 * and the sound.
 */
static void source_top(const struct lunalux_source *ctx, struct ll_panel_top *top)
{
	memset(top, 0, sizeof(*top));
	top->state_label = LL_LABEL_SOURCE_STATE;
	top->what_label = LL_LABEL_SOURCE_WHAT;
	top->where_label = LL_LABEL_SOURCE_WHERE;
	top->fourth_label = LL_LABEL_SOUND;
	/* OBS-17: the versions in Status, as the output's are. */
	lunalux_panel_versions(top);
	char clock[16];
	ll_clock_text(ctx->since, clock, sizeof(clock));

	if (ctx->receiver && ctx->frames_out && !ctx->blanked) {
		top->ok = true;
		snprintf(top->state, sizeof(top->state), "Receiving since %s.", clock);
	} else if (ctx->receiver && ctx->blanked) {
		snprintf(top->state, sizeof(top->state), "No signal since %s.", clock);
	} else if (ctx->receiver) {
		snprintf(top->state, sizeof(top->state), "Waiting for the first frame.");
	} else if (ctx->audio) {
		/* N-10: a sound routed with no picture is still playing. */
		top->ok = true;
		char reason[400];
		ll_brief(ctx->status, BRIEF_CHARS, reason, sizeof(reason));
		snprintf(top->state, sizeof(top->state), "Sound only. %s", reason);
	} else {
		ll_brief(ctx->status, BRIEF_CHARS, top->state, sizeof(top->state));
	}
	/* R-40: a receiver on the socket fallback is not "going", however many
	 * frames it shows — red, with the loss so far and the fix. */
	if (ctx->receiver && ctx->fallback[0]) {
		LlReceiverStats stats = {0};
		lunalux_receiver_stats(ctx->receiver, &stats);
		char state[sizeof(top->state)];
		snprintf(state, sizeof(state), "%s", top->state);
		ll_fallback_state(state, stats.packets_placed, stats.packets_lost, ctx->fallback,
				  top->state, sizeof(top->state));
		top->ok = false;
	}

	char sound[96] = "no audio";
	if (ctx->audio)
		snprintf(sound, sizeof(sound), "audio %" PRIu16 " ch L%" PRIu16,
			 ctx->audio_info.channels, ctx->audio_info.bits);
	if (ctx->receiver) {
		char rate[16];
		ll_rate_text(ctx->info.fps_num, ctx->info.fps_den, rate, sizeof(rate));
		snprintf(top->what, sizeof(top->what), "%" PRIu32 "×%" PRIu32 " @ %s · %s · %s",
			 ctx->info.width, ctx->info.height, rate, ctx->essence, sound);
	} else if (ctx->audio) {
		snprintf(top->what, sizeof(top->what), "no picture · %s", sound);
	} else {
		snprintf(top->what, sizeof(top->what), "nothing.");
	}

	/* By what name, from where, on which interface. */
	char name[224];
	if (ctx->mode == LL_MODE_SDP) {
		snprintf(name, sizeof(name), "a pasted SDP, not on NMOS");
	} else {
		int32_t attached = 0;
		char *presence =
			lunalux_node() ? lunalux_node_presence(lunalux_node(), &attached) : NULL;
		char nmos[192];
		ll_presence_brief(presence, attached != 0, nmos, sizeof(nmos));
		lunalux_string_free(presence);
		if (attached)
			snprintf(name, sizeof(name), "\"%s\" and \"%s/Audio\" %s", name_of(ctx),
				 name_of(ctx), nmos);
		else
			snprintf(name, sizeof(name), "\"%s\" %s", name_of(ctx), nmos);
	}
	char from[96] = "";
	char address[64];
	if (ll_sdp_destination(active_sdp(ctx), "video", address, sizeof(address)))
		snprintf(from, sizeof(from), " · from %s", address);
	char sound_from[96] = "";
	if (ctx->mode == LL_MODE_NMOS &&
	    ll_sdp_destination(ctx->patched_audio_sdp, "audio", address, sizeof(address)))
		snprintf(sound_from, sizeof(sound_from), " · sound from %s", address);
	snprintf(top->where, sizeof(top->where), "%s%s%s · on %s", name, from, sound_from,
		 (ctx->iface && ctx->iface[0]) ? ctx->iface : "the system's choice of interface");

	if (ctx->audio) {
		char hearing[96];
		hearing_text(ctx, hearing, sizeof(hearing));
		if (ctx->audio_started)
			snprintf(top->fourth, sizeof(top->fourth), "playing, %s%s.", hearing,
				 ctx->audio_routed ? ", routed to its own receiver"
						   : ", from the picture's stream");
		else
			snprintf(top->fourth, sizeof(top->fourth), "aligning with the picture, %s.",
				 hearing);
	} else {
		/* "Audio: none routed here.\nRoute a sound to Cam 1/Audio." */
		static const char prefix[] = "Audio: ";
		const char *said = ctx->audio_status[0] ? ctx->audio_status : "Audio: none.";
		if (strncmp(said, prefix, sizeof(prefix) - 1) == 0)
			said += sizeof(prefix) - 1;
		ll_brief(said, BRIEF_CHARS, top->fourth, sizeof(top->fourth));
	}
}

/* The NMOS sentence, whole, for Details. */
static void nmos_sentence(char *out, size_t len)
{
	char *presence = lunalux_node() ? lunalux_node_presence(lunalux_node(), NULL) : NULL;
	snprintf(out, len, "%s",
		 presence ? presence
			  : "NMOS: not available.\nThe LunaLux node client did not start.\n"
			    "See the OBS log. SDP mode works either way.");
	lunalux_string_free(presence);
}

/*
 * Everything below the four lines, behind Details: the stream in full, its
 * counters, the decoder's cost, the sound, and the NMOS sentence. The words
 * that were the whole panel before OBS-14, kept.
 */
static void source_details(const struct lunalux_source *ctx, char *out, size_t len)
{
	char nmos[512] = "";
	if (ctx->mode == LL_MODE_NMOS) {
		nmos[0] = '\n';
		nmos[1] = '\n';
		nmos_sentence(nmos + 2, sizeof(nmos) - 2);
	}
	char audio[768];
	audio_summary(ctx, audio, sizeof(audio));
	if (ctx->receiver) {
		LlReceiverStats stats = {0};
		lunalux_receiver_stats(ctx->receiver, &stats);
		/* OBS-10: what decoding costs, against the frame it has. */
		char decode[256] = "";
		if (stats.compressed)
			snprintf(decode, sizeof(decode),
				 "\nDecode: %.2f ms a frame (worst %.2f), pack %.2f ms, of %.2f ms.\n"
				 "Frames the codec refused %" PRIu64 ", coded units lost %" PRIu64 ".",
				 (double)stats.decode_mean_ns / 1e6,
				 (double)stats.decode_worst_ns / 1e6,
				 (double)stats.pack_mean_ns / 1e6,
				 ctx->info.fps_num ? 1000.0 * ctx->info.fps_den / ctx->info.fps_num
						   : 0.0,
				 stats.frames_dropped_decode, stats.units_lost);
		snprintf(out, len,
			 "%s\n\n"
			 "Frames shown %" PRIu64 ", skipped by newest-wins %" PRIu64 ".\n"
			 "Complete %" PRIu64 ", damaged %" PRIu64 ", packets lost %" PRIu64
			 " in %" PRIu64 " gaps.%s\n\n%s%s",
			 ctx->status, ctx->frames_out, ctx->frames_skipped, stats.frames_completed,
			 stats.frames_damaged, stats.packets_lost, stats.loss_events, decode, audio,
			 nmos);
	} else {
		snprintf(out, len, "%s\n\n%s%s", ctx->status, audio, nmos);
	}
}

/* The whole panel as text: the four lines, then Details. */
#define PANEL_TEXT_BYTES 8192
static void source_panel_text(const struct lunalux_source *ctx, char *out, size_t len)
{
	struct ll_panel_top top;
	source_top(ctx, &top);
	char *details = bmalloc(PANEL_TEXT_BYTES);
	source_details(ctx, details, PANEL_TEXT_BYTES);
	ll_panel_text(&top, details, out, len);
	bfree(details);
}

/* The descriptions this source is playing: the picture's, and a sound
 * routed on its own. NULL when there is neither; free with `bfree`. */
static char *source_sdp(const struct lunalux_source *ctx)
{
	const char *video = active_sdp(ctx);
	const char *sound = ctx->mode == LL_MODE_NMOS ? ctx->patched_audio_sdp : NULL;
	struct dstr text;
	dstr_init(&text);
	if (video && video[0])
		dstr_cat(&text, video);
	if (sound && sound[0]) {
		if (text.len)
			dstr_cat(&text, "\n(the sound, routed to its own receiver:)\n");
		dstr_cat(&text, sound);
	}
	return text.array;
}

static bool save_report_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	const struct lunalux_source *ctx = data;
	if (!ctx)
		return false;
	char *panel = bmalloc(PANEL_TEXT_BYTES);
	source_panel_text(ctx, panel, PANEL_TEXT_BYTES);
	char *sdp = source_sdp(ctx);
	lunalux_report_save("source", name_of(ctx), panel, sdp, true, NULL, 0);
	bfree(sdp);
	bfree(panel);
	return false;
}

/* Details was just opened: redraw on the tick, so the figures are now
 * rather than as of when the window opened. */
static void details_opened(void *data)
{
	struct lunalux_source *ctx = data;
	ctx->redraw_due = true;
}

static obs_properties_t *lunalux_source_properties(void *data)
{
	struct lunalux_source *ctx = data;
	obs_properties_t *props = obs_properties_create();

	/*
	 * OBS-17, the output's layout for the source: Status on top — read,
	 * not edited, versions included — then Stream, Audio and a collapsed
	 * Debug, each a group OBS draws as its own lighter rectangle.
	 *
	 * Status is built when the panel opens and redrawn when a controller
	 * routes or unroutes this source, when the node's answer changes, and
	 * when the signal goes or comes back. Not in the add-source dialog,
	 * which has no instance behind it (`obs_get_source_properties`).
	 */
	if (ctx) {
		struct ll_panel_top top;
		source_top(ctx, &top);
		lunalux_panel_add_status(props, &top, NULL, NULL);
	}
	obs_properties_t *stream =
		lunalux_panel_add_group(props, "stream_group", obs_module_text("Group.Stream"));
	obs_properties_t *sound =
		lunalux_panel_add_group(props, "audio_group", obs_module_text("Group.Audio"));

	/* The choice. */
	obs_property_t *mode = obs_properties_add_list(stream, S_MODE, obs_module_text("Mode"),
						       OBS_COMBO_TYPE_RADIO,
						       OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(mode, obs_module_text("Mode.Nmos"), LL_MODE_NMOS_VALUE);
	obs_property_list_add_string(mode, obs_module_text("Mode.Sdp"), LL_MODE_SDP_VALUE);
	obs_property_set_modified_callback(mode, mode_modified);

	/* SDP mode: the box, and a line saying what the mode means for NMOS. */
	obs_properties_add_text(stream, "sdp_note", obs_module_text("Sdp.Note"), OBS_TEXT_INFO);
	obs_property_t *sdp = obs_properties_add_text(stream, S_SDP, obs_module_text("Sdp"),
						      OBS_TEXT_MULTILINE);
	obs_property_set_long_description(sdp, obs_module_text("Sdp.Hint"));

	bool sdp_mode = ctx ? ctx->mode == LL_MODE_SDP : false;
	obs_property_set_visible(sdp, sdp_mode);
	obs_property_set_visible(obs_properties_get(props, "sdp_note"), sdp_mode);

	obs_property_t *iface = obs_properties_add_list(stream, S_INTERFACE,
						       obs_module_text("Interface"),
						       OBS_COMBO_TYPE_EDITABLE,
						       OBS_COMBO_FORMAT_STRING);
	obs_property_set_long_description(iface, obs_module_text("Interface.Hint"));
	fill_interfaces(iface);

	/* Said under the picker it is about, when the choice is probably the
	 * management network. */
	char warning[256] = "";
	if (ctx)
		interface_warning(ctx->iface, warning, sizeof(warning));
	if (warning[0]) {
		obs_property_t *note = obs_properties_add_text(stream, "interface_note", warning,
							       OBS_TEXT_INFO);
		obs_property_text_set_info_type(note, OBS_TEXT_INFO_WARNING);
	}
	/* OBS-17: a raster change scales into the source's box (see
	 * `fit_scene_item`), said where the stream is chosen. */
	obs_properties_add_text(stream, "size_note", obs_module_text("Size.Note"), OBS_TEXT_INFO);
	obs_properties_add_button2(stream, "reconnect", obs_module_text("Reconnect"),
				   reconnect_clicked, ctx);

	/* OBS-09: which pair of the stream's audio OBS hears. */
	obs_property_t *pair = obs_properties_add_list(sound, S_AUDIO_PAIR,
						       obs_module_text("AudioPair"),
						       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	for (int first = 1; first <= 15; first += 2) {
		char label[64];
		snprintf(label, sizeof(label), "%d–%d%s", first, first + 1,
			 first == 1 ? obs_module_text("AudioPair.First") : "");
		obs_property_list_add_int(pair, label, first);
	}
	obs_property_set_long_description(pair, obs_module_text("AudioPair.Hint"));

	if (!ctx)
		return props;

	/* Everything else, behind Debug; and the way it leaves the panel. */
	obs_properties_t *details = obs_properties_create();
	char *body = bmalloc(PANEL_TEXT_BYTES);
	source_details(ctx, body, PANEL_TEXT_BYTES);
	obs_properties_add_text(details, "details_text", body, OBS_TEXT_INFO);
	bfree(body);
	/* In SDP mode the description is in the box above already. */
	char *playing = ctx->mode == LL_MODE_NMOS ? source_sdp(ctx) : NULL;
	if (playing) {
		obs_property_t *described = obs_properties_add_text(
			details, "details_sdp", obs_module_text("StreamDescription"), OBS_TEXT_INFO);
		obs_property_set_long_description(described, playing);
		bfree(playing);
	}
	lunalux_panel_add_debug(props, details, &ctx->details_were_open, details_opened,
				save_report_clicked, ctx);

	return props;
}

/*
 * What the scene collection keeps beyond the settings the panel edits: the
 * size the last stream gave this source (OBS-14), so it has that size the
 * moment the collection opens again.
 */
static void lunalux_source_save(void *data, obs_data_t *settings)
{
	const struct lunalux_source *ctx = data;
	if (ctx->last_width && ctx->last_height) {
		obs_data_set_int(settings, S_LAST_WIDTH, ctx->last_width);
		obs_data_set_int(settings, S_LAST_HEIGHT, ctx->last_height);
	}
}

struct obs_source_info lunalux_source_info = {
	.id = "lunalux_2110_source",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_ASYNC_VIDEO | OBS_SOURCE_AUDIO | OBS_SOURCE_DO_NOT_DUPLICATE,
	.get_name = lunalux_source_name,
	.create = lunalux_source_create,
	.destroy = lunalux_source_destroy,
	.update = lunalux_source_update,
	.get_defaults = lunalux_source_defaults,
	.get_properties = lunalux_source_properties,
	.get_width = lunalux_source_width,
	.get_height = lunalux_source_height,
	.save = lunalux_source_save,
	.video_tick = lunalux_source_tick,
	.icon_type = OBS_ICON_TYPE_CAMERA,
};
