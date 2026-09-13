/*
 * LunaLux OBS — the repack, against its own oracle.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * The pixel path is the one part of this plugin that can be wrong in a way
 * nobody notices: geometry errors are obvious on screen, but a bit-packing
 * slip produces a picture that is merely a little wrong. So the unpack is
 * checked against a *packer* written here from RFC 4175 §4.3 directly —
 * pack N known pixel groups, unpack them, and require the components back
 * exactly. The round trip is the identity or the test fails.
 *
 * Runs in milliseconds, needs no OBS and no network: `ctest` in the build
 * directory, or `./test-repack`.
 */

#include "repack.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, ...)                                            \
	do {                                                        \
		if (!(cond)) {                                      \
			printf("FAIL %s:%d: ", __func__, __LINE__); \
			printf(__VA_ARGS__);                        \
			printf("\n");                               \
			failures++;                                 \
		}                                                   \
	} while (0)

/*
 * RFC 4175 §4.3, YCbCr-4:2:2 10 bit: four 10-bit components packed
 * big-endian-ish across five bytes as cb, y0, cr, y1. Written out longhand
 * rather than shared with the unpack, because a shared helper would make
 * the round trip prove only that one function is its own inverse.
 */
static void pack_pgroup(uint8_t out[5], uint16_t cb, uint16_t y0, uint16_t cr, uint16_t y1)
{
	out[0] = (uint8_t)(cb >> 2);
	out[1] = (uint8_t)(((cb & 0x3) << 6) | (y0 >> 4));
	out[2] = (uint8_t)(((y0 & 0xF) << 4) | (cr >> 6));
	out[3] = (uint8_t)(((cr & 0x3F) << 2) | (y1 >> 8));
	out[4] = (uint8_t)(y1 & 0xFF);
}

/* A deterministic, full-range-of-values component for position (x, y). */
static uint16_t component(uint32_t x, uint32_t y, uint32_t salt)
{
	return (uint16_t)((x * 7 + y * 131 + salt * 29) & 0x3FF);
}

/*
 * Every component of every pixel survives the repack, at every position.
 *
 * The values sweep the whole 10-bit range and differ between the four
 * components of a group, so a swapped pair or a misplaced shift cannot pass.
 */
static void round_trip_is_the_identity(uint32_t width, uint32_t height)
{
	const size_t pgroups = width / 2;
	const size_t row_bytes = pgroups * 5;
	uint8_t *wire = malloc(row_bytes * height);
	CHECK(wire != NULL, "allocation");
	if (!wire)
		return;

	for (uint32_t y = 0; y < height; y++) {
		for (size_t g = 0; g < pgroups; g++) {
			const uint32_t x = (uint32_t)g;
			pack_pgroup(wire + y * row_bytes + g * 5, component(x, y, 0),
				    component(x, y, 1), component(x, y, 2), component(x, y, 3));
		}
	}

	struct ll_i210 image = {0};
	CHECK(ll_i210_resize(&image, width, height), "resize %ux%u", width, height);
	CHECK(image.linesize[0] == width * 2, "luma linesize is width*2");
	CHECK(image.linesize[1] == width, "cb linesize is width");
	CHECK(image.linesize[2] == width, "cr linesize is width");

	CHECK(ll_i210_unpack_pgroups(&image, wire, row_bytes * height, row_bytes), "unpack");

	for (uint32_t y = 0; y < height; y++) {
		const uint16_t *luma = (const uint16_t *)(image.plane[0] + y * image.linesize[0]);
		const uint16_t *cb = (const uint16_t *)(image.plane[1] + y * image.linesize[1]);
		const uint16_t *cr = (const uint16_t *)(image.plane[2] + y * image.linesize[2]);
		for (size_t g = 0; g < pgroups; g++) {
			const uint32_t x = (uint32_t)g;
			CHECK(cb[g] == component(x, y, 0), "cb at (%zu,%u): %u != %u", g, y, cb[g],
			      component(x, y, 0));
			CHECK(luma[g * 2] == component(x, y, 1), "y0 at (%zu,%u): %u != %u", g, y,
			      luma[g * 2], component(x, y, 1));
			CHECK(cr[g] == component(x, y, 2), "cr at (%zu,%u): %u != %u", g, y, cr[g],
			      component(x, y, 2));
			CHECK(luma[g * 2 + 1] == component(x, y, 3), "y1 at (%zu,%u): %u != %u", g,
			      y, luma[g * 2 + 1], component(x, y, 3));
		}
	}

	/* Nothing may be written outside the low 10 bits: the shader
	 * normalises against 1023, so a stray high bit is a 64x brightness
	 * error rather than a rounding one. */
	const uint16_t *all = (const uint16_t *)image.storage;
	for (size_t i = 0; i < image.storage_bytes / 2; i++)
		CHECK(all[i] <= 0x3FF, "sample %zu is %u, above 10 bits", i, all[i]);

	ll_i210_free(&image);
	free(wire);
}

