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
 * channel n, silence above the mix, and nothing anywhere else. OBS-06
 * added the second carve (the mix on every pair, whole copies only) and
 * the peak that tells sound from silence; both are pinned below it.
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

/* ------------------------------------------------------------------ */
/* OBS-06: the every-pair carve                                        */
/* ------------------------------------------------------------------ */

/*
 * The case the carve exists for: stereo on all eight pairs, left on every
 * odd wire channel and right on every even one, so wherever a converter
 * embeds, it embeds the programme — and L/R are never swapped by it.
 */
static void stereo_is_on_every_pair(void)
{
	const size_t frames = 3;
	float in[3 * 2];
	float out[3 * WIRE];
	for (size_t frame = 0; frame < frames; frame++) {
		in[frame * 2 + 0] = 0.1f * (float)(frame + 1);
		in[frame * 2 + 1] = -0.2f * (float)(frame + 1);
	}
	memset(out, 0x7f, sizeof(out));

	lunalux_replicate_audio(in, out, frames, 2, WIRE);

	for (size_t frame = 0; frame < frames; frame++) {
		const float *wire = out + frame * WIRE;
		for (int ch = 0; ch < WIRE; ch += 2) {
			CHECK(wire[ch] == in[frame * 2 + 0], "left is on every odd wire channel");
			CHECK(wire[ch + 1] == in[frame * 2 + 1],
			      "right is on every even wire channel");
		}
	}
}

/* Mono fills all sixteen: one channel of programme, everywhere. */
static void mono_is_on_every_channel(void)
{
	float in[2] = {0.5f, -0.25f};
	float out[2 * WIRE];
	memset(out, 0x7f, sizeof(out));

	lunalux_replicate_audio(in, out, 2, 1, WIRE);

	for (int ch = 0; ch < WIRE; ch++) {
		CHECK(out[ch] == 0.5f, "mono is on every wire channel");
		CHECK(out[WIRE + ch] == -0.25f, "on the second frame too");
	}
}

/*
 * A layout that does not divide sixteen gets whole copies and silence
 * above them — 5.1 twice, then four silent channels, never a partial
 * third copy that would read as a broken layout on a meter.
 */
static void a_layout_that_does_not_divide_gets_whole_copies(void)
{
	float in[6] = {1, 2, 3, 4, 5, 6};
	float out[WIRE];
	memset(out, 0x7f, sizeof(out));

	lunalux_replicate_audio(in, out, 1, 6, WIRE);

	for (int ch = 0; ch < 12; ch++)
		CHECK(out[ch] == in[ch % 6], "two whole copies of 5.1, in order");
	for (int ch = 12; ch < WIRE; ch++)
		CHECK(out[ch] == 0.0f, "and the leftover four are silent");
}

static void replicate_refuses_nulls_quietly(void)
{
	float out[WIRE];
	memset(out, 0, sizeof(out));
	lunalux_replicate_audio(NULL, out, 1, 2, WIRE);
	lunalux_replicate_audio(out, NULL, 1, 2, WIRE);
	lunalux_replicate_audio(out, out, 1, 0, WIRE);
	lunalux_replicate_audio(out, out, 1, 2, 0);
	CHECK(out[0] == 0.0f, "nothing was written");
}

/* ------------------------------------------------------------------ */
/* OBS-06: telling sound from silence                                  */
/* ------------------------------------------------------------------ */

static void the_peak_is_the_largest_magnitude(void)
{
	const float block[5] = {0.1f, -0.7f, 0.3f, 0.0f, 0.65f};
	CHECK(lunalux_audio_peak(block, 5) == 0.7f, "a negative sample counts by magnitude");
	CHECK(lunalux_audio_peak(block, 1) == 0.1f, "only `count` samples are read");
}

/* What the bench's OBS actually produced: a block of exact zeros. */
static void digital_silence_peaks_at_zero(void)
{
	float block[64];
	memset(block, 0, sizeof(block));
	CHECK(lunalux_audio_peak(block, 64) == 0.0f, "zeros peak at zero");
	CHECK(lunalux_audio_peak(NULL, 64) == 0.0f, "no block peaks at zero");
	CHECK(lunalux_audio_peak(block, 0) == 0.0f, "an empty block peaks at zero");
}

/*
 * OBS-09, the receive direction: OBS hears a pair, 1-2 unless an operator
 * picks another, and a pair the essence does not have falls back to 1-2
 * rather than reading past it.
 */
static void the_pair_heard_is_one_two_unless_another_is_asked_for(void)
{
	uint16_t heard = 0;
	CHECK(lunalux_audio_pair_first(16, 1, &heard) == 0 && heard == 2, "16ch default is 1-2");
	CHECK(lunalux_audio_pair_first(16, 3, &heard) == 2 && heard == 2, "3-4 is wire 3 and 4");
	CHECK(lunalux_audio_pair_first(16, 15, &heard) == 14, "15-16 is the last pair");
	CHECK(lunalux_audio_pair_first(16, 17, &heard) == 0, "a pair past 16 falls back");
	CHECK(lunalux_audio_pair_first(16, 2, &heard) == 0, "an even start is not a pair");
	CHECK(lunalux_audio_pair_first(2, 3, &heard) == 0 && heard == 2,
	      "a stereo essence has only 1-2");
	CHECK(lunalux_audio_pair_first(1, 1, &heard) == 0 && heard == 1, "mono is heard as mono");
}

static void taking_a_pair_takes_exactly_that_pair(void)
{
	const size_t frames = 3;
	float in[3 * WIRE];
	float out[3 * 2];
	for (size_t frame = 0; frame < frames; frame++)
		for (size_t ch = 0; ch < WIRE; ch++)
			in[frame * WIRE + ch] = (float)(frame * 100 + ch + 1);

	lunalux_take_audio_channels(in, out, frames, WIRE, 2, 2);
	for (size_t frame = 0; frame < frames; frame++) {
		CHECK(out[frame * 2 + 0] == (float)(frame * 100 + 3), "left is wire 3");
		CHECK(out[frame * 2 + 1] == (float)(frame * 100 + 4), "right is wire 4");
	}
	/* A channel past the essence is silence, not a read past it. */
	lunalux_take_audio_channels(in, out, frames, WIRE, 15, 2);
	CHECK(out[0] == 16.0f && out[1] == 0.0f, "past the last wire channel is silence");
	/* And it is the inverse of the send carve. */
	float mix[3 * 2] = {0.1f, -0.1f, 0.2f, -0.2f, 0.3f, -0.3f};
	float wire[3 * WIRE];
	lunalux_fan_out_audio(mix, wire, frames, 2, WIRE);
	lunalux_take_audio_channels(wire, out, frames, WIRE, 0, 2);
	CHECK(memcmp(mix, out, sizeof(mix)) == 0, "fan out then take back is the mix");
}

int main(void)
{
	a_stereo_mix_lands_on_the_first_pair();
	a_surround_mix_keeps_its_order();
	mono_stays_on_one_channel();
	equal_widths_are_a_copy();
	a_mix_wider_than_the_wire_copies_what_fits();
	nulls_are_refused_quietly();
	stereo_is_on_every_pair();
	mono_is_on_every_channel();
	a_layout_that_does_not_divide_gets_whole_copies();
	replicate_refuses_nulls_quietly();
	the_peak_is_the_largest_magnitude();
	digital_silence_peaks_at_zero();
	the_pair_heard_is_one_two_unless_another_is_asked_for();
	taking_a_pair_takes_exactly_that_pair();

	if (failures) {
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("audio-fan: the documented carve holds\n");
	return 0;
}
