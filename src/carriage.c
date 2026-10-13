/*
 * LunaLux OBS — what a transmission carries, and what a setting needs.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "carriage.h"

#include <stdio.h>
#include <string.h>

/* In the order the panel shows them, which is the order they are named in. */
static const struct {
	enum ll_field field;
	enum ll_effect effect;
	const char *name;
} FIELDS[] = {
	{LL_FIELD_VIDEO, LL_EFFECT_RESTARTS, "Video"},
	{LL_FIELD_DESTINATION, LL_EFFECT_NEXT_START, "Destination"},
	{LL_FIELD_LARGE_PACKETS, LL_EFFECT_RESTARTS, "Large packets"},
	{LL_FIELD_INTERFACE, LL_EFFECT_NEXT_START, "Network interface"},
	{LL_FIELD_PICTURE, LL_EFFECT_RESTARTS, "Picture"},
	{LL_FIELD_TAKE, LL_EFFECT_RESTARTS, "Take"},
	{LL_FIELD_BPP, LL_EFFECT_NEXT_START, "Bits per pixel"},
	/* OBS-22: a second sender beside the first, started and stopped
	 * alone — nothing on the picture's stream changes. */
	{LL_FIELD_TWIN, LL_EFFECT_LIVE, "PyroWave twin"},
	{LL_FIELD_TWIN_BPP, LL_EFFECT_NEXT_START, "PyroWave bits per pixel"},
	{LL_FIELD_AUDIO, LL_EFFECT_RESTARTS, "Audio"},
	{LL_FIELD_AUDIO_DESTINATION, LL_EFFECT_NEXT_START, "Audio destination"},
	{LL_FIELD_CHANNELS, LL_EFFECT_RESTARTS, "Audio channels"},
	{LL_FIELD_SHAPE, LL_EFFECT_RESTARTS, "Audio shape"},
	{LL_FIELD_MARGIN, LL_EFFECT_RESTARTS, "Audio safety margin"},
};
#define FIELD_COUNT (sizeof(FIELDS) / sizeof(FIELDS[0]))

enum ll_effect ll_field_effect(enum ll_field field)
{
	for (size_t i = 0; i < FIELD_COUNT; i++)
		if (FIELDS[i].field == field)
			return FIELDS[i].effect;
	return LL_EFFECT_LIVE;
}

unsigned ll_carriage_diff(const struct ll_carriage *running, const struct ll_carriage *wanted)
{
	unsigned diff = 0;
	if (running->video != wanted->video)
		diff |= LL_FIELD_VIDEO;
	/* The picture nobody is sending has no shape to differ in, the way
	 * sound nobody is sending has none (below). */
	if (running->video && wanted->video) {
		if (strcmp(running->codec, wanted->codec) != 0)
			diff |= LL_FIELD_PICTURE;
		/* A rate only means something to a codec, and only to the one
		 * the wire will carry. */
		if (wanted->codec[0] && running->bpp != wanted->bpp)
			diff |= LL_FIELD_BPP;
		if (strcmp(running->destination, wanted->destination) != 0)
			diff |= LL_FIELD_DESTINATION;
		/* A new stream: the packet size is in its description. */
		if (running->large_packets != wanted->large_packets)
			diff |= LL_FIELD_LARGE_PACKETS;
		/* OBS-20: the take is the sender's, decided when it opens. */
		if (strcmp(running->take, wanted->take) != 0)
			diff |= LL_FIELD_TAKE;
	}
	if (running->twin != wanted->twin)
		diff |= LL_FIELD_TWIN;
	if (running->twin && wanted->twin && running->twin_bpp != wanted->twin_bpp)
		diff |= LL_FIELD_TWIN_BPP;
	if (strcmp(running->interface, wanted->interface) != 0)
		diff |= LL_FIELD_INTERFACE;
	if (running->audio != wanted->audio)
		diff |= LL_FIELD_AUDIO;
	/* The shape of sound nobody is sending is not a difference: switching
	 * audio on or off already says everything. The margin is the sound's
	 * alone since LAT-02 (it sized the picture's queue too before). */
	if (running->audio && wanted->audio) {
		if (strcmp(running->margin, wanted->margin) != 0)
			diff |= LL_FIELD_MARGIN;
		if (strcmp(running->audio_destination, wanted->audio_destination) != 0)
			diff |= LL_FIELD_AUDIO_DESTINATION;
		if (running->mix != wanted->mix)
			diff |= LL_FIELD_CHANNELS;
		if (strcmp(running->shape, wanted->shape) != 0)
			diff |= LL_FIELD_SHAPE;
	}
	return diff;
}

