/*
 * LunaLux OBS — holding OBS's audio to the media clock.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * # The problem (OBS-07)
 *
 * OBS makes its mix on **this Mac's clock**: libobs's audio thread sleeps
 * to `os_gettime_ns`, which is `mach_absolute_time`, and hands an output
 * 1024 sample frames per tick. The wire runs on the **media clock**, which
 * is the grandmaster's when this machine's PTP service is locked. The
 * engine's ring sits between them: OBS pushes, the sender pulls, and
 * nothing held the level in between.
 *
 * The 2026-09-23 bench ran that for 9.3 hours: 123,904 sample frames
 * refused because the ring was full, **and** 131,760 frames of silence
 * sent because it was empty. The two nearly cancel — over the run the wire
 * took within 0.2 ppm of what OBS made — so the clocks were not far apart
 * on average. What was missing was a level: with nothing steering it, the
 * ring wandered into one wall and then the other (a sender stall, an OBS
 * hiccup, the clock's own wander), and each wall is a whole-block gap.
 *
 * # What this does
 *
 * 1. **Resamples**, continuously, at a ratio a hair either side of 1. Not
 *    drift trimming (dropping or repeating single samples): at 77 ppm that
 *    is 3.7 waveform discontinuities a second, which a tone shows and a
 *    trained ear hears on anything tonal. The resampler is a 64-tap
 *    Kaiser-windowed sinc, run on the *mix* (OBS's widest is 8 channels)
 *    before any carve fans it out to 16. At 48 kHz stereo that is a few
 *    million multiply-adds a second — noise beside the video path.
 * 2. **Steers the ratio from the level.** A PI controller holds the
 *    ring's low-water mark at LUNALUX_DRIFT_TARGET_MS above empty. It
 *    steers by the level's four-second mean rather than the low-water
 *    mark itself (see `close_window`), set where the mean sits when the
 *    low-water mark is on target. Its answer is the correction.
 * 3. **Never throws a block away for want of room.** What the ring cannot
 *    take yet waits in a queue here and goes in when there is room. A
 *    sender that stalls catches up afterwards (it sends every packet it
 *    owes, late), so a stall costs latency for a moment, not sound.
 * 4. **Measures, separately, what it is correcting.** The drift is what
 *    the *wire* took against what OBS made, from the engine's own counters;
 *    the correction is what the resampler did, from its own. When the
 *    level is held they agree, and the panel and log show both.
 *
 * Nothing here knows about libobs or the engine: the host hands it blocks
 * and the sink's two counters, so the whole loop runs in a unit test
 * against a model of the ring, for simulated hours.
 */

/* The resampler's length. Even. With the window in audio-drift.c, 64
 * taps keeps the error 114 dB or more below the signal to 20 kHz; half of
 * it (0.67 ms at 48 kHz) is the latency it adds. */
#define LUNALUX_DRIFT_TAPS 64
/* Fractional positions tabulated; the ones between are interpolated. */
#define LUNALUX_DRIFT_PHASES 1024
/* OBS's widest layout is 7.1. */
#define LUNALUX_DRIFT_MAX_CHANNELS 8

/* The furthest the correction goes: 0.2%, 3.5 cents — inaudible as pitch,
 * and wider than any crystal (tens of ppm) or NTP slew (up to 500 ppm) a
 * sender will meet. A mismatch beyond it is a misconfiguration, not a
 * drift, and shows as the level walking away. */
#define LUNALUX_DRIFT_MAX_PPM 2000.0

/*
 * How far above empty the ring's low-water mark is held (OBS-15: the
 * output's *Audio safety margin* setting), the most this puts into the
 * ring at once, and what waits here when the ring is at that bound — now
 * three of `lunalux_drift_init`'s own arguments rather than fixed macros,
 * so a host can choose. The values below are the **Low** preset: this
 * plugin's behaviour before OBS-15, and what `lunalux-output.c` still
 * passes for it.
 *
 * The other two presets (Normal, the default; High) are computed from the
 * same three-way relationship Low's own numbers already show:
 *
 *   handoff = target + 60   (OBS's own ~21 ms block, and the frame the
 *                             sender pulls ahead catching up after a
 *                             stall — the shape of the two sides' timing,
 *                             not the margin choice)
 *   ring    = handoff + 20  (headroom under the engine's ring so a push
 *                             is never refused)
 *   queue   = handoff + 170 (how much further a *sender*-side stall — not
 *                             an OBS one — is waited out beyond hand-off)
 *
 * `lunalux-output.c`'s `margin_of` is where the three presets are named.
 */
