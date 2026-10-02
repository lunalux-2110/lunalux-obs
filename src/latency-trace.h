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
