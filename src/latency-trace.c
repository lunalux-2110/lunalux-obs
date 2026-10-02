/*
 * LunaLux OBS — where a frame's time goes on its way through OBS.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * See latency-trace.h.
 */

#include "latency-trace.h"

#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

/* The pattern's strip (`tools/lunalux-pattern/src/latency.rs`). */
#define STRIP_BITS 24u
#define STRIP_CELLS (STRIP_BITS + 2u)
#define STRIP_BOTTOM_PERCENT 90u

static uint32_t sample_at(const uint8_t *plane, uint32_t linesize, uint32_t x, uint32_t y,
			  enum ll_strip_samples samples)
{
	const uint8_t *row = plane + (size_t)y * linesize;
	if (samples == LL_STRIP_U8)
		return row[x];
	uint16_t value;
	memcpy(&value, row + (size_t)x * 2, sizeof(value));
	return value;
}

static uint32_t mid_of(enum ll_strip_samples samples)
{
	switch (samples) {
	case LL_STRIP_U8:
		return 128;
	case LL_STRIP_U16_10BIT:
		return 512;
	case LL_STRIP_U16:
		return 32768;
	}
	return 128;
}

/* One row of the strip, or false when its guards are not white. */
static bool read_row(const uint8_t *plane, uint32_t linesize, uint32_t width, uint32_t y,
		     enum ll_strip_samples samples, uint32_t *counter)
{
	const uint32_t cell = width / STRIP_CELLS;
	const uint32_t mid = mid_of(samples);
	const uint32_t guards[2] = {0, STRIP_CELLS - 1};
	for (size_t i = 0; i < 2; i++)
		if (sample_at(plane, linesize, guards[i] * cell + cell / 2, y, samples) < mid)
			return false;
	uint32_t value = 0;
	for (uint32_t bit = 0; bit < STRIP_BITS; bit++) {
		const uint32_t x = (1 + bit) * cell + cell / 2;
		value = value << 1 | (sample_at(plane, linesize, x, y, samples) >= mid ? 1u : 0u);
	}
	*counter = value;
	return true;
}

bool ll_strip_read(const uint8_t *plane, uint32_t linesize, uint32_t width, uint32_t height,
		   enum ll_strip_samples samples, uint32_t *counter)
{
	if (!plane || !counter || width < STRIP_CELLS * 2 || height < 45)
		return false;
	const uint32_t bytes = samples == LL_STRIP_U8 ? 1 : 2;
	if ((uint64_t)linesize < (uint64_t)width * bytes)
		return false;
	uint32_t strip_h = height / 45;
	if (strip_h < 4)
		strip_h = 4;
	const uint32_t bottom = height * STRIP_BOTTOM_PERCENT / 100;
	const uint32_t top = bottom - strip_h;
	/* Two rows a quarter in from each edge of the band, which must agree:
	 * a picture that happens to have white where the guards are is not
	 * read as a counter, and nor is a frame torn across the band. */
	uint32_t a, b;
	if (!read_row(plane, linesize, width, top + strip_h / 4, samples, &a) ||
	    !read_row(plane, linesize, width, bottom - 1 - strip_h / 4, samples, &b) || a != b)
		return false;
	*counter = a;
	return true;
}

uint64_t ll_stage_mean_ns(const struct ll_stage *stage)
{
	return stage->frames ? stage->total_ns / stage->frames : 0;
}

static void stage_add(struct ll_stage *stage, uint64_t ns)
{
	if (stage->frames == 0 || ns < stage->least_ns)
		stage->least_ns = ns;
	if (ns > stage->most_ns)
		stage->most_ns = ns;
	stage->frames++;
	stage->total_ns += ns;
}

/*
 * The source's notes, by counter. Seventeen seconds of 60 fps: far longer
 * than any frame spends inside OBS, so a counter the output looks up is
 * either here or was never noted.
 */
#define RING 1024u

