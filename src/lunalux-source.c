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
 * frames to OBS.
 *
 * The shape is the simplest surface OBS has, and that is the point (O-01
 * recon §5): register an `obs_source_info` with OBS_SOURCE_ASYNC_VIDEO,
 * pull on the tick, call `obs_source_output_video2`. No output lifecycle,
 * no encoder interaction, no "Start Streaming" semantics to fight, no SDP
 * to generate, no pacing, no audio.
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
 */

#include "lunalux-source.h"
#include "repack.h"

#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define S_SDP "sdp"
#define S_INTERFACE "interface"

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
	char *sdp;
	char *iface;

	/* What the properties panel shows and the log said. Always a
	 * complete sentence; never empty. */
	char status[512];
	char path_report[256];

	uint64_t frames_out;
	uint64_t frames_skipped;
	uint64_t last_frame_ns;
	bool blanked;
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

static void set_status(struct lunalux_source *ctx, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vsnprintf(ctx->status, sizeof(ctx->status), fmt, args);
	va_end(args);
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
	     "[lunalux] session ended: shown %" PRIu64 ", skipped by newest-wins %" PRIu64
	     " | complete %" PRIu64 ", damaged %" PRIu64 ", dropped-consumer %" PRIu64
	     ", dropped-no-buffer %" PRIu64 " | packets placed %" PRIu64 ", lost %" PRIu64
	     " in %" PRIu64 " gaps",
	     ctx->frames_out, ctx->frames_skipped, stats.frames_completed, stats.frames_damaged,
	     stats.frames_dropped_consumer, stats.frames_dropped_no_buffer, stats.packets_placed,
	     stats.packets_lost, stats.loss_events);
}

static void close_receiver(struct lunalux_source *ctx)
{
	if (!ctx->receiver)
		return;
	log_session_summary(ctx);
	lunalux_receiver_free(ctx->receiver);
	ctx->receiver = NULL;
	ctx->path_report[0] = '\0';

	/* Blank immediately rather than leaving the last frame frozen on a
	 * source the operator has just reconfigured. */
	obs_source_output_video2(ctx->source, NULL);
	ctx->blanked = true;
}

/*
 * (Re)open the receiver from the current settings.
 *
 * Every failure path leaves `ctx->receiver` NULL and `ctx->status` a
 * sentence an operator can act on — which is the whole point of the ABI's
 * thread-local error string. Nothing here can crash on a bad SDP: the
 * parse, the config and the socket open are three separate refusals on the
 * Rust side, and each names what was wrong.
 */
static void open_receiver(struct lunalux_source *ctx)
{
	close_receiver(ctx);

	LlEngine *engine = lunalux_engine();
	if (!engine) {
		set_status(ctx, "The LunaLux engine is not running. See the OBS log.");
		return;
	}
	if (!ctx->sdp || ctx->sdp[0] == '\0') {
		set_status(ctx, "Paste the stream's SDP into the box above.\n"
				"A converter or `lunalux-pattern` will give you one.");
		return;
	}

	const char *iface = (ctx->iface && ctx->iface[0]) ? ctx->iface : NULL;
	LlReceiver *receiver = NULL;
	int rc = lunalux_receiver_open_sdp(engine, ctx->sdp, iface, &receiver);
	if (rc != LL_OK) {
		set_status(ctx, "Could not open the stream.\n%s", lunalux_last_error());
		blog(LOG_WARNING, "[lunalux] open failed (%d): %s", rc, lunalux_last_error());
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
		blog(LOG_WARNING, "[lunalux] refusing an interlaced stream");
		return;
	}

	char why[384];
	enum video_colorspace colorspace;
	if (!colorspace_for(info.colorimetry, &colorspace, why, sizeof(why))) {
		lunalux_receiver_free(receiver);
		set_status(ctx, "%s", why);
		blog(LOG_WARNING, "[lunalux] refusing %s: cannot label it to OBS",
		     colorimetry_name(info.colorimetry));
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

	set_status(ctx, "Receiving %" PRIu32 "x%" PRIu32 " @ %" PRIu32 "/%" PRIu32 ", %s.\n%s",
		   info.width, info.height, info.fps_num, info.fps_den,
		   colorimetry_name(info.colorimetry), ctx->path_report);
	blog(LOG_INFO,
	     "[lunalux] receiving %" PRIu32 "x%" PRIu32 " @ %" PRIu32 "/%" PRIu32
	     " %s on %s — receive path: %s",
	     info.width, info.height, info.fps_num, info.fps_den,
	     colorimetry_name(info.colorimetry), iface ? iface : "the default interface",
	     ctx->path_report);
}

/* ------------------------------------------------------------------ */
/* The tick                                                            */
/* ------------------------------------------------------------------ */

static void lunalux_source_tick(void *data, float seconds)
{
	UNUSED_PARAMETER(seconds);
	struct lunalux_source *ctx = data;
	if (!ctx->receiver)
		return;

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
			blog(LOG_INFO, "[lunalux] no frames for %.0f s — blanking",
			     (double)NO_SIGNAL_NS / 1e9);
		}
		return;
	}

	ctx->frames_skipped += skipped;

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

	ctx->frames_out++;
	ctx->last_frame_ns = os_gettime_ns();
	ctx->blanked = false;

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

static void settings_to_context(struct lunalux_source *ctx, obs_data_t *settings)
{
	bfree(ctx->sdp);
	bfree(ctx->iface);
	ctx->sdp = bstrdup(obs_data_get_string(settings, S_SDP));
	ctx->iface = bstrdup(obs_data_get_string(settings, S_INTERFACE));
}

