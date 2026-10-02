/*
 * LunaLux OBS — tests for latency-trace.c (LAT-02).
 * Copyright (C) 2026 the LunaLux 2110 project. GPLv2-or-later; see LICENSE.
 */

#include "latency-trace.h"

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

#define W 1920u
#define H 1080u
#define PERIOD_NS 16666666ull

/*
 * A luma plane with the strip drawn as `pattern latency` draws it at this
 * size — written out again here, from the pattern's own numbers, so the
 * test and the reader do not share a mistake: 26 cells of 1920 / 26 = 73
 * pixels, a band of 1080 / 45 = 24 rows ending at row 972.
 */
static void paint(uint8_t *plane, uint32_t linesize, enum ll_strip_samples samples,
		  uint32_t counter)
{
	const uint32_t white = samples == LL_STRIP_U8 ? 235 : samples == LL_STRIP_U16_10BIT ? 940 : 60160;
	const uint32_t black = samples == LL_STRIP_U8 ? 16 : samples == LL_STRIP_U16_10BIT ? 64 : 4096;
	const uint32_t bytes = samples == LL_STRIP_U8 ? 1 : 2;
	for (uint32_t y = 0; y < H; y++) {
		for (uint32_t x = 0; x < W; x++) {
			uint32_t value = black;
			if (y >= 948 && y < 972) {
				const uint32_t cell = x / 73;
				if (cell == 0 || cell == 25)
					value = white;
				else if (cell < 25 && (counter >> (24 - cell) & 1))
					value = white;
			}
			uint8_t *at = plane + (size_t)y * linesize + (size_t)x * bytes;
			if (bytes == 1) {
				*at = (uint8_t)value;
			} else {
				const uint16_t v = (uint16_t)value;
				memcpy(at, &v, 2);
			}
		}
	}
}

static void test_strip_reads_every_layout(void)
{
	const enum ll_strip_samples layouts[3] = {LL_STRIP_U8, LL_STRIP_U16_10BIT, LL_STRIP_U16};
	for (size_t i = 0; i < 3; i++) {
		const uint32_t bytes = layouts[i] == LL_STRIP_U8 ? 1 : 2;
		/* Padding past the width, as libobs's planes have. */
		const uint32_t linesize = W * bytes + 64;
		uint8_t *plane = calloc((size_t)linesize * H, 1);
		const uint32_t counters[3] = {0, 1234567, 0xFFFFFF};
		for (size_t c = 0; c < 3; c++) {
			paint(plane, linesize, layouts[i], counters[c]);
			uint32_t read = 7;
			CHECK(ll_strip_read(plane, linesize, W, H, layouts[i], &read));
			CHECK(read == counters[c]);
		}
		/* No guards, no counter. */
		memset(plane, 0, (size_t)linesize * H);
		uint32_t read = 7;
		CHECK(!ll_strip_read(plane, linesize, W, H, layouts[i], &read));
		CHECK(read == 7);
		free(plane);
	}
}

/* Two rows of the band that disagree — a frame torn across it — are not a
 * counter. */
static void test_a_torn_strip_is_not_read(void)
{
	uint8_t *plane = calloc((size_t)W * H, 1);
	paint(plane, W, LL_STRIP_U8, 100);
	uint8_t *lower = calloc((size_t)W * H, 1);
	paint(lower, W, LL_STRIP_U8, 101);
	memcpy(plane + (size_t)960 * W, lower + (size_t)960 * W, (size_t)W * (H - 960));
	uint32_t read = 0;
	CHECK(!ll_strip_read(plane, W, W, H, LL_STRIP_U8, &read));
	CHECK(!ll_strip_read(NULL, W, W, H, LL_STRIP_U8, &read));
	CHECK(!ll_strip_read(plane, W - 1, W, H, LL_STRIP_U8, &read));
	free(lower);
	free(plane);
}

/* A frame through every stage: each one is its own subtraction, a repeat is
 * counted rather than measured, a jump is counted as frames never drawn,
 * and a counter the source never noted is unmatched. */
