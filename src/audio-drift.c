/*
 * LunaLux OBS — holding OBS's audio to the media clock.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "audio-drift.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* The Kaiser window's shape. The sinc is full-band, so the window only
 * decides the passband's ripple and where, near 24 kHz, the response
 * gives out: at 12 the error is 114 dB or more below the tone anywhere
 * up to 20 kHz (measured in the test), against 98 dB at 9. */
#define KAISER_BETA 12.0

/* The widest a single step goes: the correction's clamp plus a test
 * offset's. Sizes every output buffer. */
#define STEP_LIMIT 0.01

#define HALF (LUNALUX_DRIFT_TAPS / 2)

/* ------------------------------------------------------------------ */
/* The resampler                                                       */
/* ------------------------------------------------------------------ */

/* The zeroth modified Bessel function, by its series. */
static double bessel_i0(double x)
{
	double sum = 1.0, term = 1.0;
	for (int k = 1; k < 64; k++) {
		term *= (x / (2.0 * k)) * (x / (2.0 * k));
		sum += term;
		if (term < sum * 1e-17)
			break;
	}
	return sum;
}

static double windowed_sinc(double u)
{
	const double v = u / HALF;
	if (v <= -1.0 || v >= 1.0)
		return 0.0;
	/* Exactly, at the integers: sin(pi * n) is not quite 0 in floating
	 * point, and row 0 has to be a pure delay. */
	if (u == floor(u))
		return u == 0.0 ? 1.0 : 0.0;
	const double sinc = sin(M_PI * u) / (M_PI * u);
	return sinc * bessel_i0(KAISER_BETA * sqrt(1.0 - v * v)) / bessel_i0(KAISER_BETA);
}

bool lunalux_resampler_init(struct lunalux_resampler *rs, size_t channels, size_t max_block)
{
	memset(rs, 0, sizeof(*rs));
	if (!channels || channels > LUNALUX_DRIFT_MAX_CHANNELS || !max_block)
		return false;
	rs->channels = channels;
	rs->kernel = malloc((size_t)(LUNALUX_DRIFT_PHASES + 1) * LUNALUX_DRIFT_TAPS * sizeof(float));
	rs->capacity = LUNALUX_DRIFT_TAPS + max_block + 1;
	rs->history = malloc(rs->capacity * channels * sizeof(float));
	if (!rs->kernel || !rs->history) {
		lunalux_resampler_free(rs);
		return false;
	}

	/* Row j is the kernel for an output at fractional position j/PHASES
	 * past input frame i; tap t reads input frame i - (HALF - 1) + t.
	 * Row 0 is exactly the unit impulse on tap HALF - 1 (a sinc at the
	 * integers), so a step of exactly 1 is a pure delay. Each row is
	 * normalised to unity gain at DC, so the level does not flutter as
	 * the position sweeps through the phases. */
	for (size_t j = 0; j <= LUNALUX_DRIFT_PHASES; j++) {
		const double frac = (double)j / LUNALUX_DRIFT_PHASES;
		float *row = rs->kernel + j * LUNALUX_DRIFT_TAPS;
		double sum = 0.0;
		double taps[LUNALUX_DRIFT_TAPS];
		for (size_t t = 0; t < LUNALUX_DRIFT_TAPS; t++) {
			taps[t] = windowed_sinc((double)t - (HALF - 1) - frac);
			sum += taps[t];
		}
		for (size_t t = 0; t < LUNALUX_DRIFT_TAPS; t++)
			row[t] = (float)(taps[t] / sum);
	}
	lunalux_resampler_reset(rs);
	return true;
}

void lunalux_resampler_free(struct lunalux_resampler *rs)
{
	free(rs->kernel);
	free(rs->history);
	memset(rs, 0, sizeof(*rs));
}

void lunalux_resampler_reset(struct lunalux_resampler *rs)
{
	/* HALF - 1 frames of silence behind the first input frame, and the
	 * first output lands exactly on it. */
	rs->frames = HALF - 1;
	memset(rs->history, 0, rs->frames * rs->channels * sizeof(float));
	rs->position = HALF - 1;
}

size_t lunalux_resampler_max_out(size_t frames)
{
	return (size_t)ceil((double)frames / (1.0 - STEP_LIMIT)) + 2;
}

