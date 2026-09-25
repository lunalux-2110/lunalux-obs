/*
 * LunaLux OBS — choosing a codec, and holding it to the frame rate.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-10. The parts of compressed (ST 2110-22) send and receive that are
 * decisions rather than plumbing, kept free of libobs and of the engine so
 * `tests/test_codec_choice.c` can hold them to their word.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Where codec plugins are looked for: `LUNALUX_CODEC_DIR` when it is set,
 * otherwise NULL — which the engine reads as this user's own codec
 * directory (`~/Library/Application Support/LunaLux/codecs`). The variable
 * is for acceptance runs and development builds; an operator installs the
 * plugin into the default directory and never sets it.
 */
const char *ll_codec_dir(void);

/*
 * Read `lunalux_codec_list`'s answer (six tab-separated fields a line) into
 * the media types a receiver here can be given: `video/raw`, then
 * `video/<subtype>` for every plugin that decodes. Comma-separated into
 * `out`, which is what `lunalux_node_register_receiver_accepting` takes.
 * `listing` may be NULL (the list could not be read): `video/raw` alone.
 *
 * A capability is advertised only when a decoder is really there, because
 * a controller routes by it.
 */
void ll_decodable_media_types(const char *listing, char *out, size_t len);

/*
 * Whether `listing` has a plugin that answers to `name` (a codec id or a
 * media subtype, case-insensitively) and can encode — what the output's
 * codec picker marks as installed or not.
 */
bool ll_codec_can_encode(const char *listing, const char *name);

/* Consecutive intervals over budget before a compressed transmission is
 * refused. Three one-second intervals: long enough that one slow frame, a
 * GPU warming up or a scene change never trips it, short enough that the
 * operator hears within seconds rather than watching frames go missing. */
#define LL_ENCODE_STRIKES 3

/* How much of a frame period the sender's thread may spend unpacking and
 * encoding. All of it: the thread does nothing else on the frame path, and
 * a thread that takes longer than a frame per frame cannot keep the rate by
 * definition. Anything under that is keeping up. */
#define LL_ENCODE_BUDGET_FRACTION 1.0

enum ll_encode_verdict {
	/* Nothing encoded this interval, or it kept up. */
	LL_ENCODE_KEEPING_UP = 0,
	/* Over budget this interval, not yet for long enough to refuse. */
	LL_ENCODE_BEHIND = 1,
	/* Over budget for LL_ENCODE_STRIKES intervals running: refuse. */
	LL_ENCODE_REFUSE = 2,
};

struct ll_encode_watch {
	int strikes;
};

/*
 * The frame budget, nanoseconds, for this rate: `fraction` of a frame
 * period. Zero for a rate with a zero term.
 */
uint64_t ll_encode_budget_ns(uint32_t fps_num, uint32_t fps_den, double fraction);

/*
 * One interval's verdict. `frames` is how many frames the interval
 * encoded, `cost_ns` the mean time the sender's thread spent on each
 * (unpack + encode). An interval with no frames is no evidence either
 * way and leaves the count where it was; one that kept up clears it.
 */
enum ll_encode_verdict ll_encode_watch_step(struct ll_encode_watch *watch, uint64_t frames,
					    uint64_t cost_ns, uint64_t budget_ns);