/* How far a render's stamp may precede the frame it draws (see
 * `ll_trace_output_frame`): less than any frame period OBS runs at. */
#define PULL_SLACK_NS 8000000ull

struct noted {
	bool used;
	uint32_t counter;
	uint64_t first_packet_ns;
	uint64_t pushed_ns;
};

/*
 * One lock for all of it. The source writes on OBS's graphics thread and
 * the output reads on libobs's video-output thread, sixty times a second
 * each: a lock taken that often costs nothing, and the panel reads the
 * whole budget at once under it.
 */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct noted ring[RING];
static struct ll_budget budget;
static bool have_last;
static uint32_t last_counter;
/* TOOL-08: canvas → output and output → sender on every canvas frame,
 * strip or not, for the run log's record. */
static struct ll_meter every_output, every_handover;

void ll_trace_reset(void)
{
	pthread_mutex_lock(&lock);
	memset(&budget, 0, sizeof(budget));
	memset(&every_output, 0, sizeof(every_output));
	memset(&every_handover, 0, sizeof(every_handover));
	have_last = false;
	last_counter = 0;
	/* The ring is kept: the source has been noting frames all along, and
	 * the first canvas frames of a transmission are as real as the rest. */
	pthread_mutex_unlock(&lock);
}

void ll_trace_source_frame(uint32_t counter, uint64_t first_packet_ns, uint64_t pushed_ns)
{
	pthread_mutex_lock(&lock);
	struct noted *slot = &ring[counter % RING];
	slot->used = true;
	slot->counter = counter;
	slot->first_packet_ns = first_packet_ns;
	slot->pushed_ns = pushed_ns;
	budget.source_frames++;
	if (first_packet_ns && pushed_ns >= first_packet_ns)
		stage_add(&budget.receive, pushed_ns - first_packet_ns);
	pthread_mutex_unlock(&lock);
}

void ll_trace_source_receive(const struct ll_trace_receive *receive)
{
	pthread_mutex_lock(&lock);
	budget.source = *receive;
	budget.have_source = true;
	pthread_mutex_unlock(&lock);
}

void ll_trace_output_frame(bool found, uint32_t counter, uint64_t canvas_ns, uint64_t seen_ns,
			   uint64_t queued_ns)
{
	pthread_mutex_lock(&lock);
	if (seen_ns >= canvas_ns && canvas_ns) {
		every_output.frames++;
		every_output.total_ns += seen_ns - canvas_ns;
	}
	if (queued_ns >= seen_ns) {
		every_handover.frames++;
		every_handover.total_ns += queued_ns - seen_ns;
	}
	if (!found) {
		budget.no_strip++;
		pthread_mutex_unlock(&lock);
		return;
	}
	budget.canvas_frames++;
	if (have_last && counter == last_counter) {
		/* Drawn again: the frame's latency is its first appearance's,
		 * and this one is counted rather than measured. */
		budget.canvas_repeats++;
		pthread_mutex_unlock(&lock);
		return;
	}
	if (have_last && counter > last_counter + 1 && counter - last_counter < RING)
		budget.canvas_skips += counter - last_counter - 1;
	have_last = true;
	last_counter = counter;

	const struct noted *slot = &ring[counter % RING];
	/* A canvas stamped a little before the frame was handed over is the
	 * same render: a render's stamp is its tick's start, and a frame handed
	 * over at the start of that tick (LAT-02's early pull) is drawn in it.
	 * That stage is then nothing. More than PULL_SLACK_NS before is not
	 * this frame's render. */
	if (!slot->used || slot->counter != counter ||
	    canvas_ns + PULL_SLACK_NS < slot->pushed_ns) {
		budget.unmatched++;
		pthread_mutex_unlock(&lock);
		return;
	}
	stage_add(&budget.to_canvas,
		  canvas_ns > slot->pushed_ns ? canvas_ns - slot->pushed_ns : 0);
	if (seen_ns >= canvas_ns)
		stage_add(&budget.to_output, seen_ns - canvas_ns);
	if (queued_ns >= seen_ns)
		stage_add(&budget.to_sender, queued_ns - seen_ns);
	pthread_mutex_unlock(&lock);
}

