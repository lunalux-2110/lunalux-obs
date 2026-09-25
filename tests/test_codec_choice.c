/*
 * LunaLux OBS — tests for codec-choice.c (OBS-10).
 * Copyright (C) 2026 the LunaLux 2110 project. GPLv2-or-later; see LICENSE.
 */

#include "codec-choice.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                             \
	do {                                                                    \
		if (!(cond)) {                                                  \
			fprintf(stderr, "%s:%d: FAIL: %s\n", __FILE__, __LINE__, #cond); \
			failures++;                                             \
		}                                                               \
	} while (0)

/* What `lunalux_codec_list` answers on a machine with the PyroWave plugin,
 * a decode-only codec, and a file that did not load. */
static const char *LISTING =
	"codec\tpyrowave\tpyrowave\t1\t1\tPyroWave (pyrowave) 0.3.0 — video/pyrowave\n"
	"codec\tviewer-only\tjxsv\t0\t1\tA decoder (viewer-only) 1.0 — video/jxsv\n"
	"skipped\t\t\t\t\t/x/broken.dylib: not a LunaLux codec plugin";

static void decodable_types(void)
{
	char out[128];
	ll_decodable_media_types(LISTING, out, sizeof(out));
	CHECK(strcmp(out, "video/raw,video/pyrowave,video/jxsv") == 0);

	ll_decodable_media_types(NULL, out, sizeof(out));
	CHECK(strcmp(out, "video/raw") == 0);
	ll_decodable_media_types("", out, sizeof(out));
	CHECK(strcmp(out, "video/raw") == 0);
	ll_decodable_media_types("skipped\t\t\t\t\t/x: no codec directory", out, sizeof(out));
	CHECK(strcmp(out, "video/raw") == 0);

	/* An encoder that cannot decode is not advertised for receiving. */
	ll_decodable_media_types("codec\tenc\tenc\t1\t0\tencode only", out, sizeof(out));
	CHECK(strcmp(out, "video/raw") == 0);

	/* Too small for the second type: left out whole, never truncated. */
	char tight[20];
	ll_decodable_media_types(LISTING, tight, sizeof(tight));
	CHECK(strcmp(tight, "video/raw") == 0);
}

static void encoders(void)
{
	CHECK(ll_codec_can_encode(LISTING, "pyrowave"));
	CHECK(ll_codec_can_encode(LISTING, "PyroWave"));
	CHECK(!ll_codec_can_encode(LISTING, "jxsv"));   /* decode only */
	CHECK(!ll_codec_can_encode(LISTING, "nosuch"));
	CHECK(!ll_codec_can_encode(NULL, "pyrowave"));
	CHECK(!ll_codec_can_encode(LISTING, ""));
}

static void keeping_up(void)
{
	/* 1080p60: a 16.67 ms frame. */
	const uint64_t budget = ll_encode_budget_ns(60, 1, LL_ENCODE_BUDGET_FRACTION);
	CHECK(budget == 16666666);
	CHECK(ll_encode_budget_ns(60000, 1001, 1.0) == 16683333);
	CHECK(ll_encode_budget_ns(0, 1, 1.0) == 0);

	struct ll_encode_watch watch = {0};
	/* The M2's measured case: well inside the frame. */
	CHECK(ll_encode_watch_step(&watch, 60, 6000000, budget) == LL_ENCODE_KEEPING_UP);
	/* Two slow seconds are not a refusal... */
	CHECK(ll_encode_watch_step(&watch, 60, 20000000, budget) == LL_ENCODE_BEHIND);
	CHECK(ll_encode_watch_step(&watch, 60, 20000000, budget) == LL_ENCODE_BEHIND);
	/* ...a quiet second is no evidence either way... */
	CHECK(ll_encode_watch_step(&watch, 0, 0, budget) == LL_ENCODE_KEEPING_UP);
	/* ...and the third slow second in a row is. */
	CHECK(ll_encode_watch_step(&watch, 50, 20000000, budget) == LL_ENCODE_REFUSE);

	/* One that keeps up clears the count. */
	struct ll_encode_watch other = {0};
	ll_encode_watch_step(&other, 60, 20000000, budget);
	ll_encode_watch_step(&other, 60, 20000000, budget);
	CHECK(ll_encode_watch_step(&other, 60, 1000000, budget) == LL_ENCODE_KEEPING_UP);
	CHECK(ll_encode_watch_step(&other, 60, 20000000, budget) == LL_ENCODE_BEHIND);
}

int main(void)
{
	decodable_types();
	encoders();
	keeping_up();
	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	printf("codec-choice: ok\n");
	return 0;
}
