/*
 * LunaLux OBS — how long the output's picture waits for its sound.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * # The problem (OBS-19)
 *
 * The engine stamps both essences when it sends them, so a picture and a
 * sound leave in step only if OBS's picture and sound of the same instant
 * reach the wire equally old. They do not. Measured on the wire with
 * `pattern sync-test`, through this output, the sound was late at every
 * margin: about +50 ms at Low once the source's own placement was fixed,
 * and +40 and +130 ms more at Normal and High.
 *
 * - **The sound is older when libobs hands it over.** libobs mixes in
 *   21.3 ms blocks and hands an output a block once it is mixed, plus
 *   whatever audio buffering it has added — which it grows, a block at a
 *   time, whenever any source is late for a mix, and never shrinks.
 * - **Then it waits in the margin.** The audio safety margin is sound
 *   banked ahead of the wire (OBS-15): 20, 60 or 150 ms, and the level
 *   sawtooths a block above it.
 * - **The picture leaves sooner.** A canvas frame reaches the output
 *   about 1.6 frames after OBS renders it, then waits one frame queue and
 *   one frame of lead in the sender (LAT-02).
 *
 * # What this does
 *
 * Measures both ages on OBS's own clock — each block's and each frame's
 * libobs timestamp against `os_gettime_ns`, plus how long each then waits
 * on its way out — and says how many whole frames the picture must wait
 * for the sound of the same instant to leave beside it. The output holds
 * that many frames (`frame-hold.h`) before it packs or encodes them.
 *
 * The answer moves rarely and by whole frames: a frame more of waiting is
 * a slot the sender skips, a frame less is two frames in one slot and one
 * dropped, and both are counted. So it moves only when the gap has been
 * more than LL_LIPSYNC_HYSTERESIS frames away from the hold for
 * LL_LIPSYNC_PERSIST_NS — libobs adding a block of buffering, or the
 * margin's level settling — and never on one late block.
 *
 * The two measurements are independent of the hold (the picture's age is
 * taken before it, the sender's wait after it), so the answer does not
 * feed back on itself.
 */

/* How far, in frames, the gap may sit from the hold before it moves. */
#define LL_LIPSYNC_HYSTERESIS 0.75
/* How long the gap must stay that far before it moves. */
#define LL_LIPSYNC_PERSIST_NS 2000000000ULL
/* How much of each essence must be measured before the first answer. */
#define LL_LIPSYNC_SETTLE_NS 2000000000ULL
/* The most the picture waits. Half a second is far beyond any margin;
 * a gap past it is a stalled OBS, not a lip-sync to keep. */
#define LL_LIPSYNC_MAX_FRAMES 30u
/* A measurement this many frames from its smoothed value is set aside: a
 * stalled OBS hands over frames and blocks hundreds of milliseconds old,
 * and averaging them in moved the wait by several frames and back. If
 * they go on for LL_LIPSYNC_PERSIST_NS they are the new truth (libobs
 * adding a block of audio buffering is one), and the value starts again
 * from them. */
#define LL_LIPSYNC_OUTLIER_FRAMES 2.0

struct ll_lipsync {
	uint64_t period_ns;
	/* Smoothed: how old OBS's sound is when it leaves, how old its
	 * picture is when libobs hands it over, and how long a frame then
	 * waits in the sender. */
	double sound_ns;
	double picture_in_ns;
	double sender_wait_ns;
	uint64_t sound_since_ns;
	uint64_t picture_since_ns;
	bool have_sound, have_picture, have_sender;
	/* Since when each has read too far from its value, or 0. */
	uint64_t sound_out_since_ns;
	uint64_t picture_out_since_ns;
	/* Measurements set aside, for the log. */
	uint64_t set_aside;
	/* The answer, and since when the gap has disagreed with it. */
	uint32_t hold;
	bool settled;
	uint64_t off_since_ns;
};

void ll_lipsync_init(struct ll_lipsync *l, uint64_t period_ns);

/* A block of sound: how old it is when it will leave (its age as libobs
 * hands it over, plus its wait here and in the engine's ring). */
void ll_lipsync_sound(struct ll_lipsync *l, int64_t age_ns, uint64_t now_ns);
/* A frame: how old it is as libobs hands it over. */
void ll_lipsync_picture(struct ll_lipsync *l, int64_t age_ns, uint64_t now_ns);
/* The sender's own wait for a frame (queue plus lead), when it is read. */
void ll_lipsync_sender(struct ll_lipsync *l, int64_t wait_ns);

/* How much later the sound leaves than the picture of the same instant
 * would without a hold, in nanoseconds; 0 until both are measured. */
double ll_lipsync_gap_ns(const struct ll_lipsync *l);

/* How much later the sound leaves than its picture *with* the hold: what
 * whole frames could not take up, in nanoseconds (positive: the sound is
 * late). OBS-21: a gap near half a frame is held 0 frames on one start and
 * 1 on the next, and this is what says both are right. It starts within
 * half a frame, and stays within LL_LIPSYNC_HYSTERESIS of one as the gap
 * drifts. 0 until both are measured. */
double ll_lipsync_left_ns(const struct ll_lipsync *l);

/* The frames the picture should wait now. True if that changed. */
bool ll_lipsync_judge(struct ll_lipsync *l, uint64_t now_ns);