#define LUNALUX_DRIFT_TARGET_MS 20
#define LUNALUX_DRIFT_HANDOFF_MS 80
#define LUNALUX_DRIFT_QUEUE_MS 250

/* The loop's natural period, in seconds. It steers by a four-second mean
 * of the level, which lags by about two and a half seconds, and a loop
 * must cross over well below where that lag eats its phase margin. At 30
 * s it rang — ±400 ppm on an 11 s cycle, measured on prawnstar with
 * LUNALUX_OBS_AUDIO_TRACE — never heard, but it made the figures noise.
 * At 90 s the margin is about 55 degrees. The cost is slower take-up of a
 * drift that changes suddenly: the level moves ~20 frames taking up
 * 77 ppm, ~2.5 ms taking up 500. */
#define LUNALUX_DRIFT_LOOP_SECONDS 90.0

/* A level this far off its target is an event, not a drift: the loop
 * steers it back with its proportional term alone and leaves the integral
 * — its estimate of the drift — untouched. A real drift never moves the
 * level this far while the loop is taking it up (~0.4 ms at 77 ppm,
 * ~2.5 ms at 500). On prawnstar an event of 10 ms, no gap, was seen in
 * the third of three 45 s runs; integrated, it wound the drift estimate
 * 400 ppm wrong for minutes. */
#define LUNALUX_DRIFT_EVENT_MS 5

/* A step this big in the wire's offset from one second to the next is an
 * event, not the clocks: even 2000 ppm moves it under 100 frames a
 * second, and the sender's per-frame staircase makes steps of a few tens
 * (on prawnstar one of 163 was seen with nothing happening). 300 frames
 * is 6 ms at 48 kHz; the event it is for was 10. */
#define LUNALUX_DRIFT_EVENT_FRAMES 300.0

/* The panel's measurement window: one snapshot a second, five minutes. */
#define LUNALUX_DRIFT_HISTORY 301
/* Seconds after priming before anything is measured — and before the
 * loop's integral starts. Priming finds the level's target from one second
 * of it, to within a millisecond or two; integrated, that error winds the
 * drift estimate tens of ppm wrong for minutes (seen on prawnstar: -76 ppm
 * against a +77 truth, twenty seconds in). The proportional term alone
 * settles the level onto its target first (time constant ~7 s), and the
 * integral starts from there. */
#define LUNALUX_DRIFT_SETTLE_SECONDS 20
/* A figure is not reported until it spans this much. The sender pulls a
 * video frame of audio at a time, so the level is seen through a staircase
 * — at 60 fps against OBS's 21 ms blocks, in steps of about 32 frames —
 * and a window must span several steps before its slope means anything.
 * A minute is good to a few ppm; five minutes to about one; an hour to a
 * fraction of one. */
#define LUNALUX_DRIFT_MEASURE_SECONDS 60

/* Samples of the level kept per one-second window. */
#define LUNALUX_DRIFT_WINDOW_MAX 256
/* The level is averaged over this many seconds, sliding. OBS's 1024-frame
 * blocks and the sender's per-frame pulls beat with a period of about half
 * a second (25,600 frames at 60 fps); four seconds spans enough beats that
 * where a window starts in the pattern stops mattering. */
#define LUNALUX_DRIFT_LOW_WATER_SECONDS 4
#define LUNALUX_DRIFT_RECENT_MAX 1024

