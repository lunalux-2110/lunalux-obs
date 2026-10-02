/*
 * LunaLux OBS — the output's picture, held for its sound.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "frame-hold.h"

#include <stdlib.h>
#include <string.h>

void ll_frame_hold_init(struct ll_frame_hold *h)
{
	memset(h, 0, sizeof(*h));
}

bool ll_frame_hold_push(struct ll_frame_hold *h, const uint8_t *const data[LL_FRAME_HOLD_PLANES],
			const uint32_t linesize[LL_FRAME_HOLD_PLANES],
			const uint32_t rows[LL_FRAME_HOLD_PLANES], uint64_t timestamp, uint64_t seen_ns)
{
	if (h->count == LL_FRAME_HOLD_SLOTS)
		return false;
	struct ll_held_frame *f = &h->slot[(h->head + h->count) % LL_FRAME_HOLD_SLOTS];
	for (size_t i = 0; i < LL_FRAME_HOLD_PLANES; i++) {
		const size_t bytes = data[i] ? (size_t)linesize[i] * rows[i] : 0;
		if (bytes > f->capacity[i]) {
			uint8_t *grown = realloc(f->data[i], bytes);
			if (!grown)
				return false;
			f->data[i] = grown;
			f->capacity[i] = bytes;
		}
		if (bytes)
			memcpy(f->data[i], data[i], bytes);
		f->linesize[i] = data[i] ? linesize[i] : 0;
	}
	f->timestamp = timestamp;
	f->seen_ns = seen_ns;
	h->count++;
	return true;
}

const struct ll_held_frame *ll_frame_hold_front(const struct ll_frame_hold *h)
{
	return h->count ? &h->slot[h->head] : NULL;
}

void ll_frame_hold_pop(struct ll_frame_hold *h)
{
	if (!h->count)
		return;
	h->head = (h->head + 1) % LL_FRAME_HOLD_SLOTS;
	h->count--;
}

uint32_t ll_frame_hold_count(const struct ll_frame_hold *h)
{
	return h->count;
}

void ll_frame_hold_clear(struct ll_frame_hold *h)
{
	h->head = 0;
	h->count = 0;
}

void ll_frame_hold_free(struct ll_frame_hold *h)
{
	for (size_t s = 0; s < LL_FRAME_HOLD_SLOTS; s++)
		for (size_t i = 0; i < LL_FRAME_HOLD_PLANES; i++)
			free(h->slot[s].data[i]);
	ll_frame_hold_init(h);
}
