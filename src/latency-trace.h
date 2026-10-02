/*
 * LunaLux OBS — where a frame's time goes on its way through OBS.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * LAT-02. At the 2026-09-26 bench the latency pattern came out of OBS 6–8
 * frames behind itself uncompressed and 17 behind as PyroWave, and nothing
 * said where those frames went. This file follows one frame through:
 *
 *   first packet ─▶ the source hands it to OBS ─▶ OBS draws it on the
 *   canvas ─▶ the output is given that canvas ─▶ the sender's queue ─▶ its
 *   slot on the wire
 *
 * A frame is known by **LAT-01's bit-strip** — the pattern's own counter,
 * drawn under its ruler — never by an RTP timestamp (MV-12: a sender that
 * misses slots stamps two frames alike). The source reads the strip off
 * every frame it hands OBS and notes when; the output reads it off every
 * canvas frame it is given and looks the same counter up. Both read
 * `os_gettime_ns`'s clock, so a stage is one subtraction. The sender's own
 * share comes from the engine (`LlSenderStats`'s LAT-02 fields).
 *
 * It costs a few dozen pixel reads a frame, and only says anything when the
 * pattern fills OBS's canvas at its own size — which is how the latency
 * look sets OBS up. On any other picture the strip is not found and the
 * budget says so.
 *
 * No libobs in here, so `tests/test_latency_trace.c` can hold it to its
 * arithmetic. Times are passed in.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* How a luma plane's samples are stored. */
enum ll_strip_samples {
	/* One byte a sample: I444 from an 8-bit canvas, NV12, I420. */
	LL_STRIP_U8,
	/* Two bytes, native order, ten bits in the low end: I210, and this
	 * plugin's own `ll_i210`. */
	LL_STRIP_U16_10BIT,
	/* Two bytes, native order, the whole 16 bits: P416. */
	LL_STRIP_U16,
};

/*
 * LAT-01's counter, read off a luma plane — or false when the plane does
 * not carry the strip where `pattern latency` draws it at this size (its
 * guard cells are not white, or two rows of it disagree).
 *
 * The geometry is the pattern's (`tools/lunalux-pattern/src/latency.rs`):
 * 24 bits, most significant first, between one white guard cell at each
 * end, `width / 26` pixels a cell, in a band `height / 45` rows tall (four
 * at least) ending 90 % of the way down. A cell is read at its centre and
 * is a one at or above mid-grey.
 */
bool ll_strip_read(const uint8_t *plane, uint32_t linesize, uint32_t width, uint32_t height,
		   enum ll_strip_samples samples, uint32_t *counter);

/* One stage's time over a run: how many frames, and their sum, least and
 * most, in nanoseconds. */
struct ll_stage {
	uint64_t frames;
	uint64_t total_ns;
	uint64_t least_ns;
	uint64_t most_ns;
};

/* The stage's mean, nanoseconds; 0 with no frames. */
uint64_t ll_stage_mean_ns(const struct ll_stage *stage);

/*
 * What the source's receiver says about its own share (the engine's
 * figures, not this file's): an uncompressed stream's first packet to the
 * engine's queue (`latency_mean_ns`), or a compressed one's wait for the
 * decoder, decode and pack after the frame closes.
 */
struct ll_trace_receive {
	bool compressed;
	uint64_t latency_mean_ns;
	uint64_t decode_wait_mean_ns;
	uint64_t decode_mean_ns;
	uint64_t pack_mean_ns;
};

/*
 * What the output's sender says about its own share (`LlSenderStats`): how
 * long a frame sat in its queue; the mean from taking a frame to its slot;
 * the encode inside that; how many slots it moved a frame on from
 * (MV-25); and whether it takes live, and how many frames that passed over
 * for a newer one (LAT-03).
 */
struct ll_trace_send {
	bool running;
	bool compressed;
	uint64_t frames_taken;
	uint64_t queue_wait_mean_ns;
	uint64_t lead_mean_ns;
	uint64_t encode_mean_ns;
	uint64_t unpack_mean_ns;
	uint64_t slots_deferred;
	uint64_t slots_skipped;
	uint64_t frames_sent;
	bool live;
	uint64_t frames_superseded;
};

/* The run so far, as `ll_trace_budget` reads it. */
struct ll_budget {
	/* First packet → the source hands the frame to OBS. */
	struct ll_stage receive;
	/* Handed to OBS → the first canvas frame it is on. */
	struct ll_stage to_canvas;
	/* That canvas frame → the output is given it. */
	struct ll_stage to_output;
	/* The output is given it → it is in the sender's queue: the pack or
	 * the planar write. */
	struct ll_stage to_sender;
	/* Canvas frames the output was given whose strip it read. */
	uint64_t canvas_frames;
	/* …the same counter as the one before: OBS drew a frame twice. */
	uint64_t canvas_repeats;
	/* Counters the canvas went past without drawing. */
	uint64_t canvas_skips;
	/* Canvas frames with no strip on them, and ones whose counter the
	 * source never noted (or noted too long ago to remember). */
	uint64_t no_strip;
	uint64_t unmatched;
	/* Frames the source noted. */
	uint64_t source_frames;
	struct ll_trace_receive source;
	bool have_source;
};

