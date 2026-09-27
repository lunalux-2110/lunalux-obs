/*
 * LunaLux OBS — the drift loop, against a model of the engine's ring.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * Two clocks cannot be made to disagree on demand at a bench, and the
 * failure this exists for (OBS-07: a whole block gone every few minutes)
 * takes minutes to hours to show. So the loop is run here against a model
 * of both sides, faster than real time: OBS's thread handing over 1024
 * frames per tick on the host clock, and the sender pulling a video frame
 * ahead at a time on the media clock, from a ring that refuses whole
 * blocks at 100 ms exactly as the engine's does.
 *
 * Every simulated case checks what OBS-06 said an audio check must: the
 * *content*. A tone goes in; every sample the wire took is tested for a
 * break in the waveform. A dropped block, a gap of silence, or a single
 * dropped sample all show; a resampler steering by a few hundred ppm does
 * not.
 */

#include "audio-drift.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int failures;

#define CHECK(cond, ...)                                             \
	do {                                                         \
		if (!(cond)) {                                       \
			printf("FAIL (%s:%d) ", __FILE__, __LINE__); \
			printf(__VA_ARGS__);                         \
			printf("\n");                                \
			failures++;                                  \
		}                                                    \
	} while (0)

#define RATE 48000
#define BLOCK 1024

/* ------------------------------------------------------------------ */
/* The resampler on its own                                            */
/* ------------------------------------------------------------------ */

/* A step of exactly 1 is a delay of nothing and changes no sample: with
 * the clocks agreeing, the programme goes through bit for bit. */
static void a_unit_step_changes_nothing(void)
{
	struct lunalux_resampler rs;
	CHECK(lunalux_resampler_init(&rs, 2, BLOCK), "init");
	enum { BLOCKS = 5 };
	static float in[BLOCKS * BLOCK * 2], out[BLOCKS * BLOCK * 2 + 64];
	unsigned seed = 1;
	for (size_t i = 0; i < BLOCKS * BLOCK * 2; i++) {
		seed = seed * 1103515245u + 12345u;
		in[i] = (float)((seed >> 8) & 0xFFFF) / 32768.0f - 1.0f;
	}
	size_t made = 0;
	for (size_t b = 0; b < BLOCKS; b++)
		made += lunalux_resampler_run(&rs, in + b * BLOCK * 2, BLOCK, 1.0, out + made * 2,
					      BLOCK * 2);
	CHECK(made == BLOCKS * BLOCK - LUNALUX_DRIFT_TAPS / 2,
	      "a unit step made %zu frames, expected all but the kernel's half", made);
	size_t differ = 0;
	for (size_t i = 0; i < made * 2; i++)
		differ += out[i] != in[i];
	CHECK(differ == 0, "a unit step changed %zu samples", differ);
	lunalux_resampler_free(&rs);
}

/*
 * The quality claim in the header: a tone resampled at a step of 1 ± 77
 * ppm and 1 ± 2000 ppm, against the same tone computed at the exact
 * positions the resampler was asked for. Worst error in dB below the
 * tone, at 1 kHz and at 15 kHz.
 */
static double worst_error_db(double hz, double step)
{
	struct lunalux_resampler rs;
	lunalux_resampler_init(&rs, 1, BLOCK);
	const double w = 2.0 * M_PI * hz / RATE;
	static float in[BLOCK], out[BLOCK + 64];
	double worst = 0.0;
	size_t produced = 0;
	for (size_t b = 0; b < 60; b++) {
		for (size_t i = 0; i < BLOCK; i++)
			in[i] = (float)(0.5 * sin(w * (double)(b * BLOCK + i)));
		const size_t made = lunalux_resampler_run(&rs, in, BLOCK, step, out, BLOCK + 64);
		for (size_t k = 0; k < made; k++, produced++) {
			/* Past the kernel's start-up against the silence before
			 * the first sample. */
			if (produced < 2 * LUNALUX_DRIFT_TAPS)
				continue;
			const double want = 0.5 * sin(w * (double)produced * step);
			const double err = fabs(out[k] - want);
			if (err > worst)
				worst = err;
		}
	}
	lunalux_resampler_free(&rs);
	return 20.0 * log10(worst / 0.5);
}

