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
 * O-03 added the plugin's own packer, for the OBS output. It is checked the
 * same way and against the same longhand oracle, and then against the
 * unpack in both orders: what the source would show of what the output
 * sent must be what OBS handed the output. Proving the two are inverses of
 * *each other* is not enough — they could share a mistake — so each is
 * also checked against the RFC written out by hand below.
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


/*
 * The plugin's packer against the same longhand oracle, component by
 * component.
 *
 * The direction the OBS output runs: libobs hands it I210 planes, and what
 * goes on the wire must be the pixel groups RFC 4175 §4.3 describes. A
 * swapped chroma pair or a shift off by one would still produce a picture
 * at the far end — a slightly wrong one — which is exactly the class of
 * mistake a test has to catch and an eye will not.
 */
static void the_packer_writes_what_the_rfc_says(uint32_t width, uint32_t height)
{
	const size_t pgroups = width / 2;
	const size_t row_bytes = pgroups * 5;

	/* The source planes, as libobs would hand them over — with a stride
	 * deliberately wider than the samples, because that is legal and a
	 * packer that assumed otherwise would read the wrong rows. */
	const uint32_t luma_stride = width * 2 + 32;
	const uint32_t chroma_stride = (uint32_t)pgroups * 2 + 16;
	uint8_t *luma_plane = calloc(luma_stride, height);
	uint8_t *cb_plane = calloc(chroma_stride, height);
	uint8_t *cr_plane = calloc(chroma_stride, height);
	uint8_t *wire = malloc(row_bytes * height);
	uint8_t *expected = malloc(row_bytes * height);
	CHECK(luma_plane && cb_plane && cr_plane && wire && expected, "allocation");
	if (!luma_plane || !cb_plane || !cr_plane || !wire || !expected)
		goto done;

	for (uint32_t y = 0; y < height; y++) {
		uint16_t *luma = (uint16_t *)(luma_plane + (size_t)y * luma_stride);
		uint16_t *cb = (uint16_t *)(cb_plane + (size_t)y * chroma_stride);
		uint16_t *cr = (uint16_t *)(cr_plane + (size_t)y * chroma_stride);
		for (size_t g = 0; g < pgroups; g++) {
			const uint32_t x = (uint32_t)g;
			cb[g] = component(x, y, 0);
			luma[g * 2] = component(x, y, 1);
			cr[g] = component(x, y, 2);
			luma[g * 2 + 1] = component(x, y, 3);
			pack_pgroup(expected + y * row_bytes + g * 5, cb[g], luma[g * 2], cr[g],
				    luma[g * 2 + 1]);
		}
	}

	const uint8_t *const planes[3] = {luma_plane, cb_plane, cr_plane};
	const uint32_t linesizes[3] = {luma_stride, chroma_stride, chroma_stride};
	CHECK(ll_pgroups_pack_i210(wire, row_bytes * height, row_bytes, width, height, planes,
				   linesizes),
	      "pack %ux%u", width, height);
	CHECK(memcmp(wire, expected, row_bytes * height) == 0,
	      "the packed bytes are not what RFC 4175 §4.3 says at %ux%u", width, height);

done:
	free(luma_plane);
	free(cb_plane);
	free(cr_plane);
	free(wire);
	free(expected);
}

/*
 * Out and back: what the OBS output packs is what the OBS source unpacks.
 *
 * The round trip a person would run on one machine — the output sends, a
 * LunaLux receiver shows it — with the network taken out. Nothing here can
 * pass by accident: the planes are filled with values that differ between
 * all four components of every group.
 */
static void the_output_and_the_source_are_inverses(uint32_t width, uint32_t height)
{
	const size_t pgroups = width / 2;
	const size_t row_bytes = pgroups * 5;

	struct ll_i210 sent = {0};
	struct ll_i210 shown = {0};
	CHECK(ll_i210_resize(&sent, width, height), "resize");
	CHECK(ll_i210_resize(&shown, width, height), "resize");
	uint8_t *wire = malloc(row_bytes * height);
	CHECK(wire != NULL, "allocation");
	if (!wire)
		return;

	for (uint32_t y = 0; y < height; y++) {
		uint16_t *luma = (uint16_t *)(sent.plane[0] + (size_t)y * sent.linesize[0]);
		uint16_t *cb = (uint16_t *)(sent.plane[1] + (size_t)y * sent.linesize[1]);
		uint16_t *cr = (uint16_t *)(sent.plane[2] + (size_t)y * sent.linesize[2]);
		for (size_t g = 0; g < pgroups; g++) {
			const uint32_t x = (uint32_t)g;
			cb[g] = component(x, y, 5);
			luma[g * 2] = component(x, y, 6);
			cr[g] = component(x, y, 7);
			luma[g * 2 + 1] = component(x, y, 8);
		}
	}

	const uint8_t *const planes[3] = {sent.plane[0], sent.plane[1], sent.plane[2]};
	CHECK(ll_pgroups_pack_i210(wire, row_bytes * height, row_bytes, width, height, planes,
				   sent.linesize),
	      "pack");
	CHECK(ll_i210_unpack_pgroups(&shown, wire, row_bytes * height, row_bytes), "unpack");
	CHECK(memcmp(sent.storage, shown.storage, sent.storage_bytes) == 0,
	      "what the output sent is not what the source shows at %ux%u", width, height);

	ll_i210_free(&sent);
	ll_i210_free(&shown);
	free(wire);
}

