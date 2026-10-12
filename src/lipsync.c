/*
 * LunaLux OBS — how long the output's picture waits for its sound.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "lipsync.h"

#include <math.h>
#include <string.h>

/* Smoothing: about a second of blocks (47 a second) and of frames. */
#define SOUND_WEIGHT (1.0 / 32.0)
#define PICTURE_WEIGHT (1.0 / 64.0)

void ll_lipsync_init(struct ll_lipsync *l, uint64_t period_ns)
{
	memset(l, 0, sizeof(*l));
	l->period_ns = period_ns;
}

/* One measurement into a smoothed value, unless it is an outlier — see
 * LL_LIPSYNC_OUTLIER_FRAMES. */
static void smooth(struct ll_lipsync *l, double *value, bool *have, uint64_t *out_since,
		   double sample, double weight, uint64_t now_ns)
{
	if (!*have) {
		*value = sample;
		*have = true;
		*out_since = 0;
		return;
	}
	const double gate = LL_LIPSYNC_OUTLIER_FRAMES * (double)l->period_ns;
	if (fabs(sample - *value) <= gate) {
		*value += (sample - *value) * weight;
		*out_since = 0;
		return;
	}
	l->set_aside++;
	if (!*out_since) {
		*out_since = now_ns;
	} else if (now_ns - *out_since >= LL_LIPSYNC_PERSIST_NS) {
		*value = sample;
		*out_since = 0;
	}
}

void ll_lipsync_sound(struct ll_lipsync *l, int64_t age_ns, uint64_t now_ns)
{
	if (!l->have_sound)
		l->sound_since_ns = now_ns;
	smooth(l, &l->sound_ns, &l->have_sound, &l->sound_out_since_ns, (double)age_ns,
	       SOUND_WEIGHT, now_ns);
}

void ll_lipsync_picture(struct ll_lipsync *l, int64_t age_ns, uint64_t now_ns)
{
	if (!l->have_picture)
		l->picture_since_ns = now_ns;
	smooth(l, &l->picture_in_ns, &l->have_picture, &l->picture_out_since_ns, (double)age_ns,
	       PICTURE_WEIGHT, now_ns);
}

void ll_lipsync_sender(struct ll_lipsync *l, int64_t wait_ns)
{
	l->sender_wait_ns = (double)wait_ns;
	l->have_sender = true;
}

double ll_lipsync_gap_ns(const struct ll_lipsync *l)
{
	if (!l->have_sound || !l->have_picture)
		return 0.0;
	return l->sound_ns - (l->picture_in_ns + l->sender_wait_ns);
}

double ll_lipsync_left_ns(const struct ll_lipsync *l)
{
	if (!l->have_sound || !l->have_picture)
		return 0.0;
	return ll_lipsync_gap_ns(l) - (double)l->hold * (double)l->period_ns;
}

static uint32_t frames_for(const struct ll_lipsync *l, double gap_ns)
{
	if (gap_ns <= 0.0 || !l->period_ns)
		return 0;
	const double frames = floor(gap_ns / (double)l->period_ns + 0.5);
	return frames >= LL_LIPSYNC_MAX_FRAMES ? LL_LIPSYNC_MAX_FRAMES : (uint32_t)frames;
}

bool ll_lipsync_judge(struct ll_lipsync *l, uint64_t now_ns)
{
	if (!l->have_sound || !l->have_picture || !l->have_sender || !l->period_ns)
		return false;
	const double gap = ll_lipsync_gap_ns(l);

	if (!l->settled) {
		if (now_ns - l->sound_since_ns < LL_LIPSYNC_SETTLE_NS ||
		    now_ns - l->picture_since_ns < LL_LIPSYNC_SETTLE_NS)
			return false;
		l->settled = true;
		const uint32_t first = frames_for(l, gap);
		const bool changed = first != l->hold;
		l->hold = first;
		return changed;
	}

	/* Measured against the hold in frames, and the hold capped: a gap past
	 * the cap is not a reason to keep moving. */
	const double off = gap / (double)l->period_ns - (double)l->hold;
	const bool capped_high = l->hold == LL_LIPSYNC_MAX_FRAMES && off > 0.0;
	if (fabs(off) <= LL_LIPSYNC_HYSTERESIS || capped_high ||
	    (l->hold == 0 && off < 0.0)) {
		l->off_since_ns = 0;
		return false;
	}
	if (!l->off_since_ns) {
		l->off_since_ns = now_ns;
		return false;
	}
	if (now_ns - l->off_since_ns < LL_LIPSYNC_PERSIST_NS)
		return false;
	l->off_since_ns = 0;
	const uint32_t next = frames_for(l, gap);
	const bool changed = next != l->hold;
	l->hold = next;
	return changed;
}