bool ll_carriage_needs_restart(unsigned diff)
{
	for (size_t i = 0; i < FIELD_COUNT; i++)
		if ((diff & FIELDS[i].field) && FIELDS[i].effect == LL_EFFECT_RESTARTS)
			return true;
	return false;
}

/* Append `text` to `out`, never past `len`. */
static void append(char *out, size_t len, const char *text)
{
	const size_t used = strlen(out);
	if (used + 1 < len)
		snprintf(out + used, len - used, "%s", text);
}

/* The separator before the `index`th of `count` items: "", ", ", " and ". */
static const char *separator(size_t index, size_t count)
{
	if (index == 0)
		return "";
	return index + 1 == count ? " and " : ", ";
}

void ll_fields_named(unsigned diff, enum ll_effect effect, char *out, size_t len)
{
	if (!len)
		return;
	out[0] = '\0';
	size_t count = 0;
	for (size_t i = 0; i < FIELD_COUNT; i++)
		if ((diff & FIELDS[i].field) && FIELDS[i].effect == effect)
			count++;
	size_t index = 0;
	for (size_t i = 0; i < FIELD_COUNT; i++) {
		if (!(diff & FIELDS[i].field) || FIELDS[i].effect != effect)
			continue;
		append(out, len, separator(index++, count));
		append(out, len, FIELDS[i].name);
	}
}

static const char *shape_name(const char *shape)
{
	if (strcmp(shape, "sdi-embed") == 0)
		return "SDI embed";
	if (strcmp(shape, "sdi-embed-every-pair") == 0)
		return "SDI embed, every pair";
	return "standard";
}

/* One pending field as a person reads it: its name and what it will be. */
static void describe(enum ll_field field, const struct ll_carriage *wanted, char *out, size_t len)
{
	switch (field) {
	case LL_FIELD_PICTURE:
		snprintf(out, len, "picture %s", wanted->codec[0] ? wanted->codec : "uncompressed");
		return;
	case LL_FIELD_BPP:
		snprintf(out, len, "%.1f bits per pixel", wanted->bpp);
		return;
	case LL_FIELD_DESTINATION:
		snprintf(out, len, "destination %s", wanted->destination);
		return;
	case LL_FIELD_INTERFACE:
		snprintf(out, len, "interface %s",
			 wanted->interface[0] ? wanted->interface : "chosen by the system");
		return;
	case LL_FIELD_LARGE_PACKETS:
		snprintf(out, len, "large packets %s", wanted->large_packets ? "on" : "off");
		return;
	case LL_FIELD_VIDEO:
		snprintf(out, len, "video %s", wanted->video ? "on" : "off");
		return;
	case LL_FIELD_TAKE:
		snprintf(out, len, "the %s take",
			 strcmp(wanted->take, "queued") == 0 ? "smoothest" : "lowest-latency");
		return;
	case LL_FIELD_TWIN:
		snprintf(out, len, "the PyroWave twin %s", wanted->twin ? "on" : "off");
		return;
	case LL_FIELD_TWIN_BPP:
		snprintf(out, len, "the PyroWave twin at %.1f bits per pixel", wanted->twin_bpp);
		return;
	case LL_FIELD_AUDIO:
		snprintf(out, len, "audio %s", wanted->audio ? "on" : "off");
		return;
	case LL_FIELD_AUDIO_DESTINATION:
		snprintf(out, len, "audio destination %s", wanted->audio_destination);
		return;
	case LL_FIELD_CHANNELS:
		snprintf(out, len, "%ld audio channels", wanted->mix);
		return;
	case LL_FIELD_SHAPE:
		snprintf(out, len, "%s audio shape", shape_name(wanted->shape));
		return;
	case LL_FIELD_MARGIN:
		snprintf(out, len, "%s audio safety margin", wanted->margin);
		return;
	}
	out[0] = '\0';
}

void ll_pending_line(const struct ll_carriage *running, const struct ll_carriage *wanted,
		     char *out, size_t len)
{
	if (!len)
		return;
	out[0] = '\0';
	const unsigned diff = ll_carriage_diff(running, wanted);
	size_t count = 0;
	for (size_t i = 0; i < FIELD_COUNT; i++)
		if (diff & FIELDS[i].field)
			count++;
	if (!count)
		return;

	append(out, len, "Pending — restart the output to send ");
	size_t index = 0;
	for (size_t i = 0; i < FIELD_COUNT; i++) {
		if (!(diff & FIELDS[i].field))
			continue;
		char item[192];
		describe(FIELDS[i].field, wanted, item, sizeof(item));
		append(out, len, separator(index++, count));
		append(out, len, item);
	}
	append(out, len, ".");
}

const struct ll_carriage *ll_carriage_advertised(const struct ll_carriage *running,
						 const struct ll_carriage *wanted)
{
	return running ? running : wanted;
}