size_t lunalux_resampler_run(struct lunalux_resampler *rs, const float *in, size_t frames,
			     double step, float *out, size_t out_capacity)
{
	const size_t ch = rs->channels;
	if (step < 1.0 - STEP_LIMIT)
		step = 1.0 - STEP_LIMIT;
	if (step > 1.0 + STEP_LIMIT)
		step = 1.0 + STEP_LIMIT;
	if (frames > rs->capacity - rs->frames)
		frames = rs->capacity - rs->frames; /* never, at the sizes init allows */
	memcpy(rs->history + rs->frames * ch, in, frames * ch * sizeof(float));
	rs->frames += frames;

	size_t made = 0;
	float coef[LUNALUX_DRIFT_TAPS];
	while (made < out_capacity) {
		const size_t i = (size_t)rs->position;
		if (i + HALF >= rs->frames)
			break; /* the kernel's right half is not here yet */
		const double phase = (rs->position - (double)i) * LUNALUX_DRIFT_PHASES;
		size_t j = (size_t)phase;
		if (j >= LUNALUX_DRIFT_PHASES)
			j = LUNALUX_DRIFT_PHASES - 1;
		const float between = (float)(phase - (double)j);
		const float *a = rs->kernel + j * LUNALUX_DRIFT_TAPS;
		const float *b = a + LUNALUX_DRIFT_TAPS;
		for (size_t t = 0; t < LUNALUX_DRIFT_TAPS; t++)
			coef[t] = a[t] + between * (b[t] - a[t]);

		const float *x = rs->history + (i - (HALF - 1)) * ch;
		float *y = out + made * ch;
		for (size_t c = 0; c < ch; c++) {
			float acc = 0.0f;
			for (size_t t = 0; t < LUNALUX_DRIFT_TAPS; t++)
				acc += coef[t] * x[t * ch + c];
			y[c] = acc;
		}
		made++;
		rs->position += step;
	}

	/* Keep only what the next output can still reach back to. */
	const size_t next = (size_t)rs->position;
	const size_t keep_from = next > HALF - 1 ? next - (HALF - 1) : 0;
	if (keep_from) {
		const size_t keep = rs->frames > keep_from ? rs->frames - keep_from : 0;
		memmove(rs->history, rs->history + keep_from * ch, keep * ch * sizeof(float));
		rs->frames = keep;
		rs->position -= (double)keep_from;
	}
	return made;
}

/* ------------------------------------------------------------------ */
/* The loop                                                            */
/* ------------------------------------------------------------------ */

bool lunalux_drift_init(struct lunalux_drift *d, uint32_t rate, size_t channels,
			size_t max_block, double test_ppm, double target_ms, double handoff_ms,
			double queue_ms)
{
	memset(d, 0, sizeof(*d));
	if (!rate || !channels || channels > LUNALUX_DRIFT_MAX_CHANNELS || !max_block)
		return false;
	if (target_ms <= 0.0 || handoff_ms <= target_ms || queue_ms <= 0.0)
		return false;
	d->rate = rate;
	d->channels = channels;
	d->target_frames = (size_t)((double)rate * target_ms / 1000.0);
	d->handoff_frames = (size_t)((double)rate * handoff_ms / 1000.0);
	d->test_ppm = test_ppm;

	/* `queue_ms` beyond what the ring takes, and always room for one
	 * more of the largest block. */
	d->queue_capacity = (size_t)((double)rate * queue_ms / 1000.0) +
			    lunalux_resampler_max_out(max_block);
	d->queue = malloc(d->queue_capacity * channels * sizeof(float));
	size_t controlled_block = max_block;
	if (test_ppm != 0.0) {
		d->test_out_capacity = lunalux_resampler_max_out(max_block);
		d->test_out = malloc(d->test_out_capacity * channels * sizeof(float));
		if (!d->test_out || !lunalux_resampler_init(&d->test_rs, channels, max_block)) {
			lunalux_drift_free(d);
			return false;
		}
		controlled_block = d->test_out_capacity;
	}
	if (!d->queue || !lunalux_resampler_init(&d->rs, channels, controlled_block)) {
		lunalux_drift_free(d);
		return false;
	}
	return true;
}

void lunalux_drift_free(struct lunalux_drift *d)
{
	lunalux_resampler_free(&d->rs);
	lunalux_resampler_free(&d->test_rs);
	free(d->queue);
	free(d->test_out);
	memset(d, 0, sizeof(*d));
}

static void sort_u32(uint32_t *v, size_t n)
{
	for (size_t i = 1; i < n; i++) {
		const uint32_t x = v[i];
		size_t j = i;
		for (; j > 0 && v[j - 1] > x; j--)
			v[j] = v[j - 1];
		v[j] = x;
	}
}