void ll_trace_budget(struct ll_budget *out)
{
	pthread_mutex_lock(&lock);
	*out = budget;
	pthread_mutex_unlock(&lock);
}

static double frames_of(uint64_t ns, uint64_t period_ns)
{
	return period_ns ? (double)ns / (double)period_ns : 0.0;
}

/* "1.42 frames (1.05–2.10)": a stage's mean, least and most, in frames. */
static void stage_frames(const struct ll_stage *stage, uint64_t period_ns, char *out, size_t len)
{
	if (!stage->frames) {
		snprintf(out, len, "not measured");
		return;
	}
	snprintf(out, len, "%.2f frames (%.2f\xe2\x80\x93%.2f)",
		 frames_of(ll_stage_mean_ns(stage), period_ns), frames_of(stage->least_ns, period_ns),
		 frames_of(stage->most_ns, period_ns));
}

void ll_budget_text(const struct ll_budget *b, const struct ll_trace_send *send, uint64_t period_ns,
		    char *out, size_t len)
{
	if (!len)
		return;
	out[0] = '\0';
	if (!b->canvas_frames) {
		snprintf(out, len,
			 "Latency budget: no frame of the latency pattern on the canvas yet.\n"
			 "It is measured when `pattern latency` fills the canvas at its own "
			 "size.");
		return;
	}

	char receive[96], canvas[96], output[96], sender[96];
	stage_frames(&b->receive, period_ns, receive, sizeof(receive));
	stage_frames(&b->to_canvas, period_ns, canvas, sizeof(canvas));
	stage_frames(&b->to_output, period_ns, output, sizeof(output));
	stage_frames(&b->to_sender, period_ns, sender, sizeof(sender));

	/* What the source's engine says the receive stage is made of. */
	char engine_in[192] = "";
	if (b->have_source && b->source.compressed)
		snprintf(engine_in, sizeof(engine_in),
			 " Of it, after the frame closed: decoder wait %.2f, decode %.2f, pack "
			 "%.2f.",
			 frames_of(b->source.decode_wait_mean_ns, period_ns),
			 frames_of(b->source.decode_mean_ns, period_ns),
			 frames_of(b->source.pack_mean_ns, period_ns));
	else if (b->have_source && b->source.latency_mean_ns)
		snprintf(engine_in, sizeof(engine_in),
			 " Of it, the engine's reassembly: %.2f.",
			 frames_of(b->source.latency_mean_ns, period_ns));

	double total = frames_of(ll_stage_mean_ns(&b->receive), period_ns) +
		       frames_of(ll_stage_mean_ns(&b->to_canvas), period_ns) +
		       frames_of(ll_stage_mean_ns(&b->to_output), period_ns) +
		       frames_of(ll_stage_mean_ns(&b->to_sender), period_ns);

	char queue[384] = "Latency 5 sender's queue: not sending.\n"
			  "Latency 6 taken \xe2\x86\x92 slot: not sending.\n";
	if (send && send->running && send->frames_taken) {
		const double waited = frames_of(send->queue_wait_mean_ns, period_ns);
		const double lead = frames_of(send->lead_mean_ns, period_ns);
		char encode[96] = "";
		if (send->compressed)
			snprintf(encode, sizeof(encode), " Of it, encode %.2f and unpack %.2f.",
				 frames_of(send->encode_mean_ns, period_ns),
				 frames_of(send->unpack_mean_ns, period_ns));
		snprintf(queue, sizeof(queue),
			 "Latency 5 sender's queue: %.2f frames.\n"
			 "Latency 6 taken \xe2\x86\x92 slot: %.2f frames.%s\n",
			 waited, lead, encode);
		total += waited + lead;
	}

	char moved[256] = "";
	if (send && send->running && send->compressed)
		snprintf(moved, sizeof(moved), " Slots deferred %" PRIu64 " of %" PRIu64 " sent (MV-25).",
			 send->slots_deferred, send->frames_sent);
	if (send && send->running && send->live) {
		const size_t used = strlen(moved);
		snprintf(moved + used, sizeof(moved) - used,
			 " Live take: %" PRIu64 " frames passed over for a newer one (LAT-03).",
			 send->frames_superseded);
	}

	snprintf(out, len,
		 "Latency budget, in frames of %.2f ms (LAT-02):\n"
		 "Latency 1 first packet \xe2\x86\x92 in OBS: %s.%s\n"
		 "Latency 2 in OBS \xe2\x86\x92 on the canvas: %s.\n"
		 "Latency 3 canvas \xe2\x86\x92 output: %s.\n"
		 "Latency 4 output \xe2\x86\x92 sender: %s.\n"
		 "%s"
		 "Latency total on this machine: %.2f frames, first packet in to first "
		 "packet out.\n"
		 "Latency frames: %" PRIu64 " read on the canvas, %" PRIu64 " drawn twice, %" PRIu64
		 " never drawn, %" PRIu64 " unmatched, %" PRIu64 " without the strip.%s",
		 (double)period_ns / 1e6, receive, engine_in, canvas, output, sender, queue, total,
		 b->canvas_frames, b->canvas_repeats, b->canvas_skips, b->unmatched, b->no_strip,
		 moved);
}

