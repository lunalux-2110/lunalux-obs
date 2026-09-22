/*
 * LunaLux OBS — spreading an OBS mix across a wider wire essence.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "audio-fan.h"

#include <string.h>

void lunalux_fan_out_audio(const float *in, float *out, size_t frames, uint16_t in_channels,
			   uint16_t out_channels)
{
	if (!in || !out || !out_channels)
		return;
	/* Silence first, then the mix over the top of it: the channels above
	 * the mix are silent by construction rather than by remembering to
	 * clear them, and a short `in_channels` cannot leave the previous
	 * block's samples in the tail. */
	memset(out, 0, frames * out_channels * sizeof(float));
	const uint16_t copy = in_channels < out_channels ? in_channels : out_channels;
	for (size_t frame = 0; frame < frames; frame++) {
		const float *src = in + frame * in_channels;
		float *dst = out + frame * out_channels;
		for (uint16_t ch = 0; ch < copy; ch++)
			dst[ch] = src[ch];
	}
}