static void a_drifting_step_is_clean(void)
{
	const double steps[] = {1.0 + 77e-6, 1.0 - 77e-6, 1.0 + 2000e-6, 1.0 - 2000e-6};
	for (size_t s = 0; s < 4; s++) {
		const double low = worst_error_db(1000.0, steps[s]);
		const double high = worst_error_db(15000.0, steps[s]);
		printf("  step %+.0f ppm: worst error %.1f dB at 1 kHz, %.1f dB at 15 kHz\n",
		       (steps[s] - 1.0) * 1e6, low, high);
		const double top = worst_error_db(20000.0, steps[s]);
		printf("  step %+.0f ppm: worst error %.1f dB at 20 kHz\n", (steps[s] - 1.0) * 1e6,
		       top);
		/* The header's claim. 24-bit's own floor is -138 dB. */
		CHECK(low < -114.0, "1 kHz at %+.0f ppm: %.1f dB", (steps[s] - 1.0) * 1e6, low);
		CHECK(high < -114.0, "15 kHz at %+.0f ppm: %.1f dB", (steps[s] - 1.0) * 1e6, high);
		CHECK(top < -110.0, "20 kHz at %+.0f ppm: %.1f dB", (steps[s] - 1.0) * 1e6, top);
	}
}

/* ------------------------------------------------------------------ */
/* The loop, against a model                                           */
/* ------------------------------------------------------------------ */

/* The engine's ring: 100 ms, whole blocks or nothing, silence when dry. */
#define SINK_CAPACITY (RATE / 10)
struct sink {
	float ring[SINK_CAPACITY];
	uint64_t write, read;
	uint64_t silence;
	uint64_t refused;
};

static uint32_t sink_fill(const struct sink *s)
{
	return (uint32_t)(s->write - s->read);
}

static bool sink_push(struct sink *s, const float *x, size_t frames)
{
	if (frames > SINK_CAPACITY - sink_fill(s)) {
		s->refused += frames;
		return false;
	}
	for (size_t i = 0; i < frames; i++)
		s->ring[(s->write + i) % SINK_CAPACITY] = x[i];
	s->write += frames;
	return true;
}

/*
 * Whether the waveform the wire carries breaks anywhere. A sine obeys
 * x[n+1] + x[n-1] = 2 cos(w) x[n]; what the resampler does to its pitch
 * (at most 2000 ppm) leaves a residual of about 3e-5, and anything that
 * removes, repeats or zeroes even one sample leaves one of about 1e-2 or
 * more.
 */
struct continuity {
	double coefficient;
	float a, b;
	uint64_t seen;
	uint64_t breaks;
	uint64_t first_break;
	double worst;
};

static void continuity_feed(struct continuity *c, float x, uint64_t skip)
{
	if (c->seen >= 2 && c->seen > skip) {
		const double r = fabs((double)x + (double)c->a - c->coefficient * (double)c->b);
		if (r > c->worst)
			c->worst = r;
		if (r > 1e-3 && c->breaks++ == 0)
			c->first_break = c->seen;
	}
	c->a = c->b;
	c->b = x;
	c->seen++;
}

struct scenario {
	const char *name;
	double drift_ppm; /* OBS fast against the wire */
	double test_ppm;  /* the plugin's test offset */
	double seconds;
	double fps;
	/* A sender stall (the pull stops, then catches up) this long, every
	 * `consumer_every` seconds, and an OBS stall likewise. */
	double consumer_stall, consumer_every;
	double producer_stall, producer_every;
	/* Gaps the case may show: 0 is a clean run, where the tone must not
	 * break anywhere. */
	uint64_t max_gaps;
	/* An event: at this many seconds, OBS hands over a block this many
	 * frames short — the level steps down without the ring running dry
	 * (seen once on prawnstar, 10 ms). The tone jumps there, once. */
	double short_at;
	size_t short_frames;
	/* OBS-15: the margin under test. Zero takes the Low preset (the
	 * macros), so every case above this comment needs no changes. */
	double target_ms, handoff_ms, queue_ms;
};

struct outcome {
	struct lunalux_drift_report report;
	uint64_t breaks, refused, silence_after_start;
	double worst, level_ms;
	/* The furthest the applied correction strayed from the truth over the
	 * second half of the run: a loop that rings shows here. */
	double worst_swing_ppm;
};

static struct outcome simulate(const struct scenario *sc)
{
	static struct sink sink;
	memset(&sink, 0, sizeof(sink));
	struct lunalux_drift d;
	lunalux_drift_init(&d, RATE, 1, BLOCK * 4, sc->test_ppm, sc->target_ms ? sc->target_ms : LUNALUX_DRIFT_TARGET_MS,
			   sc->handoff_ms ? sc->handoff_ms : LUNALUX_DRIFT_HANDOFF_MS,
			   sc->queue_ms ? sc->queue_ms : LUNALUX_DRIFT_QUEUE_MS);

