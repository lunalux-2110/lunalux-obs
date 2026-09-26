/*
 * LunaLux OBS — ST 2110-20 wire pixels to an OBS mixer format.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "repack.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* RFC 4175 4:2:2 10-bit: 5 bytes carry 2 pixels (cb, y0, cr, y1). */
#define PGROUP_BYTES 5
#define PGROUP_PIXELS 2

/* Narrow-range black, 10-bit: luma 64, chroma at the 512 midpoint. */
#define BLACK_Y 64
#define BLACK_C 512

void ll_i210_free(struct ll_i210 *image)
{
	if (!image)
		return;
	free(image->storage);
	memset(image, 0, sizeof(*image));
}

bool ll_i210_resize(struct ll_i210 *image, uint32_t width, uint32_t height)
{
	if (!image || width == 0 || height == 0)
		return false;
	/* 4:2:2 has one chroma pair per two luma samples; an odd width has
	 * no such pairing, and the wire format cannot carry one either. */
	if (width % PGROUP_PIXELS != 0)
		return false;

	if (image->storage && image->width == width && image->height == height)
		return true;

	const uint32_t luma_line = width * 2;         /* uint16 per sample   */
	const uint32_t chroma_line = (width / 2) * 2; /* half as many, same  */
	const size_t luma_bytes = (size_t)luma_line * height;
	const size_t chroma_bytes = (size_t)chroma_line * height;
	const size_t total = luma_bytes + 2 * chroma_bytes;

	uint8_t *storage = malloc(total);
	if (!storage)
		return false;

	free(image->storage);
	image->storage = storage;
	image->storage_bytes = total;
	image->width = width;
	image->height = height;

	image->plane[0] = storage;
	image->plane[1] = storage + luma_bytes;
	image->plane[2] = storage + luma_bytes + chroma_bytes;
	image->linesize[0] = luma_line;
	image->linesize[1] = chroma_line;
	image->linesize[2] = chroma_line;

	/* Legal black rather than whatever malloc returned: a frame that is
	 * somehow only partly written should look like no picture, not like
	 * heap noise. */
	uint16_t *luma = (uint16_t *)image->plane[0];
	for (size_t i = 0; i < luma_bytes / 2; i++)
		luma[i] = BLACK_Y;
	uint16_t *cb = (uint16_t *)image->plane[1];
	uint16_t *cr = (uint16_t *)image->plane[2];
	for (size_t i = 0; i < chroma_bytes / 2; i++) {
		cb[i] = BLACK_C;
		cr[i] = BLACK_C;
	}
	return true;
}

bool ll_i210_unpack_pgroups(struct ll_i210 *image, const uint8_t *src, size_t src_len,
			    size_t src_row_bytes)
{
	if (!image || !image->storage || !src)
		return false;

	const uint32_t width = image->width;
	const uint32_t height = image->height;
	const size_t pgroups_per_row = width / PGROUP_PIXELS;
	const size_t packed_row = pgroups_per_row * PGROUP_BYTES;

	if (src_row_bytes < packed_row)
		return false;
	if (src_len < src_row_bytes * (size_t)height)
		return false;

	for (uint32_t y = 0; y < height; y++) {
		const uint8_t *in = src + (size_t)y * src_row_bytes;
		uint16_t *luma = (uint16_t *)(image->plane[0] + (size_t)y * image->linesize[0]);
		uint16_t *cb = (uint16_t *)(image->plane[1] + (size_t)y * image->linesize[1]);
		uint16_t *cr = (uint16_t *)(image->plane[2] + (size_t)y * image->linesize[2]);

		/*
		 * Straight pointer walk over whole pixel groups. The O-01
		 * recon measured the equivalent Rust written with indices at
		 * 8x the cost of the same work written over fixed-size
		 * chunks — bounds checks blocking the unroll. C has no bounds
		 * checks to block it, but the shape is the same and the
		 * reason to keep it is: every offset here is a pointer
		 * increment the compiler can see through, and nothing in the
		 * loop can address outside the row the two checks above
		 * already bounded.
		 */
		for (size_t g = 0; g < pgroups_per_row; g++, in += PGROUP_BYTES) {
			const uint16_t b0 = in[0];
			const uint16_t b1 = in[1];
			const uint16_t b2 = in[2];
			const uint16_t b3 = in[3];
			const uint16_t b4 = in[4];

			*cb++ = (uint16_t)((b0 << 2) | (b1 >> 6));
			*luma++ = (uint16_t)(((b1 & 0x3F) << 4) | (b2 >> 4));
			*cr++ = (uint16_t)(((b2 & 0x0F) << 6) | (b3 >> 2));
			*luma++ = (uint16_t)(((b3 & 0x03) << 8) | b4);
		}
	}
	return true;
}

