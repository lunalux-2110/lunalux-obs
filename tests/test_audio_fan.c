/*
 * LunaLux OBS — the SDI embed carve, against its documented mapping.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * The fan-out is small and its mapping is a decision, which is exactly the
 * combination that gets silently changed later. It is also the one part of
 * OBS-05 whose failure is hard to see from outside: a stereo mix landing
 * on the wrong pair, or leaking into a pair that should be silent, sounds
 * like nothing at all until somebody at a bench puts headphones on the
 * wrong output and wonders why.
 *
 * So the mapping in `audio-fan.h` is pinned here: OBS channel n to wire
 * channel n, silence above the mix, and nothing anywhere else.
 */

#include "audio-fan.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond, what)                                               \
	do {                                                            \
		if (!(cond)) {                                          \
			printf("FAIL %s (%s:%d)\n", what, __FILE__,     \
			       __LINE__);                               \
			failures++;                                     \
		}                                                       \
	} while (0)

/* The carve the converter embeds. */
#define WIRE 16

/*
 * The documented mapping, frame by frame: a stereo mix lands on wire
 * channels 1 and 2 and nothing else is touched.
 */
static void a_stereo_mix_lands_on_the_first_pair(void)
{
	const size_t frames = 4;
	float in[8];  /* 4 frames x 2 channels */
	float out[4 * WIRE];

	for (size_t frame = 0; frame < frames; frame++) {
		in[frame * 2 + 0] = 0.1f * (float)(frame + 1);  /* left */
		in[frame * 2 + 1] = -0.1f * (float)(frame + 1); /* right */
	}
	/* Poisoned, so "silent" has to be written rather than inherited. */
	for (size_t i = 0; i < frames * WIRE; i++)
		out[i] = 0.5f;

	lunalux_fan_out_audio(in, out, frames, 2, WIRE);

	for (size_t frame = 0; frame < frames; frame++) {
		const float *wire = out + frame * WIRE;
		CHECK(wire[0] == in[frame * 2 + 0], "left is on wire channel 1");
		CHECK(wire[1] == in[frame * 2 + 1], "right is on wire channel 2");
		for (int ch = 2; ch < WIRE; ch++)
			CHECK(wire[ch] == 0.0f, "every channel above the mix is silent");
	}
}

/*
 * The same rule at the widest layout OBS can produce. Eight in, sixteen
 * out, in order, and the top eight silent — this is the case where an
 * off-by-one in the copy would be audible on a real desk.
 */
static void a_surround_mix_keeps_its_order(void)
{
	const size_t frames = 3;
	float in[3 * 8];
	float out[3 * WIRE];

	for (size_t frame = 0; frame < frames; frame++)
		for (int ch = 0; ch < 8; ch++)
			in[frame * 8 + ch] = (float)(frame * 100 + ch + 1);
	memset(out, 0x7f, sizeof(out));

	lunalux_fan_out_audio(in, out, frames, 8, WIRE);

	for (size_t frame = 0; frame < frames; frame++) {
		const float *wire = out + frame * WIRE;
		for (int ch = 0; ch < 8; ch++)
			CHECK(wire[ch] == in[frame * 8 + ch], "channel order is kept");
		for (int ch = 8; ch < WIRE; ch++)
			CHECK(wire[ch] == 0.0f, "the unused half is silent");
	}
}

/*
 * Mono is a layout OBS offers, and one channel of programme must not be
 * quietly duplicated into a second: a mono mix on channel 1 with silence
 * on channel 2 is what was asked for, and a receiver summing a pair would
 * otherwise get it 3 dB hot.
 */
static void mono_stays_on_one_channel(void)
{
	float in[2] = {0.25f, -0.75f};
	float out[2 * WIRE];
	memset(out, 0x7f, sizeof(out));

	lunalux_fan_out_audio(in, out, 2, 1, WIRE);

	CHECK(out[0] == 0.25f, "the mono channel is wire channel 1");
	CHECK(out[1] == 0.0f, "and is not duplicated onto wire channel 2");
	CHECK(out[WIRE + 0] == -0.75f, "the second frame too");
	CHECK(out[WIRE + 1] == 0.0f, "and its channel 2 is silent too");
}

/*
 * The identity case: an essence as wide as the mix is a plain copy, which
 * is what an ordinary 2110-30 stereo stream is. It should never reach the
 * fan-out at all — the output only allocates a buffer when the widths
 * differ — but "never reached" is a caller's promise and this is the
 * function's own behaviour.
 */
static void equal_widths_are_a_copy(void)
{
	float in[4] = {1.0f, 2.0f, 3.0f, 4.0f};
	float out[4];
	memset(out, 0, sizeof(out));

	lunalux_fan_out_audio(in, out, 2, 2, 2);

	CHECK(memcmp(in, out, sizeof(in)) == 0, "an equal-width fan-out is a copy");
}

/*
 * Defined rather than undefined: a mix wider than the wire copies what
 * fits and drops the rest. It cannot happen through the settings panel —
 * OBS's widest layout is eight and the carve is sixteen — but a function
 * that read past its output buffer if it ever did would be a crash
 * waiting for a future setting.
 */
static void a_mix_wider_than_the_wire_copies_what_fits(void)
{
	float in[8] = {1, 2, 3, 4, 5, 6, 7, 8};
	float out[4];
	memset(out, 0, sizeof(out));

	lunalux_fan_out_audio(in, out, 2, 4, 2);

	CHECK(out[0] == 1.0f && out[1] == 2.0f, "the first frame's first two");
	CHECK(out[2] == 5.0f && out[3] == 6.0f, "the second frame's first two");
}

/* A null anything is a no-op, not a crash: this runs on libobs's audio
 * thread and a defensive branch there is cheaper than a stopped stream. */
static void nulls_are_refused_quietly(void)
{
	float out[WIRE];
	memset(out, 0, sizeof(out));
	lunalux_fan_out_audio(NULL, out, 1, 2, WIRE);
	lunalux_fan_out_audio(out, NULL, 1, 2, WIRE);
	lunalux_fan_out_audio(out, out, 1, 2, 0);
	CHECK(out[0] == 0.0f, "nothing was written");
}

int main(void)
{
	a_stereo_mix_lands_on_the_first_pair();
	a_surround_mix_keeps_its_order();
	mono_stays_on_one_channel();
	equal_widths_are_a_copy();
	a_mix_wider_than_the_wire_copies_what_fits();
	nulls_are_refused_quietly();

	if (failures) {
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("audio-fan: the documented carve holds\n");
	return 0;
}