	const double hz = 1000.0;
	const double w = 2.0 * M_PI * hz / RATE;
	/* The pitch on the wire is OBS's pitch on the wire's clock. */
	struct continuity cont = {.coefficient = 2.0 * cos(w * (1.0 + sc->drift_ppm * 1e-6))};

	/* One wire second is this many host seconds. */
	const double wire_second = 1.0 + sc->drift_ppm * 1e-6;
	const double epoch = 0.1; /* host seconds until the first video frame */
	uint64_t tick = 0;       /* next video frame the sender reaches */
	uint64_t pulled = 0;     /* frames the wire has taken */
	uint64_t first_sound = 0;
	unsigned seed = 7;
	float block[BLOCK];
	uint64_t n = 0;

	const double period = (double)BLOCK / RATE;
	const uint64_t blocks = (uint64_t)(sc->seconds / period);
	double producer_late_until = -1.0;
	uint64_t first_break_allowed = 0;
	double worst_swing = 0.0;
	for (uint64_t k = 0; k < blocks; k++) {
		if (k > blocks / 2) {
			const double swing =
				fabs(d.applied_ppm - (sc->drift_ppm + sc->test_ppm));
			if (swing > worst_swing)
				worst_swing = swing;
		}
		/* OBS's tick, a little late and never early; after a stall,
		 * the ticks it owes come back to back. */
		double now = (double)k * period;
		seed = seed * 1103515245u + 12345u;
		now += ((seed >> 16) & 0x7FFF) / 32768.0 * 0.002;
		if (sc->producer_every > 0.0) {
			const double into = fmod(now, sc->producer_every);
			if (now > sc->producer_every && into < sc->producer_stall)
				producer_late_until = now - into + sc->producer_stall;
		}
		if (now < producer_late_until)
			now = producer_late_until;

		/* The sender, up to `now`: at each video frame it pulls up to
		 * one frame ahead of the media clock. A stall holds it back;
		 * afterwards it pulls everything it owes. */
		for (;;) {
			double at = epoch + (double)tick / sc->fps * wire_second;
			if (sc->consumer_every > 0.0) {
				const double into = fmod(at, sc->consumer_every);
				if (at > sc->consumer_every && into < sc->consumer_stall)
					at = at - into + sc->consumer_stall;
			}
			if (at > now)
				break;
			const uint64_t horizon = (uint64_t)((double)(tick + 1) * RATE / sc->fps);
			while (pulled < horizon) {
				float x = 0.0f;
				if (sink.read < sink.write) {
					x = sink.ring[sink.read % SINK_CAPACITY];
					sink.read++;
				} else {
					sink.silence++;
				}
				if (!first_sound && x != 0.0f)
					first_sound = pulled;
				continuity_feed(&cont, x,
						first_sound ? first_sound + 2 * RATE / 10 : UINT64_MAX);
				pulled++;
			}
			tick++;
		}

		for (size_t i = 0; i < BLOCK; i++, n++)
			block[i] = (float)(0.5 * sin(w * (double)n));
		size_t handed = BLOCK;
		if (sc->short_frames && now >= sc->short_at && now < sc->short_at + period) {
			handed = BLOCK - sc->short_frames;
			first_break_allowed = pulled;
		}
		lunalux_drift_take(&d, block, handed, sink_fill(&sink), sink.silence);
		const float *ready;
		const size_t count = lunalux_drift_ready(&d, sink_fill(&sink), BLOCK * 4, &ready);
		if (count && sink_push(&sink, ready, count))
			lunalux_drift_release(&d, count);
	}

	struct outcome o = {0};
	lunalux_drift_report(&d, &o.report);
	o.breaks = cont.breaks;
	if (sc->short_frames)
		CHECK(o.report.events == 1, "%s: %llu events set aside, expected the one", sc->name,
		      (unsigned long long)o.report.events);
	else if (!sc->consumer_stall && !sc->producer_stall)
		CHECK(o.report.events == 0, "%s: %llu events in a run that had none", sc->name,
		      (unsigned long long)o.report.events);
	/* The event's own jump in the tone is the event, not the loop. */
	if (sc->short_frames && cont.breaks && cont.first_break >= first_break_allowed)
		o.breaks = cont.breaks <= 4 ? 0 : cont.breaks;
	o.worst = cont.worst;
	o.refused = sink.refused;
	o.worst_swing_ppm = worst_swing;
	o.silence_after_start = o.report.gap_frames;
	lunalux_drift_free(&d);
	return o;
}