/* A freshly sized image is legal narrow-range black, not heap noise. */
static void a_new_image_is_black(void)
{
	struct ll_i210 image = {0};
	CHECK(ll_i210_resize(&image, 64, 4), "resize");
	const uint16_t *luma = (const uint16_t *)image.plane[0];
	const uint16_t *cb = (const uint16_t *)image.plane[1];
	CHECK(luma[0] == 64, "luma black is 64, got %u", luma[0]);
	CHECK(cb[0] == 512, "chroma black is 512, got %u", cb[0]);
	ll_i210_free(&image);
}

/* Resizing to the same geometry keeps the buffer; to a new one, replaces it. */
static void resize_is_idempotent(void)
{
	struct ll_i210 image = {0};
	CHECK(ll_i210_resize(&image, 128, 8), "first resize");
	uint8_t *first = image.storage;
	CHECK(ll_i210_resize(&image, 128, 8), "same geometry");
	CHECK(image.storage == first, "the same geometry must not reallocate");
	CHECK(ll_i210_resize(&image, 256, 8), "new geometry");
	CHECK(image.width == 256 && image.linesize[0] == 512, "the new geometry took effect");
	ll_i210_free(&image);
	CHECK(image.storage == NULL, "free zeroes the image");
	ll_i210_free(&image); /* twice is safe */
}

/*
 * Refusals. Each of these would otherwise be a read or a write past the end
 * of a buffer, which is the failure mode worth being certain about.
 */
static void impossible_input_is_refused(void)
{
	struct ll_i210 image = {0};
	CHECK(!ll_i210_resize(&image, 0, 8), "zero width");
	CHECK(!ll_i210_resize(&image, 64, 0), "zero height");
	CHECK(!ll_i210_resize(&image, 65, 8), "odd width has no 4:2:2 chroma pair");

	CHECK(ll_i210_resize(&image, 64, 4), "resize");
	uint8_t wire[64 / 2 * 5 * 4];
	memset(wire, 0, sizeof(wire));
	const size_t row_bytes = (64 / 2) * 5;

	CHECK(!ll_i210_unpack_pgroups(&image, NULL, sizeof(wire), row_bytes), "null source");
	CHECK(!ll_i210_unpack_pgroups(&image, wire, sizeof(wire), row_bytes - 1),
	      "a row shorter than the geometry");
	CHECK(!ll_i210_unpack_pgroups(&image, wire, sizeof(wire) - 1, row_bytes),
	      "a frame shorter than the geometry");
	CHECK(ll_i210_unpack_pgroups(&image, wire, sizeof(wire), row_bytes), "an exact fit");

	/* A row stride larger than the packed row is legal — the engine
	 * reports the stride and a consumer must honour it rather than
	 * recompute it. */
	ll_i210_free(&image);
}

int main(void)
{
	round_trip_is_the_identity(64, 4);
	round_trip_is_the_identity(1920, 8);
	round_trip_is_the_identity(2, 1);
	a_new_image_is_black();
	resize_is_idempotent();
	impossible_input_is_refused();

	if (failures) {
		printf("\n%d check(s) failed\n", failures);
		return 1;
	}
	printf("repack: all checks passed\n");
	return 0;
}