/* A streaming fractional-rate resampler over interleaved float. */
struct lunalux_resampler {
	size_t channels;
	/* (PHASES + 1) rows of TAPS coefficients; row j is the kernel for a
	 * fractional position j / PHASES. */
	float *kernel;
	/* The input not yet consumed, plus the TAPS/2 - 1 frames of past the
	 * next output still needs. `capacity` frames. */
	float *history;
	size_t capacity;
	size_t frames;
	/* The next output frame's position in `history`, in input frames. */
	double position;
};

bool lunalux_resampler_init(struct lunalux_resampler *rs, size_t channels, size_t max_block);
void lunalux_resampler_free(struct lunalux_resampler *rs);
/* Forget all input; the next output starts from silence. */
void lunalux_resampler_reset(struct lunalux_resampler *rs);
/* The most output frames `frames` of input can produce at any step this
 * module uses. */
size_t lunalux_resampler_max_out(size_t frames);
/*
 * Resample one block. `step` is input frames per output frame: above 1
 * makes fewer frames (the source is fast), below 1 more. Returns the frames
 * written to `out`, which has room for `out_capacity`.
 */
size_t lunalux_resampler_run(struct lunalux_resampler *rs, const float *in, size_t frames,
			     double step, float *out, size_t out_capacity);

/* What the loop has measured and done, for the panel and the log. */
struct lunalux_drift_report {
	/* False until the wire has started pulling and the level is primed
	 * (about a second after the transmission starts). */
	bool running;
	/* Whether the window below spans LUNALUX_DRIFT_MEASURE_SECONDS. */
	bool measured;
	/* Over the last (up to) five minutes. Drift: how much faster OBS
	 * makes sound than the wire takes it, ppm. Correction: how much the
	 * resampler took out, ppm. Positive both when OBS is fast. */
	double drift_ppm;
	double correction_ppm;
	double window_seconds;
	/* The same two over the whole transmission since the level was
	 * primed. */
	double run_drift_ppm;
	double run_correction_ppm;
	double run_seconds;
	/* The correction being applied this second (the figures above are
	 * what it averaged to). */
	double applied_ppm;
	/* The low-water mark the controller holds, as of the last second. */
	double level_ms;
	/* The lowest the level has been since priming — how close the ring
	 * came to running dry. What the margin is for; if it reaches 0, a gap
	 * is counted below. */
	double lowest_ms;
	/* Sound that did not reach the wire as sound, since priming:
	 * frames the queue had no room for (a stall longer than it holds),
	 * and gaps the wire filled with silence because the ring ran dry. */
	uint64_t lost_frames;
	uint64_t gaps;
	uint64_t gap_frames;
	/* A test offset in force (LUNALUX_OBS_AUDIO_TEST_PPM), else 0. */
	double test_ppm;
	/* Steps in the level that were not the clocks — OBS short a block's
	 * worth, a sender that pulled more than it owed — since priming. They
	 * are set aside from both figures above, which are about the clocks,
	 * and counted here. */
	uint64_t events;
	double event_frames;
	/* The loop's own state as of its last one-second step, for a trace:
	 * the steps taken, the level's mean it steers and its target, and the
	 * integral term. */
	uint64_t steps;
	double mean_ms;
	double target_mean_ms;
	double integral_ppm;
};

struct lunalux_drift_snapshot {
	double in;     /* frames into the controlled resampler */
	double out;    /* frames it made */
	double offset; /* what the wire has consumed, minus `in` (median),
			* less every event so far */
	double events; /* the events so far, frames (see `close_window`) */
};

struct lunalux_drift {
	uint32_t rate;
	size_t channels;
	size_t target_frames;
	size_t handoff_frames;

	struct lunalux_resampler rs;
	/* A fixed-ratio stage ahead of `rs` that makes OBS look `test_ppm`
	 * fast, for exercising the loop on a machine whose clocks agree.
	 * Unused (and unallocated) unless a test offset is set. */
	double test_ppm;
	struct lunalux_resampler test_rs;
	float *test_out;
	size_t test_out_capacity;

	/* Resampled frames waiting for room in the sink. */
	float *queue;
	size_t queue_frames;
	size_t queue_capacity;