static void run(const struct scenario *sc)
{
	const struct outcome o = simulate(sc);
	const struct lunalux_drift_report *r = &o.report;
	const double expect = sc->drift_ppm + sc->test_ppm;
	printf("  %-34s drift %+8.2f (run %+8.2f), correction %+8.2f (run %+8.2f) ppm | "
	       "low-water %.1f ms | lost %llu, gaps %llu, refused %llu | breaks %llu, "
	       "worst %.1e | swing %.0f ppm\n",
	       sc->name, r->drift_ppm, r->run_drift_ppm, r->correction_ppm,
	       r->run_correction_ppm, r->level_ms, (unsigned long long)r->lost_frames,
	       (unsigned long long)r->gaps, (unsigned long long)o.refused,
	       (unsigned long long)o.breaks, o.worst, o.worst_swing_ppm);

	CHECK(r->running && r->measured, "%s: never measured", sc->name);
	CHECK(o.refused == 0, "%s: the ring refused %llu frames", sc->name,
	      (unsigned long long)o.refused);
	CHECK(r->lost_frames == 0, "%s: %llu frames lost", sc->name,
	      (unsigned long long)r->lost_frames);
	/* The measured drift — a least-squares slope — against the truth,
	 * over the last five minutes and the whole run. */
	CHECK(fabs(r->drift_ppm - expect) < 1.0, "%s: measured %+.2f, truth %+.2f", sc->name,
	      r->drift_ppm, expect);
	CHECK(fabs(r->run_drift_ppm - expect) < 1.0, "%s: run measured %+.2f", sc->name,
	      r->run_drift_ppm);
	/* The correction is the resampler's own count of frames in and out,
	 * so it differs from the drift by however far the level moved between
	 * the window's two ends. The level wobbles by a few tens of frames as
	 * OBS's and the sender's cadences slip against each other (a ~3-minute
	 * beat at 77 ppm), so: 1 ppm, plus 60 frames over the window. */
	const double tol = 1.0 + 60.0 / (r->window_seconds * RATE) * 1e6;
	/* The whole run also holds the loop taking the drift up at the start:
	 * the level moves by about drift / w before the integral catches up
	 * (a few tens of frames at 77 ppm, a hundred or so at 500). */
	const double takeup = 0.4 * RATE * fabs(expect) * 1e-6 * LUNALUX_DRIFT_LOOP_SECONDS /
			      (2.0 * M_PI);
	const double run_tol = 1.0 + (60.0 + takeup) / (r->run_seconds * RATE) * 1e6;
	CHECK(fabs(r->correction_ppm - expect) < tol, "%s: correcting %+.2f, truth %+.2f (±%.1f)",
	      sc->name, r->correction_ppm, expect, tol);
	CHECK(fabs(r->run_correction_ppm - expect) < run_tol, "%s: run correcting %+.2f (±%.1f)",
	      sc->name, r->run_correction_ppm, run_tol);
	const double target_ms = sc->target_ms ? sc->target_ms : LUNALUX_DRIFT_TARGET_MS;
	CHECK(fabs(r->level_ms - target_ms) < 2.0, "%s: low-water %.1f ms", sc->name, r->level_ms);
	CHECK(r->gaps <= sc->max_gaps, "%s: %llu gaps, at most %llu expected", sc->name,
	      (unsigned long long)r->gaps, (unsigned long long)sc->max_gaps);
	if (sc->max_gaps == 0) {
		CHECK(o.breaks == 0, "%s: the tone broke %llu times", sc->name,
		      (unsigned long long)o.breaks);
		/* Settled, the applied correction stays near the truth. The
		 * first version rang at ±400 ppm on a real machine (a loop too
		 * fast for the four seconds its level average lags by); the
		 * pitch never heard it, but the figures did. */
		CHECK(o.worst_swing_ppm < 150.0, "%s: the correction swings %.0f ppm from the truth",
		      sc->name, o.worst_swing_ppm);
	}
	else
		CHECK(r->gaps > 0, "%s: a stall the ring cannot hold was not counted as a gap",
		      sc->name);
}

