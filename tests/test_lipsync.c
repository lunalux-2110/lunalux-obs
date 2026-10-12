/*
 * LunaLux OBS — tests for lipsync.c and frame-hold.c (OBS-19).
 * Copyright (C) 2026 the LunaLux 2110 project. GPLv2-or-later; see LICENSE.
 */

#include "frame-hold.h"
#include "lipsync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                             \
	do {                                                                    \
		if (!(cond)) {                                                  \
			fprintf(stderr, "%s:%d: FAIL: %s\n", __FILE__, __LINE__, #cond); \
			failures++;                                             \
		}                                                               \
	} while (0)

#define PERIOD_NS 16666667ull
#define MS 1000000ll
#define SECOND 1000000000ull

/*
 * Feed `seconds` of a steady machine: sound blocks every 21.3 ms leaving
 * `sound_ms` old, frames every period handed over `picture_ms` old, the
 * sender waiting `sender_ms`. Returns how many times the hold changed.
 */
static int run(struct ll_lipsync *l, uint64_t *now, double seconds, double sound_ms,
	       double picture_ms, double sender_ms)
{
	int changes = 0;
	const uint64_t end = *now + (uint64_t)(seconds * (double)SECOND);
	uint64_t next_block = *now;
	while (*now < end) {
		while (next_block <= *now) {
			ll_lipsync_sound(l, (int64_t)(sound_ms * MS), next_block);
			next_block += 21333333ull;
		}
		ll_lipsync_picture(l, (int64_t)(picture_ms * MS), *now);
		ll_lipsync_sender(l, (int64_t)(sender_ms * MS));
		if (ll_lipsync_judge(l, *now))
			changes++;
		*now += PERIOD_NS;
	}
	return changes;
}

/* LAT-02's picture: 1.6 frames to the output, 1.3 in the sender. */
#define PICTURE_MS 27.0
#define SENDER_MS 21.0

static void test_nothing_until_both_are_measured(void)
{
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	ll_lipsync_picture(&l, 27 * MS, now);
	ll_lipsync_sender(&l, 21 * MS);
	CHECK(!ll_lipsync_judge(&l, now + 10 * SECOND));
	CHECK(l.hold == 0);
	CHECK(ll_lipsync_gap_ns(&l) == 0.0);
}

static void test_the_hold_is_the_gap_in_whole_frames(void)
{
	/* The sound leaving 50 ms after the picture: three frames. */
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	CHECK(run(&l, &now, 1.5, 98.0, PICTURE_MS, SENDER_MS) == 0);
	CHECK(l.hold == 0); /* still settling */
	CHECK(run(&l, &now, 1.0, 98.0, PICTURE_MS, SENDER_MS) == 1);
	CHECK(l.hold == 3);
	/* Steady: it does not move again. */
	CHECK(run(&l, &now, 30.0, 98.0, PICTURE_MS, SENDER_MS) == 0);
	CHECK(l.hold == 3);
}

static void test_a_sound_that_is_not_late_holds_nothing(void)
{
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	run(&l, &now, 5.0, 40.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == 0);
	/* Even well ahead of the picture: a hold cannot be negative. */
	run(&l, &now, 5.0, 10.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == 0);
}

static void test_libobs_adding_a_block_moves_it_once_and_late(void)
{
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	run(&l, &now, 5.0, 98.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == 3);
	/* libobs grows its buffering by one 21.3 ms block: the gap is now
	 * 71 ms, 4.3 frames. Not moved within the first two seconds. */
	CHECK(run(&l, &now, 1.5, 119.3, PICTURE_MS, SENDER_MS) == 0);
	CHECK(l.hold == 3);
	CHECK(run(&l, &now, 3.0, 119.3, PICTURE_MS, SENDER_MS) == 1);
	CHECK(l.hold == 4);
}

static void test_a_short_excursion_does_not_move_it(void)
{
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	run(&l, &now, 5.0, 98.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == 3);
	/* A stall: the sound briefly 150 ms older, for under a second. */
	CHECK(run(&l, &now, 0.5, 250.0, PICTURE_MS, SENDER_MS) == 0);
	CHECK(run(&l, &now, 5.0, 98.0, PICTURE_MS, SENDER_MS) == 0);
	CHECK(l.hold == 3);
}

static void test_a_stall_s_late_frames_do_not_move_it(void)
{
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	run(&l, &now, 5.0, 98.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == 3);
	/* A second and a half of frames handed over 300 ms old. */
	CHECK(run(&l, &now, 1.5, 98.0, 300.0, SENDER_MS) == 0);
	CHECK(run(&l, &now, 5.0, 98.0, PICTURE_MS, SENDER_MS) == 0);
	CHECK(l.hold == 3);
	CHECK(l.set_aside > 0);
}

static void test_a_lasting_shift_is_taken_up(void)
{
	/* libobs adds three blocks of buffering at once: 64 ms, past the
	 * outlier gate, and for good. */
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	run(&l, &now, 5.0, 98.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == 3);
	run(&l, &now, 8.0, 162.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == 7);
}

static void test_the_margins(void)
{
	/* Low, Normal, High: the sound's wait in the margin is about 50, 88
	 * and 178 ms; libobs hands it over 25 ms old. */
	const double wait[3] = {50.0, 88.0, 178.0};
	const uint32_t expect[3] = {2, 4, 9};
	for (int i = 0; i < 3; i++) {
		struct ll_lipsync l;
		ll_lipsync_init(&l, PERIOD_NS);
		uint64_t now = 1000 * SECOND;
		run(&l, &now, 5.0, 25.0 + wait[i], PICTURE_MS, SENDER_MS);
		CHECK(l.hold == expect[i]);
		/* What is left is within half a frame. */
		const double left = ll_lipsync_left_ns(&l);
		CHECK(left <= PERIOD_NS / 2.0 && left >= -(double)PERIOD_NS / 2.0);
	}
}

static void test_low_waits_0_or_1_frame_and_both_are_right(void)
{
	/* OBS-21: the two Low readings the owner was given, from their logs.
	 * OBS-20's run: the sound 49.6 ms old as it left, the picture 27.1
	 * in and 15.8 in the sender — 6.7 ms apart, held 0 frames (its wire
	 * read +7.2 ms). Bench day 3.5: 47.1 against 23.6 + 8.7 — 14.8 ms
	 * apart, held 1, the log's skew -1.7 ms. */
	const double sound[2] = {49.55, 47.09};
	const double picture[2] = {27.13, 23.63};
	const double sender[2] = {15.78, 8.67};
	const uint32_t expect[2] = {0, 1};
	const double expect_left_ms[2] = {6.64, -1.88};
	for (int i = 0; i < 2; i++) {
		struct ll_lipsync l;
		ll_lipsync_init(&l, PERIOD_NS);
		uint64_t now = 1000 * SECOND;
		run(&l, &now, 5.0, sound[i], picture[i], sender[i]);
		CHECK(l.hold == expect[i]);
		const double left_ms = ll_lipsync_left_ns(&l) / 1e6;
		CHECK(left_ms > expect_left_ms[i] - 0.1 && left_ms < expect_left_ms[i] + 0.1);
	}
	/* Nothing measured, nothing left. */
	struct ll_lipsync none;
	ll_lipsync_init(&none, PERIOD_NS);
	CHECK(ll_lipsync_left_ns(&none) == 0.0);
}

static void test_the_hold_is_capped(void)
{
	struct ll_lipsync l;
	ll_lipsync_init(&l, PERIOD_NS);
	uint64_t now = 1000 * SECOND;
	run(&l, &now, 5.0, 2000.0, PICTURE_MS, SENDER_MS);
	CHECK(l.hold == LL_LIPSYNC_MAX_FRAMES);
	CHECK(run(&l, &now, 10.0, 3000.0, PICTURE_MS, SENDER_MS) == 0);
}

static void test_the_line_holds_frames_in_order(void)
{
	struct ll_frame_hold h;
	ll_frame_hold_init(&h);
	/* Three planes as I210's: a 16-bit luma plane, two half-width
	 * chroma planes, every row full height. */
	enum { W = 64, ROWS = 8 };
	static uint8_t y[W * 2 * ROWS], u[W * ROWS], v[W * ROWS];
	const uint8_t *const planes[3] = {y, u, v};
	const uint32_t lines[3] = {W * 2, W, W};
	const uint32_t rows[3] = {ROWS, ROWS, ROWS};
	for (uint32_t n = 0; n < 5; n++) {
		memset(y, (int)n, sizeof(y));
		memset(u, (int)(100 + n), sizeof(u));
		memset(v, (int)(200 + n), sizeof(v));
		CHECK(ll_frame_hold_push(&h, planes, lines, rows, 1000 + n, 2000 + n));
	}
	CHECK(ll_frame_hold_count(&h) == 5);
	/* The source planes change after the push; the copies must not. */
	memset(y, 0xff, sizeof(y));
	for (uint32_t n = 0; n < 5; n++) {
		const struct ll_held_frame *f = ll_frame_hold_front(&h);
		CHECK(f != NULL);
		if (!f)
			break;
		CHECK(f->timestamp == 1000 + n && f->seen_ns == 2000 + n);
		CHECK(f->linesize[0] == W * 2 && f->linesize[1] == W);
		CHECK(f->data[0][0] == n && f->data[0][W * 2 * ROWS - 1] == n);
		CHECK(f->data[1][7] == 100 + n && f->data[2][W * ROWS - 1] == 200 + n);
		ll_frame_hold_pop(&h);
	}
	CHECK(ll_frame_hold_front(&h) == NULL);
	ll_frame_hold_free(&h);
}

static void test_a_two_plane_frame_and_a_full_line(void)
{
	struct ll_frame_hold h;
	ll_frame_hold_init(&h);
	static uint8_t y[32], uv[64];
	const uint8_t *const planes[3] = {y, uv, NULL};
	const uint32_t lines[3] = {16, 32, 0};
	const uint32_t rows[3] = {2, 2, 0};
	uint32_t pushed = 0;
	while (ll_frame_hold_push(&h, planes, lines, rows, pushed, pushed))
		pushed++;
	CHECK(pushed == LL_FRAME_HOLD_SLOTS);
	const struct ll_held_frame *f = ll_frame_hold_front(&h);
	CHECK(f && f->data[2] == NULL && f->linesize[2] == 0);
	/* Wrapping round: pop two, push two, the order holds. */
	ll_frame_hold_pop(&h);
	ll_frame_hold_pop(&h);
	CHECK(ll_frame_hold_push(&h, planes, lines, rows, 500, 500));
	CHECK(ll_frame_hold_push(&h, planes, lines, rows, 501, 501));
	CHECK(ll_frame_hold_front(&h)->timestamp == 2);
	ll_frame_hold_clear(&h);
	CHECK(ll_frame_hold_count(&h) == 0 && ll_frame_hold_front(&h) == NULL);
	ll_frame_hold_free(&h);
}

int main(void)
{
	test_nothing_until_both_are_measured();
	test_the_hold_is_the_gap_in_whole_frames();
	test_a_sound_that_is_not_late_holds_nothing();
	test_libobs_adding_a_block_moves_it_once_and_late();
	test_a_short_excursion_does_not_move_it();
	test_a_stall_s_late_frames_do_not_move_it();
	test_a_lasting_shift_is_taken_up();
	test_the_margins();
	test_low_waits_0_or_1_frame_and_both_are_right();
	test_the_hold_is_capped();
	test_the_line_holds_frames_in_order();
	test_a_two_plane_frame_and_a_full_line();
	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	printf("lipsync: all passed\n");
	return 0;
}