static void sort_f64(double *v, size_t n)
{
	for (size_t i = 1; i < n; i++) {
		const double x = v[i];
		size_t j = i;
		for (; j > 0 && v[j - 1] > x; j--)
			v[j] = v[j - 1];
		v[j] = x;
	}
}

static double clamp(double x, double limit)
{
	return x > limit ? limit : x < -limit ? -limit : x;
}

/* A settled second into the history and the whole run's sums. */
static void remember(struct lunalux_drift *d, const struct lunalux_drift_snapshot *now)
{
	if (!d->have_first) {
		d->first = *now;
		d->have_first = true;
	}
	const double x = now->in - d->first.in, y = now->offset - d->first.offset;
	d->run_n += 1.0;
	d->run_x += x;
	d->run_y += y;
	d->run_xx += x * x;
	d->run_xy += x * y;
	d->history[d->history_head] = *now;
	d->history_head = (d->history_head + 1) % LUNALUX_DRIFT_HISTORY;
	if (d->history_count < LUNALUX_DRIFT_HISTORY)
		d->history_count++;
}

/*
 * One second's worth of observations, closed: steer, and remember.
 *
 * The level is a sawtooth of two cadences: OBS pushes 21 ms at a time,
 * and the sender pulls up to one video frame ahead in a burst. Its bottom
 * — the low-water mark, the 10th percentile — is the margin that matters,
 * and it is what is reported. But it is steered by its mean over the last
 * few seconds: a percentile of a sawtooth jumps from tooth to tooth as the
 * cadences slip against each other, and a loop steering by it turns those
 * jumps into tens of ppm of wander. The mean averages them away. Priming
 * set the mean's target where the low-water mark lands on target.
 *
 * The loop is second order: the level integrates the ratio error, and the
 * controller is PI. With the error in seconds, the gains for a natural
 * frequency w and damping 1 are 2w and w^2 (times 1e6 for ppm).
 */
static void close_window(struct lunalux_drift *d)
{
	const size_t n = d->window_n;
	double offset[LUNALUX_DRIFT_WINDOW_MAX];
	memcpy(offset, d->window_offset, n * sizeof(offset[0]));
	sort_f64(offset, n);
	const double median_offset = offset[n / 2];

	uint32_t level[LUNALUX_DRIFT_RECENT_MAX];
	size_t m = 0;
	double sum = 0.0;
	const double since = d->in_total - LUNALUX_DRIFT_LOW_WATER_SECONDS * (double)d->rate;
	for (size_t k = 0; k < d->recent_count; k++) {
		const size_t at = (d->recent_head + LUNALUX_DRIFT_RECENT_MAX - 1 - k) %
				  LUNALUX_DRIFT_RECENT_MAX;
		if (d->recent_at[at] < since)
			break;
		level[m++] = d->recent_level[at];
		sum += d->recent_level[at];
	}
	const double mean = sum / (double)m;
	d->mean_frames = mean;
	d->steps++;
	sort_u32(level, m);
	d->level_frames = level[m / 10];
	const double seconds = (d->in_total - d->window_start) / d->rate;

	const double w = 2.0 * M_PI / LUNALUX_DRIFT_LOOP_SECONDS;
	const double error = (mean - d->target_mean) / d->rate;
	const double proportional = 2.0 * w * 1e6 * error;
	/* Integrate only what looks like drift. A level more than
	 * LUNALUX_DRIFT_EVENT_MS off target is an event (OBS late and not
	 * catching up, a sender stall), and winding it into the integral
	 * would steer for a drift that is not there long after the event has
	 * passed. Nor while the output is pinned at the clamp, for the same
	 * reason. */
	const bool saturated = fabs(d->integral_ppm + proportional) >= LUNALUX_DRIFT_MAX_PPM;
	const bool settling = d->in_total < LUNALUX_DRIFT_SETTLE_SECONDS * (double)d->rate;
	if (fabs(error) < LUNALUX_DRIFT_EVENT_MS / 1000.0 && !saturated && !settling)
		d->integral_ppm =
			clamp(d->integral_ppm + w * w * 1e6 * error * seconds, LUNALUX_DRIFT_MAX_PPM);
	d->applied_ppm = clamp(d->integral_ppm + proportional, LUNALUX_DRIFT_MAX_PPM);

	/* Remembered only once the loop has settled: the level starts below
	 * its target (priming lands on an instant, the target is a low-water
	 * mark), and the seconds it takes to get there are the loop finding
	 * its feet, not the clocks' drift. */
	if (d->in_total < LUNALUX_DRIFT_SETTLE_SECONDS * (double)d->rate)
		goto done;
	/* An event — OBS a block short, a sender that pulled what it did not
	 * owe — is a step in the wire's offset from one second to the next,
	 * which no clock makes. It is set aside: both figures are about the
	 * clocks. The drift's slope is taken across it as if it had not
	 * happened, and the correction does not count the frames the loop
	 * then added or took to bring the level back (the step's size).
	 *
	 * Each second is held back one more before it is remembered, because
	 * a one-second median can split an instantaneous step across two
	 * seconds (96 frames, then 384, in the test): when the second part
	 * is an event, a same-way step above the level's staircase noise
	 * (~32 frames) in the second before is the same event. */
	struct lunalux_drift_snapshot now = {
		.in = d->in_total,
		.out = d->out_total,
		.offset = median_offset - d->event_frames,
		.events = d->event_frames,
	};
	double step = 0.0;
	if (d->have_pending) {
		step = now.offset - d->pending.offset;
		if (fabs(step) > LUNALUX_DRIFT_EVENT_FRAMES) {
			double event = step;
			/* Above the staircase's ~32-frame steps, the same way. */
			if (fabs(d->pending_step) > 50.0 &&
			    (d->pending_step > 0.0) == (step > 0.0)) {
				event += d->pending_step;
				d->pending.offset -= d->pending_step;
				d->pending.events += d->pending_step;
			}
			d->event_frames += event;
			d->events++;
			now.offset = median_offset - d->event_frames;
			now.events = d->event_frames;
			step = now.offset - d->pending.offset;
		}
		remember(d, &d->pending);
	}
	d->pending = now;
	d->pending_step = step;
	d->have_pending = true;

done:
	d->window_n = 0;
	d->window_start = d->in_total;
}