bool ll_pgroups_pack_i210(uint8_t *dst, size_t dst_len, size_t dst_row_bytes, uint32_t width,
			  uint32_t height, const uint8_t *const plane[3],
			  const uint32_t linesize[3])
{
	if (!dst || !plane || !linesize || width == 0 || height == 0)
		return false;
	if (width % PGROUP_PIXELS != 0)
		return false;
	if (!plane[0] || !plane[1] || !plane[2])
		return false;

	const size_t pgroups_per_row = width / PGROUP_PIXELS;
	const size_t packed_row = pgroups_per_row * PGROUP_BYTES;

	if (dst_row_bytes < packed_row)
		return false;
	if (dst_len < dst_row_bytes * (size_t)height)
		return false;
	/* Two luma samples and one of each chroma per pixel group, uint16
	 * each: a row the compositor gave us shorter than that would be read
	 * past the end. */
	if (linesize[0] < width * 2 || linesize[1] < (uint32_t)pgroups_per_row * 2 ||
	    linesize[2] < (uint32_t)pgroups_per_row * 2)
		return false;

	for (uint32_t y = 0; y < height; y++) {
		const uint16_t *luma = (const uint16_t *)(plane[0] + (size_t)y * linesize[0]);
		const uint16_t *cb = (const uint16_t *)(plane[1] + (size_t)y * linesize[1]);
		const uint16_t *cr = (const uint16_t *)(plane[2] + (size_t)y * linesize[2]);
		uint8_t *out = dst + (size_t)y * dst_row_bytes;

		/* The same straight pointer walk the unpack uses, and for the
		 * same reason: every offset is an increment the compiler can
		 * see through, and the four checks above already bounded the
		 * row at both ends. */
		for (size_t g = 0; g < pgroups_per_row; g++, out += PGROUP_BYTES) {
			const uint16_t u = *cb++ & 0x3FF;
			const uint16_t y0 = *luma++ & 0x3FF;
			const uint16_t v = *cr++ & 0x3FF;
			const uint16_t y1 = *luma++ & 0x3FF;

			out[0] = (uint8_t)(u >> 2);
			out[1] = (uint8_t)(((u & 0x03) << 6) | (y0 >> 4));
			out[2] = (uint8_t)(((y0 & 0x0F) << 4) | (v >> 6));
			out[3] = (uint8_t)(((v & 0x3F) << 2) | (y1 >> 8));
			out[4] = (uint8_t)(y1 & 0xFF);
		}
	}
	return true;
}

/* The three destination planes hold `height` rows of `width` uint16 each. */
static bool planar444_fits(uint8_t *const dst[3], const size_t dst_stride[3],
			   const size_t dst_len[3], uint32_t width, uint32_t height)
{
	if (!dst || !dst_stride || !dst_len || width == 0 || height == 0)
		return false;
	for (int p = 0; p < 3; p++) {
		if (!dst[p] || dst_stride[p] < (size_t)width * 2)
			return false;
		if (dst_len[p] < dst_stride[p] * (height - 1) + (size_t)width * 2)
			return false;
	}
	return true;
}

bool ll_planar444_from_i444(uint8_t *const dst[3], const size_t dst_stride[3],
			    const size_t dst_len[3], uint32_t width, uint32_t height,
			    const uint8_t *const plane[3], const uint32_t linesize[3])
{
	if (!planar444_fits(dst, dst_stride, dst_len, width, height) || !plane || !linesize)
		return false;
	for (int p = 0; p < 3; p++)
		if (!plane[p] || linesize[p] < width)
			return false;

	for (int p = 0; p < 3; p++) {
		for (uint32_t y = 0; y < height; y++) {
			const uint8_t *in = plane[p] + (size_t)y * linesize[p];
			uint16_t *out = (uint16_t *)(dst[p] + (size_t)y * dst_stride[p]);
			/* A plain loop the compiler vectorises: widen, shift,
			 * or. Nothing in it depends on the previous sample. */
			for (uint32_t x = 0; x < width; x++) {
				const uint16_t v = in[x];
				out[x] = (uint16_t)((v << 8) | (v >> 2));
			}
		}
	}
	return true;
}

bool ll_planar444_from_p416(uint8_t *const dst[3], const size_t dst_stride[3],
			    const size_t dst_len[3], uint32_t width, uint32_t height,
			    const uint8_t *const plane[2], const uint32_t linesize[2])
{
	if (!planar444_fits(dst, dst_stride, dst_len, width, height) || !plane || !linesize)
		return false;
	if (!plane[0] || !plane[1] || linesize[0] < width * 2 || linesize[1] < width * 4)
		return false;

	for (uint32_t y = 0; y < height; y++) {
		memcpy(dst[0] + (size_t)y * dst_stride[0], plane[0] + (size_t)y * linesize[0],
		       (size_t)width * 2);

		const uint16_t *pairs = (const uint16_t *)(plane[1] + (size_t)y * linesize[1]);
		uint16_t *cb = (uint16_t *)(dst[1] + (size_t)y * dst_stride[1]);
		uint16_t *cr = (uint16_t *)(dst[2] + (size_t)y * dst_stride[2]);
		for (uint32_t x = 0; x < width; x++) {
			cb[x] = pairs[2 * x];
			cr[x] = pairs[2 * x + 1];
		}
	}
	return true;
}