struct ll_meter ll_meter_of_mean(uint64_t frames, uint64_t mean_ns)
{
	const struct ll_meter meter = {.frames = frames, .total_ns = frames * mean_ns};
	return meter;
}

void ll_stages_add(struct ll_stages *out, const char *name, struct ll_meter *then,
		   struct ll_meter now)
{
	const bool went_on = now.frames > then->frames && now.total_ns >= then->total_ns;
	const struct ll_meter was = *then;
	*then = now;
	if (!went_on || out->n >= LL_STAGES_MAX)
		return;
	out->names[out->n] = name;
	out->ms[out->n] = (double)(now.total_ns - was.total_ns) / (double)(now.frames - was.frames) /
			  1e6;
	out->n++;
}

void ll_source_stages(struct ll_source_window *window, const struct ll_source_meters *now,
		      struct ll_stages *out)
{
	out->n = 0;
	ll_stages_add(out, "receive", &window->receive, now->receive);
	if (!now->compressed)
		return;
	ll_stages_add(out, "decode_wait", &window->decode_wait,
		      ll_meter_of_mean(now->frames_delivered, now->decode_wait_mean_ns));
	ll_stages_add(out, "decode", &window->decode,
		      ll_meter_of_mean(now->frames_delivered, now->decode_mean_ns));
}

void ll_trace_output_meters(struct ll_output_meters *out)
{
	pthread_mutex_lock(&lock);
	out->canvas.frames = budget.to_canvas.frames;
	out->canvas.total_ns = budget.to_canvas.total_ns;
	out->output = every_output;
	out->handover = every_handover;
	pthread_mutex_unlock(&lock);
}

void ll_output_stages(struct ll_output_window *window, const struct ll_output_meters *trace,
		      const struct ll_trace_send *send, struct ll_stages *out)
{
	out->n = 0;
	ll_stages_add(out, "canvas", &window->canvas, trace->canvas);
	ll_stages_add(out, "output", &window->output, trace->output);
	ll_stages_add(out, "handover", &window->handover, trace->handover);
	if (!send || !send->running)
		return;
	ll_stages_add(out, "queue", &window->queue,
		      ll_meter_of_mean(send->frames_taken, send->queue_wait_mean_ns));
	ll_stages_add(out, "slot", &window->slot,
		      ll_meter_of_mean(send->frames_taken, send->lead_mean_ns));
	if (send->compressed)
		ll_stages_add(out, "encode", &window->encode,
			      ll_meter_of_mean(send->frames_taken, send->encode_mean_ns));
}