static void *lunalux_source_create(obs_data_t *settings, obs_source_t *source)
{
	struct lunalux_source *ctx = bzalloc(sizeof(struct lunalux_source));
	ctx->source = source;
	settings_to_context(ctx, settings);
	open_receiver(ctx);
	return ctx;
}

static void lunalux_source_destroy(void *data)
{
	struct lunalux_source *ctx = data;
	close_receiver(ctx);
	ll_i210_free(&ctx->image);
	bfree(ctx->sdp);
	bfree(ctx->iface);
	bfree(ctx);
}

static bool same_string(const char *a, const char *b)
{
	return strcmp(a ? a : "", b ? b : "") == 0;
}

static void lunalux_source_update(void *data, obs_data_t *settings)
{
	struct lunalux_source *ctx = data;
	const char *sdp = obs_data_get_string(settings, S_SDP);
	const char *iface = obs_data_get_string(settings, S_INTERFACE);

	/*
	 * OBS calls `update` for any settings change, and reopening a
	 * working receiver costs a group leave, a rejoin and a second of
	 * black. Only the two settings that define the stream trigger one.
	 */
	if (ctx->receiver && same_string(ctx->sdp, sdp) && same_string(ctx->iface, iface))
		return;

	settings_to_context(ctx, settings);
	open_receiver(ctx);
}

/* ------------------------------------------------------------------ */
/* Properties — an SDP box and an interface picker, and that is all    */
/* ------------------------------------------------------------------ */

static void lunalux_source_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, S_SDP, "");
	obs_data_set_default_string(settings, S_INTERFACE, "");
}

/*
 * Fill the interface list from the host's own interfaces, plus the
 * kernel's-choice entry.
 *
 * The list is `OBS_COMBO_TYPE_EDITABLE` on purpose: an operator can type an
 * interface the enumeration did not offer, or an IPv4 address instead of a
 * name. Manual paths are first-class in this project, not a fallback for
 * when the automatic thing fails.
 */
static void fill_interfaces(obs_property_t *list)
{
	obs_property_list_add_string(list, obs_module_text("Interface.Default"), "");

	char *names = lunalux_interface_names();
	if (!names) {
		blog(LOG_WARNING, "[lunalux] could not list interfaces: %s", lunalux_last_error());
		return;
	}
	char *cursor = names;
	while (*cursor) {
		char *newline = strchr(cursor, '\n');
		if (newline)
			*newline = '\0';
		if (*cursor)
			obs_property_list_add_string(list, cursor, cursor);
		if (!newline)
			break;
		cursor = newline + 1;
	}
	lunalux_string_free(names);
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

static obs_properties_t *lunalux_source_properties(void *data)
{
	struct lunalux_source *ctx = data;
	obs_properties_t *props = obs_properties_create();

	obs_property_t *sdp = obs_properties_add_text(props, S_SDP, obs_module_text("Sdp"),
						      OBS_TEXT_MULTILINE);
	obs_property_set_long_description(sdp, obs_module_text("Sdp.Hint"));

	obs_property_t *iface = obs_properties_add_list(props, S_INTERFACE,
						       obs_module_text("Interface"),
						       OBS_COMBO_TYPE_EDITABLE,
						       OBS_COMBO_FORMAT_STRING);
	obs_property_set_long_description(iface, obs_module_text("Interface.Hint"));
	fill_interfaces(iface);

	obs_properties_add_button2(props, "reconnect", obs_module_text("Reconnect"),
				   reconnect_clicked, ctx);

	/*
	 * The status line. Read once, when the panel opens — a live counter
	 * would need a timer and a redraw, and what an operator wants here
	 * is "did it work, and if not, why", which does not change while
	 * they are reading it.
	 */
	char summary[1024];
	if (ctx && ctx->receiver) {
		LlReceiverStats stats = {0};
		lunalux_receiver_stats(ctx->receiver, &stats);
		snprintf(summary, sizeof(summary),
			 "%s\n\n"
			 "Frames shown %" PRIu64 ", skipped by newest-wins %" PRIu64 ".\n"
			 "Complete %" PRIu64 ", damaged %" PRIu64 ", packets lost %" PRIu64
			 " in %" PRIu64 " gaps.",
			 ctx->status, ctx->frames_out, ctx->frames_skipped, stats.frames_completed,
			 stats.frames_damaged, stats.packets_lost, stats.loss_events);
	} else {
		snprintf(summary, sizeof(summary), "%s", ctx ? ctx->status : "");
	}

	obs_property_t *status = obs_properties_add_text(props, "status", summary, OBS_TEXT_INFO);
	obs_property_text_set_info_type(status, (ctx && ctx->receiver) ? OBS_TEXT_INFO_NORMAL
								      : OBS_TEXT_INFO_WARNING);
	return props;
}

struct obs_source_info lunalux_source_info = {
	.id = "lunalux_2110_source",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_ASYNC_VIDEO | OBS_SOURCE_DO_NOT_DUPLICATE,
	.get_name = lunalux_source_name,
	.create = lunalux_source_create,
	.destroy = lunalux_source_destroy,
	.update = lunalux_source_update,
	.get_defaults = lunalux_source_defaults,
	.get_properties = lunalux_source_properties,
	.video_tick = lunalux_source_tick,
	.icon_type = OBS_ICON_TYPE_CAMERA,
};