static void queue_zeros(struct lunalux_drift *d, size_t frames)
{
	if (frames > d->queue_capacity - d->queue_frames)
		frames = d->queue_capacity - d->queue_frames;
	memset(d->queue + d->queue_frames * d->channels, 0, frames * d->channels * sizeof(float));
	d->queue_frames += frames;
	d->produced_total += (double)frames;
}

/* The 10th percentile of this second's level, and forget the second. */
static double low_water(struct lunalux_drift *d)
{
	uint32_t level[LUNALUX_DRIFT_WINDOW_MAX];
	memcpy(level, d->window_level, d->window_n * sizeof(level[0]));
	sort_u32(level, d->window_n);
	return level[d->window_n / 10];
}

void lunalux_drift_take(struct lunalux_drift *d, const float *in, size_t frames,
			uint32_t sink_fill, uint64_t sink_silence)
{
	if (!d->queue || !frames)
		return;

	if (d->phase == LUNALUX_DRIFT_WAITING) {
		/* The wire has not asked for anything yet. */
		if (sink_silence == 0)
			return;
		d->phase = LUNALUX_DRIFT_PRIMING;
		d->silence_base = d->silence_last = sink_silence;
		d->priming_frames = 0;
		d->window_n = 0;
		const size_t level = sink_fill + d->queue_frames;
		if (level < d->target_frames)
			queue_zeros(d, d->target_frames - level);
	}

	if (d->phase == LUNALUX_DRIFT_PRIMING) {
		/*
		 * One second of silence, at exactly OBS's cadence, to find
		 * where the level's low-water mark sits with this machine's
		 * timing — then set it on the target, in silence, before the
		 * first real sample. Priming to the target at one instant
		 * lands the low-water mark below it (by the sawtooth of OBS's
		 * blocks against the sender's frame-ahead pulls), and the loop
		 * would spend its first half-minute filling it with sound
		 * that should have been on time.
		 */
		if (d->window_n < LUNALUX_DRIFT_WINDOW_MAX)
			d->window_level[d->window_n++] = (uint32_t)(sink_fill + d->queue_frames);
		queue_zeros(d, frames);
		d->priming_frames += frames;
		d->silence_last = sink_silence;
		if (d->priming_frames < d->rate && d->window_n < LUNALUX_DRIFT_WINDOW_MAX)
			return;
		/* The low-water mark is what must be on target, but it is a
		 * poor thing to steer by: a percentile of a sawtooth jumps
		 * between the sawtooth's teeth as the two cadences slip against
		 * each other. The mean does not. So the loop steers the mean,
		 * to wherever it sits when the low-water mark is on target —
		 * which this second of silence has just measured. */
		double sum = 0.0;
		for (size_t k = 0; k < d->window_n; k++)
			sum += d->window_level[k];
		const double mean = sum / (double)d->window_n;
		const double low = low_water(d);
		const double top_up = low < (double)d->target_frames ? (double)d->target_frames - low : 0.0;
		if (top_up > 0.0)
			queue_zeros(d, (size_t)top_up);
		d->target_mean = mean + top_up;
		d->level_frames = low + top_up;
		d->phase = LUNALUX_DRIFT_RUNNING;
		d->lowest_frames = UINT32_MAX;
		d->silence_base = d->silence_last = sink_silence;
		d->window_n = 0;
		d->recent_count = 0;
		d->window_start = d->in_total;
		lunalux_resampler_reset(&d->rs);
		if (d->test_out)
			lunalux_resampler_reset(&d->test_rs);
		/* A resampler holds back half its kernel: its first block comes
		 * out HALF frames short, and the level would drop by that much
		 * the moment the sound starts — under the target priming just
		 * measured, which the loop would then spend its first minute
		 * refilling with a correction that is not the drift. That much
		 * more silence ahead of the first sample keeps the level
		 * continuous. Twice, with the test stage in front. */
		queue_zeros(d, (size_t)HALF * (d->test_out ? 2 : 1));
		/* The wire's consumption is counted from here: what is waiting
		 * now (the priming silence) is what it takes first. */
		d->produced_total = (double)(sink_fill + d->queue_frames);
		return;
	}

	/* The ring ran dry since the last block: the wire has already sent
	 * silence where sound should have been. OBS late with a block, or the
	 * sender catching up on a stall longer than the ring holds. Either
	 * way the sound that belonged in the hole arrives after it — OBS
	 * catches up, or it was waiting in the queue — and sending it would
	 * put everything after the hole that much late, for good. So it is
	 * owed: the next frames that come through are discarded until the
	 * debt is paid, and the hole *replaces* the sound rather than
	 * delaying it. One gap, counted, and the picture and sound stay
	 * where they were. */
	if (sink_silence > d->silence_last) {
		d->gaps++;
		d->gap_frames += sink_silence - d->silence_last;
		d->debt_frames += sink_silence - d->silence_last;
	}
	d->silence_last = sink_silence;

	/* What the wire has consumed since priming: everything that entered
	 * the queue, less what is still waiting (here or in the ring), plus
	 * the silence it took instead. Against what OBS made, its slope is
	 * the drift. Observed before this block goes in. */
	const double level = (double)sink_fill + (double)d->queue_frames;
	if ((uint32_t)level < d->lowest_frames)
		d->lowest_frames = (uint32_t)level;
	const double consumed =
		d->produced_total - level + (double)(sink_silence - d->silence_base);
	if (d->window_n < LUNALUX_DRIFT_WINDOW_MAX)
		d->window_offset[d->window_n++] = consumed - d->in_total;
	d->recent_level[d->recent_head] = (uint32_t)level;
	d->recent_at[d->recent_head] = d->in_total;
	d->recent_head = (d->recent_head + 1) % LUNALUX_DRIFT_RECENT_MAX;
	if (d->recent_count < LUNALUX_DRIFT_RECENT_MAX)
		d->recent_count++;

	/* The test stage first, if there is one: OBS made to look fast. */
	if (d->test_out) {
		frames = lunalux_resampler_run(&d->test_rs, in, frames, 1.0 / (1.0 + d->test_ppm * 1e-6),
					       d->test_out, d->test_out_capacity);
		in = d->test_out;
	}

	const size_t room = d->queue_capacity - d->queue_frames;
	if (lunalux_resampler_max_out(frames) > room) {
		/* A stall longer than the queue holds. The block is lost whole
		 * and counted, and left out of `in_total` as well as out of
		 * what the wire consumes, so the two figures do not read a
		 * loss as a drift. The resampler starts again after it. */
		d->lost_frames += frames;
		lunalux_resampler_reset(&d->rs);
	} else {
		const double step = 1.0 + d->applied_ppm * 1e-6;
		const size_t made = lunalux_resampler_run(&d->rs, in, frames, step,
							  d->queue + d->queue_frames * d->channels, room);
		d->queue_frames += made;
		d->in_total += (double)frames;
		d->out_total += (double)made;
		d->produced_total += (double)made;
	}

	if (d->debt_frames && d->queue_frames) {
		const size_t paid =
			d->debt_frames < d->queue_frames ? (size_t)d->debt_frames : d->queue_frames;
		lunalux_drift_release(d, paid);
		d->debt_frames -= paid;
		d->produced_total -= (double)paid;
	}

	if (d->in_total - d->window_start >= (double)d->rate ||
	    d->window_n == LUNALUX_DRIFT_WINDOW_MAX)
		close_window(d);
}