/* Forget everything: a new transmission measures from its own start. */
void ll_trace_reset(void);

/* The source handed frame `counter` to OBS at `pushed_ns`; its first packet
 * arrived at `first_packet_ns`, or 0 when the engine's clock could not be
 * related to OBS's. Both on `os_gettime_ns`'s clock. */
void ll_trace_source_frame(uint32_t counter, uint64_t first_packet_ns, uint64_t pushed_ns);

/* The source's receiver's own figures, as of now. */
void ll_trace_source_receive(const struct ll_trace_receive *receive);

/*
 * The output was given a canvas frame: `found` says whether its strip was
 * read, `counter` what it said, `canvas_ns` the frame's own timestamp (the
 * render that drew it), `seen_ns` when the output was given it and
 * `queued_ns` when it reached the sender's queue.
 */
void ll_trace_output_frame(bool found, uint32_t counter, uint64_t canvas_ns, uint64_t seen_ns,
			   uint64_t queued_ns);

/* The budget so far. */
void ll_trace_budget(struct ll_budget *out);

/*
 * The budget as text: one line per stage, **in frames** at `period_ns`,
 * then the total the stages add up to on this machine. Every line starts
 * "Latency " so a script can grep a report or a log for all of them. Empty
 * output when no canvas frame carried the strip, but one line saying so.
 */
void ll_budget_text(const struct ll_budget *budget, const struct ll_trace_send *send,
		    uint64_t period_ns, char *out, size_t len);

/*
 * TOOL-08: the same stages, once a second, into the run log.
 *
 * Bench's Timing page draws a `stages` record a second from every
 * producer — the wall's tiles and, through `lunalux_log_stages`, this
 * plugin's sources and output — on one time axis. A record says what the
 * last second cost, not the run so far, so each stage is kept as a running
 * total (`struct ll_meter`) and a record is the difference of two.
 *
 * The names are the engine's one vocabulary (`lunalux_log::stages`):
 *
 *   source:  receive (first packet → in OBS, LAT-02's stage 1), and for a
 *            compressed stream its parts decode_wait and decode
 *   output:  canvas, output, handover, queue, slot (stages 2–6), and for a
 *            compressed one encode, a part of slot
 *
 * Only `canvas` needs the latency pattern's strip: it is the one stage
 * that has to know which source frame a canvas frame is. Every other stage
 * is timed on every frame, so the record says where OBS's time goes with
 * any picture on the canvas.
 */

/* A stage's running total: frames through it and their nanoseconds. */
struct ll_meter {
	uint64_t frames;
	uint64_t total_ns;
};

/*
 * The running total behind a running mean the engine reports: `frames`
 * frames of `mean_ns` each. Exact to a nanosecond a frame, which is far
 * below what a millisecond record shows.
 */
struct ll_meter ll_meter_of_mean(uint64_t frames, uint64_t mean_ns);

/* The most stages one record holds. */
#define LL_STAGES_MAX 8

/* One `stages` record, as `lunalux_log_stages` takes it. */
struct ll_stages {
	size_t n;
	const char *names[LL_STAGES_MAX];
	double ms[LL_STAGES_MAX];
};

/*
 * Adds stage `name` to `out` with its mean since `*then`, in milliseconds
 * a frame, and moves `*then` on to `now`. A stage no frame went through
 * since is left out. A total that went backwards is a new run (a sender
 * restarted, a receiver reopened): it is left out and measured from there.
 */
void ll_stages_add(struct ll_stages *out, const char *name, struct ll_meter *then,
		   struct ll_meter now);

/* What a source's record is made from. */
struct ll_source_meters {
	/* First packet → in OBS, on OBS's clock: measured by the source. */
	struct ll_meter receive;
	/* The receiver's own figures (`LlReceiverStats`). */
	bool compressed;
	uint64_t frames_delivered;
	uint64_t decode_wait_mean_ns;
	uint64_t decode_mean_ns;
};

/* The source's totals at its last record. */
struct ll_source_window {
	struct ll_meter receive, decode_wait, decode;
};

/* The source's record for the second since the last one. The engine's
 * decode figures are means over the frames it delivered. */
void ll_source_stages(struct ll_source_window *window, const struct ll_source_meters *now,
		      struct ll_stages *out);

/* The output's running totals of stages 2–4, from this file's trace. */
struct ll_output_meters {
	/* In OBS → on the canvas: canvas frames whose strip was read and
	 * matched, first appearance only (as the budget counts them). */
	struct ll_meter canvas;
	/* Canvas → the output is given it, and → the sender's queue: every
	 * canvas frame the output was given, strip or not. */
	struct ll_meter output;
	struct ll_meter handover;
};

void ll_trace_output_meters(struct ll_output_meters *out);

/* The output's totals at its last record. */
struct ll_output_window {
	struct ll_meter canvas, output, handover, queue, slot, encode;
};

/* The output's record for the second since the last one: stages 2–4 from
 * the trace, 5 and 6 (and encode) from the sender's own means over the
 * frames it took. */
void ll_output_stages(struct ll_output_window *window, const struct ll_output_meters *trace,
		      const struct ll_trace_send *send, struct ll_stages *out);