/*
 * Without the loop — what shipped until OBS-07 — the same model drops
 * whole blocks. Kept as a check on the model itself: a simulation that
 * could not reproduce the bench's failure would prove nothing by passing.
 */
static void the_model_reproduces_the_bench(void)
{
	static struct sink sink;
	memset(&sink, 0, sizeof(sink));
	const double drift = 77.0, fps = 60.0, wire_second = 1.0 + drift * 1e-6;
	const double period = (double)BLOCK / RATE;
	float block[BLOCK] = {0};
	uint64_t tick = 0, pulled = 0;
	for (uint64_t k = 0; k < (uint64_t)(900.0 / period); k++) {
		const double now = (double)k * period;
		for (;;) {
			const double at = 0.1 + (double)tick / fps * wire_second;
			if (at > now)
				break;
			const uint64_t horizon = (uint64_t)((double)(tick + 1) * RATE / fps);
			for (; pulled < horizon; pulled++) {
				if (sink.read < sink.write)
					sink.read++;
				else
					sink.silence++;
			}
			tick++;
		}
		sink_push(&sink, block, BLOCK);
	}
	printf("  no loop, +77 ppm, 15 min: %llu frames refused (%llu blocks)\n",
	       (unsigned long long)sink.refused, (unsigned long long)(sink.refused / BLOCK));
	CHECK(sink.refused >= 2 * BLOCK, "the model did not reproduce the bench's drops");
}

int main(void)
{
	a_unit_step_changes_nothing();
	a_drifting_step_is_clean();
	the_model_reproduces_the_bench();

	const struct scenario cases[] = {
		/* The bench's class-248 converter, both ways round. */
		{"+77 ppm (OBS fast), 1080p60", 77.0, 0.0, 600.0, 60.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		{"-77 ppm (OBS slow), 1080p60", -77.0, 0.0, 300.0, 60.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		/* A tight GPS-locked grandmaster: the Mac's crystal alone. */
		{"+3 ppm, 1080p30", 3.0, 0.0, 300.0, 30.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		{"0 ppm", 0.0, 0.0, 180.0, 60.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		/* NTP slewing a system clock, at the top of what it does. */
		{"+500 ppm", 500.0, 0.0, 600.0, 60.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		/* Stalls the level's margin holds: a 50 ms sender stall every
		 * minute, OBS 16 ms late every 45 s. Nothing may be heard. */
		{"+77 ppm, stalls the margin holds", 77.0, 0.0, 300.0, 60.0, 0.050, 60.0, 0.016, 45.0,
		 0, 0, 0, 0, 0, 0},
		/* This machine's worst logged sender stall, 107 ms, every
		 * minute: longer than the engine's ring, so each is one gap —
		 * and only one, with nothing refused, lost or left late. */
		{"+77 ppm, 107 ms sender stalls", 77.0, 0.0, 300.0, 60.0, 0.107, 60.0, 0, 0, 4, 0, 0, 0, 0,
		 0},
		/* OBS a whole 40 ms late once a minute: the same, from the
		 * other side. */
		{"+5 ppm, OBS 40 ms late", 5.0, 0.0, 180.0, 60.0, 0, 0, 0.040, 60.0, 2, 0, 0, 0, 0, 0},
		/* A 10 ms step down in the level, once, a minute in: steered
		 * back without a gap, and without winding the drift estimate
		 * wrong for the rest of the run. */
		{"+77 ppm, a 10 ms event", 77.0, 0.0, 300.0, 60.0, 0, 0, 0, 0, 0, 60.0, 480, 0, 0, 0},
		/* The plugin's test offset, on clocks that agree. */
		{"test offset +77 on 0 ppm", 0.0, 77.0, 180.0, 60.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		/* OBS-15: the Normal margin against a 300 ms stall of OBS's own
		 * audio thread (the acceptance's synthetic case, modelled here
		 * first) — three times longer than Low's whole margin. Normal
		 * banks four times what Low does, but nothing banks past what
		 * it holds: past the margin, each stall still costs one
		 * counted hole, the same rule every other stall above obeys. */
		{"+0 ppm, Normal margin, 300 ms OBS stall", 0.0, 0.0, 200.0, 60.0, 0, 0, 0.300, 90.0, 2, 0,
		 0, 60.0, 120.0, 290.0},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
		run(&cases[i]);

	if (failures) {
		printf("%d failure(s)\n", failures);
		return 1;
	}
	printf("audio-drift: all passed\n");
	return 0;
}