size_t lunalux_drift_ready(const struct lunalux_drift *d, uint32_t sink_fill, size_t max,
			   const float **frames)
{
	*frames = d->queue;
	if (!d->queue || sink_fill >= d->handoff_frames)
		return 0;
	size_t n = d->handoff_frames - sink_fill;
	if (n > d->queue_frames)
		n = d->queue_frames;
	if (n > max)
		n = max;
	return n;
}

void lunalux_drift_release(struct lunalux_drift *d, size_t frames)
{
	if (frames > d->queue_frames)
		frames = d->queue_frames;
	d->queue_frames -= frames;
	memmove(d->queue, d->queue + frames * d->channels,
		d->queue_frames * d->channels * sizeof(float));
}

/* Drift from a least-squares slope of the wire's offset against OBS's
 * frames: the wire consumed `1 + slope` frames for every one OBS made. */
static double drift_of(double n, double sx, double sy, double sxx, double sxy)
{
	const double var = sxx - sx * sx / n;
	if (n < 2.0 || var <= 0.0)
		return 0.0;
	const double slope = (sxy - sx * sy / n) / var;
	return -slope / (1.0 + slope) * 1e6;
}

/* What the resampler did: frames in against frames out, exactly. */
static double correction_of(const struct lunalux_drift_snapshot *from,
			    const struct lunalux_drift_snapshot *to)
{
	/* An event of J frames made the loop put J more out than the clocks
	 * asked for (or J fewer), to bring the level back. */
	const double in = to->in - from->in;
	const double out = to->out - from->out - (to->events - from->events);
	return out > 0.0 ? (in / out - 1.0) * 1e6 : 0.0;
}

