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

void lunalux_replicate_audio(const float *in, float *out, size_t frames, uint16_t in_channels,
			     uint16_t out_channels)
{
	if (!in || !out || !out_channels || !in_channels)
		return;
	if (in_channels >= out_channels) {
		lunalux_fan_out_audio(in, out, frames, in_channels, out_channels);
		return;
	}
	/* Silence first, for the same reason as above: the leftover top
	 * channels of a layout that does not divide sixteen are silent by
	 * construction. */
	memset(out, 0, frames * out_channels * sizeof(float));
	const uint16_t copies = out_channels / in_channels;
	for (size_t frame = 0; frame < frames; frame++) {
		const float *src = in + frame * in_channels;
		float *dst = out + frame * out_channels;
		for (uint16_t copy = 0; copy < copies; copy++)
			for (uint16_t ch = 0; ch < in_channels; ch++)
				dst[copy * in_channels + ch] = src[ch];
	}
}

float lunalux_audio_peak(const float *samples, size_t count)
{
	float peak = 0.0f;
	if (!samples)
		return peak;
	for (size_t i = 0; i < count; i++) {
		const float magnitude = samples[i] < 0.0f ? -samples[i] : samples[i];
		if (magnitude > peak)
			peak = magnitude;
	}
	return peak;
}

uint16_t lunalux_audio_pair_first(uint16_t channels, int requested_first, uint16_t *heard)
{
	if (channels <= 1) {
		if (heard)
			*heard = 1;
		return 0;
	}
	if (heard)
		*heard = 2;
	/* 1-based and odd — 1, 3, 5 … — and the whole pair inside the essence. */
	if (requested_first >= 1 && (requested_first % 2) == 1 && requested_first + 1 <= channels)
		return (uint16_t)(requested_first - 1);
	return 0;
}

void lunalux_take_audio_channels(const float *in, float *out, size_t frames, uint16_t in_channels,
				 uint16_t first, uint16_t out_channels)
{
	if (!in || !out || !out_channels)
		return;
	for (size_t frame = 0; frame < frames; frame++) {
		const float *src = in + frame * in_channels;
		float *dst = out + frame * out_channels;
		for (uint16_t ch = 0; ch < out_channels; ch++) {
			const uint32_t wire = (uint32_t)first + ch;
			dst[ch] = wire < in_channels ? src[wire] : 0.0f;
		}
	}
}