/*
 * A sample above 1023 must not run into the next one's bits.
 *
 * libobs's own I210 is 10-bit in the low bits, so this should never happen
 * — but "should never happen" is how the neighbouring component ends up
 * wrong, and masking costs nothing on a path that is already doing shifts.
 */
static void a_sample_above_ten_bits_cannot_corrupt_its_neighbour(void)
{
	uint16_t luma[2] = {0xFFFF, 0x0000};
	uint16_t cb[1] = {0xFFFF};
	uint16_t cr[1] = {0x0000};
	uint8_t wire[5] = {0};
	uint8_t expected[5] = {0};
	pack_pgroup(expected, 0x3FF, 0x3FF, 0x000, 0x000);

	const uint8_t *const planes[3] = {(uint8_t *)luma, (uint8_t *)cb, (uint8_t *)cr};
	const uint32_t linesizes[3] = {4, 2, 2};
	CHECK(ll_pgroups_pack_i210(wire, sizeof(wire), 5, 2, 1, planes, linesizes), "pack");
	CHECK(memcmp(wire, expected, sizeof(wire)) == 0, "an out-of-range sample was not masked");
}

/* The packer's refusals — each one a write or a read past the end. */
static void impossible_pack_input_is_refused(void)
{
	uint8_t luma[64 * 2 * 4] = {0};
	uint8_t cb[32 * 2 * 4] = {0};
	uint8_t cr[32 * 2 * 4] = {0};
	uint8_t wire[32 * 5 * 4] = {0};
	const uint8_t *const planes[3] = {luma, cb, cr};
	const uint8_t *const no_luma[3] = {NULL, cb, cr};
	const uint32_t linesizes[3] = {64 * 2, 32 * 2, 32 * 2};
	const uint32_t thin[3] = {64 * 2 - 2, 32 * 2, 32 * 2};
	const size_t row_bytes = 32 * 5;

	CHECK(!ll_pgroups_pack_i210(NULL, sizeof(wire), row_bytes, 64, 4, planes, linesizes),
	      "null destination");
	CHECK(!ll_pgroups_pack_i210(wire, sizeof(wire), row_bytes, 64, 4, no_luma, linesizes),
	      "a missing plane");
	CHECK(!ll_pgroups_pack_i210(wire, sizeof(wire), row_bytes, 65, 4, planes, linesizes),
	      "odd width has no 4:2:2 chroma pair");
	CHECK(!ll_pgroups_pack_i210(wire, sizeof(wire), row_bytes - 1, 64, 4, planes, linesizes),
	      "a wire row shorter than the geometry");
	CHECK(!ll_pgroups_pack_i210(wire, sizeof(wire) - 1, row_bytes, 64, 4, planes, linesizes),
	      "a wire frame shorter than the geometry");
	CHECK(!ll_pgroups_pack_i210(wire, sizeof(wire), row_bytes, 64, 4, planes, thin),
	      "a source row shorter than the geometry");
	CHECK(ll_pgroups_pack_i210(wire, sizeof(wire), row_bytes, 64, 4, planes, linesizes),
	      "an exact fit");
}

int main(void)
{
	round_trip_is_the_identity(64, 4);
	round_trip_is_the_identity(1920, 8);
	round_trip_is_the_identity(2, 1);
	a_new_image_is_black();
	resize_is_idempotent();
	impossible_input_is_refused();
	the_packer_writes_what_the_rfc_says(64, 4);
	the_packer_writes_what_the_rfc_says(1920, 8);
	the_packer_writes_what_the_rfc_says(2, 1);
	the_output_and_the_source_are_inverses(64, 4);
	the_output_and_the_source_are_inverses(1920, 8);
	a_sample_above_ten_bits_cannot_corrupt_its_neighbour();
	impossible_pack_input_is_refused();

	if (failures) {
		printf("\n%d check(s) failed\n", failures);
		return 1;
	}
	printf("repack: all checks passed\n");
	return 0;
}