void lunalux_drift_report(const struct lunalux_drift *d, struct lunalux_drift_report *out)
{
	memset(out, 0, sizeof(*out));
	out->running = d->phase == LUNALUX_DRIFT_RUNNING;
	out->applied_ppm = d->applied_ppm;
	out->level_ms = d->rate ? d->level_frames * 1000.0 / d->rate : 0.0;
	out->lowest_ms = d->rate && d->lowest_frames != UINT32_MAX
				 ? d->lowest_frames * 1000.0 / d->rate
				 : 0.0;
	out->lost_frames = d->lost_frames;
	out->gaps = d->gaps;
	out->gap_frames = d->gap_frames;
	out->test_ppm = d->test_ppm;
	out->steps = d->steps;
	out->events = d->events;
	out->event_frames = d->event_frames;
	out->mean_ms = d->rate ? d->mean_frames * 1000.0 / d->rate : 0.0;
	out->target_mean_ms = d->rate ? d->target_mean * 1000.0 / d->rate : 0.0;
	out->integral_ppm = d->integral_ppm;
	if (d->history_count < 2 || !d->rate)
		return;

	const size_t oldest = (d->history_head + LUNALUX_DRIFT_HISTORY - d->history_count) %
			      LUNALUX_DRIFT_HISTORY;
	const struct lunalux_drift_snapshot *from = &d->history[oldest];
	const struct lunalux_drift_snapshot *to =
		&d->history[(d->history_head + LUNALUX_DRIFT_HISTORY - 1) % LUNALUX_DRIFT_HISTORY];
	double n = 0.0, sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
	for (size_t k = 0; k < d->history_count; k++) {
		const struct lunalux_drift_snapshot *p =
			&d->history[(oldest + k) % LUNALUX_DRIFT_HISTORY];
		const double x = p->in - from->in, y = p->offset - from->offset;
		n += 1.0;
		sx += x;
		sy += y;
		sxx += x * x;
		sxy += x * y;
	}
	out->drift_ppm = drift_of(n, sx, sy, sxx, sxy);
	out->correction_ppm = correction_of(from, to);
	out->window_seconds = (to->in - from->in) / d->rate;
	out->measured = out->window_seconds >= LUNALUX_DRIFT_MEASURE_SECONDS;
	out->run_drift_ppm = drift_of(d->run_n, d->run_x, d->run_y, d->run_xx, d->run_xy);
	out->run_correction_ppm = correction_of(&d->first, to);
	out->run_seconds = (to->in - d->first.in) / d->rate;
}