	enum { LUNALUX_DRIFT_WAITING, LUNALUX_DRIFT_PRIMING, LUNALUX_DRIFT_RUNNING } phase;
	size_t priming_frames;
	uint64_t silence_base;
	uint64_t silence_last;
	double in_total;       /* frames into `rs` since priming */
	double out_total;      /* frames `rs` made since priming */
	double produced_total; /* frames put in the queue: `out_total` + priming */
	uint64_t lost_frames;
	uint64_t gaps;
	uint64_t gap_frames;
	/* Frames still to be discarded for a gap already sent (see `take`). */
	uint64_t debt_frames;

	/* This second's observations. */
	uint32_t window_level[LUNALUX_DRIFT_WINDOW_MAX];
	double window_offset[LUNALUX_DRIFT_WINDOW_MAX];
	size_t window_n;
	double window_start;
	/* The last few seconds of the level, for the low-water mark: the
	 * level, and `in_total` when it was seen. */
	uint32_t recent_level[LUNALUX_DRIFT_RECENT_MAX];
	double recent_at[LUNALUX_DRIFT_RECENT_MAX];
	size_t recent_head, recent_count;

	double integral_ppm;
	double applied_ppm;
	/* The low-water mark, as of the last second, for the report. */
	double level_frames;
	/* The lowest level seen since priming. */
	uint32_t lowest_frames;
	/* What the loop steers: the level's mean, to where priming found it
	 * sits with the low-water mark on target. */
	double target_mean;
	double mean_frames;
	uint64_t steps;

	struct lunalux_drift_snapshot history[LUNALUX_DRIFT_HISTORY];
	size_t history_head; /* where the next one goes */
	size_t history_count;
	struct lunalux_drift_snapshot first;
	bool have_first;
	/* The whole run's least-squares sums, relative to `first`. */
	double run_n, run_x, run_y, run_xx, run_xy;
	/* Events set aside, and their total, in frames of offset. */
	uint64_t events;
	double event_frames;
	/* The last second, held back one more before it is remembered (see
	 * `close_window`), and its step from the one before. */
	struct lunalux_drift_snapshot pending;
	double pending_step;
	bool have_pending;
};

/*
 * `max_block` is the largest block the host will hand over. `test_ppm` is
 * 0 for real use. `target_ms`, `handoff_ms` and `queue_ms` are the three
 * quantities `LUNALUX_DRIFT_TARGET_MS` and its two neighbours named before
 * OBS-15 — pass those for the Low preset, or `margin_of`'s Normal/High
 * (`lunalux-output.c`) for a deeper one. Allocates; call it off the audio
 * thread.
 */
bool lunalux_drift_init(struct lunalux_drift *d, uint32_t rate, size_t channels,
			size_t max_block, double test_ppm, double target_ms, double handoff_ms,
			double queue_ms);
void lunalux_drift_free(struct lunalux_drift *d);

/*
 * One block of the host's audio, `frames` × `channels` interleaved.
 *
 * `sink_fill` and `sink_silence` are the ring's buffered frames and its
 * running count of silence sent, read just before this call. Until the
 * silence count first moves — the wire has started and found the ring
 * empty — blocks are discarded: before that there is nowhere for them to
 * go but a ring that would fill and refuse. Then the level is primed and
 * everything after goes through.
 *
 * Bounded work, no allocation: safe on the host's audio thread.
 */
void lunalux_drift_take(struct lunalux_drift *d, const float *in, size_t frames,
			uint32_t sink_fill, uint64_t sink_silence);

/*
 * The frames to hand the sink now, at most `max`, given its fill: as many
 * as are queued, up to the hand-off bound. Returns the count and points
 * `frames` at them (interleaved, `channels` wide).
 */
size_t lunalux_drift_ready(const struct lunalux_drift *d, uint32_t sink_fill, size_t max,
			   const float **frames);
/* The sink took the first `frames` of what `lunalux_drift_ready` offered. */
void lunalux_drift_release(struct lunalux_drift *d, size_t frames);

void lunalux_drift_report(const struct lunalux_drift *d, struct lunalux_drift_report *out);