static void test_the_stages_of_a_frame(void)
{
	ll_trace_reset();
	const uint64_t t = 1000000000ull;
	for (uint32_t n = 10; n < 20; n++) {
		const uint64_t base = t + n * PERIOD_NS;
		ll_trace_source_frame(n, base, base + PERIOD_NS / 2);
	}
	/* Frame 10: in OBS half a frame after its first packet, on the canvas
	 * a frame later, at the output two frames after that, in the sender
	 * 1 ms on. */
	const uint64_t in_obs = t + 10 * PERIOD_NS + PERIOD_NS / 2;
	ll_trace_output_frame(true, 10, in_obs + PERIOD_NS, in_obs + 3 * PERIOD_NS,
			      in_obs + 3 * PERIOD_NS + 1000000);
	ll_trace_output_frame(true, 10, in_obs + 2 * PERIOD_NS, in_obs + 4 * PERIOD_NS,
			      in_obs + 4 * PERIOD_NS);
	ll_trace_output_frame(true, 13, in_obs + 5 * PERIOD_NS, in_obs + 7 * PERIOD_NS,
			      in_obs + 7 * PERIOD_NS);
	ll_trace_output_frame(false, 0, 0, 0, 0);
	ll_trace_output_frame(true, 500, in_obs, in_obs, in_obs);
	/* Frame 14, handed over just after the tick that draws it began: the
	 * same render, a stage of nothing. */
	const uint64_t pushed14 = t + 14 * PERIOD_NS + PERIOD_NS / 2;
	ll_trace_output_frame(true, 14, pushed14 - 300000, pushed14 + PERIOD_NS, pushed14 + PERIOD_NS);

	struct ll_budget b;
	ll_trace_budget(&b);
	CHECK(b.source_frames == 10);
	CHECK(b.receive.frames == 10);
	CHECK(ll_stage_mean_ns(&b.receive) == PERIOD_NS / 2);
	CHECK(b.canvas_frames == 5);
	CHECK(b.canvas_repeats == 1);
	CHECK(b.canvas_skips == 2 + 486);
	CHECK(b.no_strip == 1);
	CHECK(b.unmatched == 1);
	CHECK(b.to_canvas.frames == 3);
	CHECK(b.to_canvas.least_ns == 0);
	CHECK(b.to_output.frames == 3);
	CHECK(b.to_output.most_ns == 2 * PERIOD_NS);
	CHECK(b.to_sender.most_ns == 1000000);

	/* A new transmission measures from its own start, and the source's
	 * notes are kept for it. */
	ll_trace_reset();
	ll_trace_budget(&b);
	CHECK(b.canvas_frames == 0 && b.to_canvas.frames == 0 && b.receive.frames == 0);
	ll_trace_output_frame(true, 15, t + 16 * PERIOD_NS, t + 17 * PERIOD_NS,
			      t + 17 * PERIOD_NS);
	ll_trace_budget(&b);
	CHECK(b.to_canvas.frames == 1 && b.unmatched == 0);
}

/* The text: one line per stage, in frames, every one starting "Latency ",
 * and the total the stages add up to. */
static void test_the_budget_text(void)
{
	char text[2048];
	struct ll_budget empty;
	memset(&empty, 0, sizeof(empty));
	ll_budget_text(&empty, NULL, PERIOD_NS, text, sizeof(text));
	CHECK(strstr(text, "no frame of the latency pattern") != NULL);

	struct ll_budget b;
	memset(&b, 0, sizeof(b));
	b.canvas_frames = 100;
	b.receive = (struct ll_stage){.frames = 1, .total_ns = PERIOD_NS, .least_ns = PERIOD_NS,
				      .most_ns = PERIOD_NS};
	b.to_canvas = b.receive;
	b.to_output = (struct ll_stage){.frames = 1, .total_ns = 2 * PERIOD_NS,
					.least_ns = 2 * PERIOD_NS, .most_ns = 2 * PERIOD_NS};
	b.have_source = true;
	b.source.compressed = true;
	b.source.decode_mean_ns = PERIOD_NS / 2;
	const struct ll_trace_send send = {.running = true,
					   .compressed = true,
					   .frames_taken = 100,
					   .queue_wait_mean_ns = 3 * PERIOD_NS,
					   .lead_mean_ns = PERIOD_NS,
					   .encode_mean_ns = PERIOD_NS / 4,
					   .slots_deferred = 2,
					   .frames_sent = 100,
					   .live = true,
					   .frames_superseded = 3};
	ll_budget_text(&b, &send, PERIOD_NS, text, sizeof(text));
	CHECK(strstr(text, "Latency 1 first packet \xe2\x86\x92 in OBS: 1.00 frames") != NULL);
	CHECK(strstr(text, "decode 0.50") != NULL);
	CHECK(strstr(text, "Latency 3 canvas \xe2\x86\x92 output: 2.00 frames") != NULL);
	CHECK(strstr(text, "Latency 4 output \xe2\x86\x92 sender: not measured.") != NULL);
	CHECK(strstr(text, "Latency 5 sender's queue: 3.00 frames.") != NULL);
	CHECK(strstr(text, "encode 0.25") != NULL);
	CHECK(strstr(text, "Latency total on this machine: 8.00 frames") != NULL);
	CHECK(strstr(text, "Slots deferred 2 of 100 sent") != NULL);
	CHECK(strstr(text, "Live take: 3 frames passed over") != NULL);
	for (const char *line = text; line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL)
		CHECK(strncmp(line, "Latency", 7) == 0);
}

int main(void)
{
	test_strip_reads_every_layout();
	test_a_torn_strip_is_not_read();
	test_the_stages_of_a_frame();
	test_the_budget_text();
	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	printf("latency-trace: all passed\n");
	return 0;
}
