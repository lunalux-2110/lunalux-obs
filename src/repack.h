/*
 * LunaLux OBS — ST 2110-20 wire pixels to an OBS mixer format.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * The unpack from RFC 4175 4:2:2 10-bit pixel groups to OBS's I210.
 *
 * This is a *repack*, not a colour conversion, and that finding is what
 * makes the whole plugin cheap (O-01 recon §3). Both sides are YCbCr 4:2:2;
 * only the bit packing differs. No BT.709 matrix is involved here at all —
 * libobs does YCbCr->RGB itself, on the GPU, from I210
 * (`CONVERT_422P10LE`), which lands the texture inside OBS's compositor
 * where it is needed. Measured at 0.75 ms/frame at 1080p, 4.5% of one core
 * at 60 Hz.
 *
 * Chroma siting is unchanged: 4:2:2 in, 4:2:2 out, co-sited. Nothing is
 * resampled, interpolated or guessed.
 *
 * I210's layout, from libobs `media-io/video-frame.c` and
 * `set_planar422_16_sizes()`:
 *
 *   plane 0  Y    width   uint16 per row, `height` rows   (linesize width*2)
 *   plane 1  Cb   width/2 uint16 per row, `height` rows   (linesize width)
 *   plane 2  Cr   width/2 uint16 per row, `height` rows   (linesize width)
 *
 * Samples are little-endian uint16 holding the 10-bit value in the **low**
 * bits, 0..1023 — not shifted up. That is not a guess: the shader that
 * consumes them (`PSPlanar422_10LE_Reverse` in `format_conversion.effect`)
 * reads the GS_R16 texture and multiplies by 65535/1023, so a value shifted
 * into the high bits would come out 64x too bright.
 */

/* One 3-plane I210 image, allocated once per geometry and reused. */
struct ll_i210 {
	uint8_t *storage; /* the single allocation behind all three planes */
	size_t storage_bytes;

	uint8_t *plane[3];
	uint32_t linesize[3];

	uint32_t width;
	uint32_t height;
};

/*
 * Size `image` for `width` x `height`, reallocating only if the geometry
 * changed. Returns false if the allocation failed or the geometry is not
 * one I210 can express (odd width has no 4:2:2 chroma pair).
 *
 * Zeroes a freshly allocated image to legal narrow-range black, so a frame
 * that is somehow only partly written shows black rather than whatever the
 * allocator handed back.
 */
bool ll_i210_resize(struct ll_i210 *image, uint32_t width, uint32_t height);

/* Release everything `image` owns and zero it. Safe on an already-freed image. */
void ll_i210_free(struct ll_i210 *image);

/*
 * Unpack `height` rows of pixel groups into `image`.
 *
 * `src` is the wire-native frame: `height * src_row_bytes` bytes, each row
 * `(width / 2) * 5`. `src_row_bytes` is passed rather than derived because
 * the engine reports it and a receiver should read it rather than
 * recompute it.
 *
 * Returns false if the source is too small for the geometry — which is a
 * bug rather than bad input, but is worth failing on rather than reading
 * past the buffer.
 */
bool ll_i210_unpack_pgroups(struct ll_i210 *image, const uint8_t *src, size_t src_len,
			    size_t src_row_bytes);

/*
 * The inverse: three I210 planes to RFC 4175 4:2:2 10-bit pixel groups.
 *
 * O-03's half of the same table, read the other way. It is still a repack
 * and not a colour conversion — libobs hands the output I210 (it converts
 * from whatever the compositor renders, on its own path), and I210 and
 * 2110-20's 4:2:2 10-bit are the same samples differently packed. No
 * matrix, no resampling, no chroma siting change.
 *
 * `dst` is the sender's own wire buffer: `height * dst_row_bytes` bytes,
 * each row `(width / 2) * 5` of them. Both are passed rather than derived
 * because the engine reports them and a producer should read them rather
 * than recompute them.
 *
 * `plane` and `linesize` are libobs's, straight out of `struct video_data`
 * — so nothing is copied on the way in either. Planes are little-endian
 * uint16 holding the 10-bit value in the **low** bits, 0..1023; anything
 * above 1023 would run into the next sample's bits, so values are masked
 * rather than trusted.
 *
 * Returns false if the destination is too small for the geometry, or the
 * width has no 4:2:2 chroma pairing.
 */
bool ll_pgroups_pack_i210(uint8_t *dst, size_t dst_len, size_t dst_row_bytes, uint32_t width,
			  uint32_t height, const uint8_t *const plane[3],
			  const uint32_t linesize[3]);
