/*
 * LunaLux OBS — spreading an OBS mix across a wider wire essence.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

/*
 * Spread `in_channels` of interleaved float across `out_channels`.
 *
 * # Why this exists at all
 *
 * A Blackmagic converter advertises 2ch/1 ms in its NMOS capabilities,
 * answers `200` to that carve, and then silently declines to embed it into
 * its SDI output: it embeds only its native **16 channels at 125 µs**
 * (measured at the bench, 2026-09-21 — see PTP-02's notes). Receiver
 * capabilities are advertising, not behaviour.
 *
 * libobs cannot lay out sixteen channels — its widest layout is 7.1 — so
 * the fan-out has to happen here, between what OBS mixed and what goes on
 * the wire.
 *
 * # The mapping, which is the whole of it
 *
 * **OBS channel *n* becomes wire channel *n*, and every wire channel above
 * what OBS is mixing is silence.**
 *
 * A stereo mix — which is what almost every OBS install produces —
 * therefore lands on wire channels 1 and 2. A converter puts those into
 * SDI audio group 1, pair 1, which is the pair a monitor is on by default
 * and the first one anybody checks.
 *
 * | OBS channel | wire channel | SDI group/pair |
 * |---|---|---|
 * | 1 (left)    | 1  | group 1, pair 1 |
 * | 2 (right)   | 2  | group 1, pair 1 |
 * | —           | 3–16 | silent |
 *
 * It is deliberately **not** replicated across the other pairs. A slate
 * feed carrying the same sound on all eight pairs is a real thing
 * broadcast does, but it is a different intent from "carry my programme",
 * and guessing between them by putting a mix somewhere the operator did
 * not ask for is how audio ends up where it should not be. Silence above
 * the mix is the honest carve, and the settings panel says so. The slate
 * intent now exists as its own named option (OBS-06,
 * `lunalux_replicate_audio` below), and this mapping is unchanged by it.
 *
 * # Constraints
 *
 * Runs on libobs's audio thread: no allocation, no locks, a bounded copy.
 * `out` must have room for `frames * out_channels` floats. `in_channels`
 * larger than `out_channels` copies what fits and drops the rest, which
 * cannot happen through the settings panel — OBS's widest layout is eight
 * and the carve is sixteen — but is defined rather than undefined.
 */
void lunalux_fan_out_audio(const float *in, float *out, size_t frames, uint16_t in_channels,
			   uint16_t out_channels);

/*
 * The same mix on every pair: `in_channels` repeated across `out_channels`
 * in **whole copies**, and whatever is left over at the top silent.
 *
 * # Why a second carve exists (OBS-06)
 *
 * The first carve puts a stereo mix on wire channels 1 and 2 and nowhere
 * else. At the 2026-09-23 bench, the *pattern* generator's channel ident
 * was never heard on SDI channels 1–2 of the converter — only from 3
 * upwards — and whether that is an offset or a drop could not be told by
 * ear. A programme on 1–2 alone is exactly the sound that bench cannot
 * hear. This carve is the slate-feed intent OBS-05 named and deliberately
 * did not guess at: the same programme on all eight pairs, so wherever
 * the converter embeds, it embeds sound.
 *
 * | mix | wire | copies |
 * |---|---|---|
 * | stereo (L R)  | L R L R … L R        | 8, every pair |
 * | mono          | M on all sixteen     | 16 |
 * | 4.0           | 1 2 3 4 1 2 3 4 …    | 4 |
 * | 5.1           | 1–6, 1–6, then 13–16 silent | 2 |
 * | 7.1           | 1–8, 1–8             | 2 |
 *
 * Whole copies only: a partial copy of a 5.1 mix in the top four channels
 * would read as a different, broken layout to anybody looking at a meter.
 *
 * Same constraints as `lunalux_fan_out_audio`: no allocation, bounded, and
 * `out` holds `frames * out_channels` floats. A mix wider than the wire
 * degrades to that function's copy-what-fits.
 */
void lunalux_replicate_audio(const float *in, float *out, size_t frames, uint16_t in_channels,
			     uint16_t out_channels);

/*
 * The largest absolute sample in `samples` floats, 0 for none.
 *
 * What lets the output say "you are sending silence" instead of leaving an
 * operator at a monitor to wonder whether the path or the programme is at
 * fault — which is the question the 2026-09-23 bench could not answer: the
 * wire carried the right shape, the right clock, and nothing but zeros,
 * because the OBS it was running had no audio source in its scene.
 *
 * Bounded: one pass over a block libobs already handed us. Not a meter —
 * no ballistics, no weighting — just enough to tell sound from none.
 */
float lunalux_audio_peak(const float *samples, size_t count);
