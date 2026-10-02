/*
 * LunaLux OBS — the output's picture, held for its sound.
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

#include "lipsync.h"

/*
 * A first-in, first-out line of copies of OBS's frames, as libobs handed
 * them over — before the pgroup pack or the codec's planar fill (OBS-19,
 * `lipsync.h`). libobs's frame is valid only during the callback, and a
 * codec's fill writes and sends in one call, so the copy is of OBS's own
 * planes and the existing paths send a held frame exactly as they send a
 * fresh one.
 *
 * Slots are allocated as they are first needed and kept until
 * `ll_frame_hold_free`, so a steady hold costs one copy a frame and no
 * allocation. Holding nothing costs nothing: the output does not push.
 */

#define LL_FRAME_HOLD_PLANES 3
#define LL_FRAME_HOLD_SLOTS (LL_LIPSYNC_MAX_FRAMES + 2)

struct ll_held_frame {
	uint8_t *data[LL_FRAME_HOLD_PLANES];
	uint32_t linesize[LL_FRAME_HOLD_PLANES];
	size_t capacity[LL_FRAME_HOLD_PLANES];
	uint64_t timestamp;
	uint64_t seen_ns;
};

struct ll_frame_hold {
	struct ll_held_frame slot[LL_FRAME_HOLD_SLOTS];
	uint32_t head;
	uint32_t count;
};

void ll_frame_hold_init(struct ll_frame_hold *h);
/* Copy a frame in at the back: `rows[i]` rows of `linesize[i]` bytes for
 * each plane whose `data[i]` is set. False, and nothing held, when the
 * line is full or memory is not to be had. */
bool ll_frame_hold_push(struct ll_frame_hold *h, const uint8_t *const data[LL_FRAME_HOLD_PLANES],
			const uint32_t linesize[LL_FRAME_HOLD_PLANES],
			const uint32_t rows[LL_FRAME_HOLD_PLANES], uint64_t timestamp, uint64_t seen_ns);
/* The oldest held frame, or NULL. Valid until the next push or pop. */
const struct ll_held_frame *ll_frame_hold_front(const struct ll_frame_hold *h);
void ll_frame_hold_pop(struct ll_frame_hold *h);
uint32_t ll_frame_hold_count(const struct ll_frame_hold *h);
/* Drop every held frame, keeping the memory. */
void ll_frame_hold_clear(struct ll_frame_hold *h);
/* Drop every held frame and the memory. */
void ll_frame_hold_free(struct ll_frame_hold *h);
