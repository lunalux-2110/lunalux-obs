/*
 * LunaLux OBS — the output's PyroWave twin, and a stream that goes on
 * across a restart.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "twin.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool ll_twin_destination(const char *video, char *out, size_t len)
{
	if (!len)
		return false;
	out[0] = '\0';
	if (!video || !video[0])
		return false;
	const char *colon = strrchr(video, ':');
	if (!colon || colon == video || !colon[1])
		return false;
	char *end = NULL;
	const long port = strtol(colon + 1, &end, 10);
	if (!end || *end || port <= 0 || port + LL_TWIN_PORT_OFFSET > 65535)
		return false;
	const int written = snprintf(out, len, "%.*s:%ld", (int)(colon - video), video,
				     port + LL_TWIN_PORT_OFFSET);
	if (written < 0 || (size_t)written >= len) {
		out[0] = '\0';
		return false;
	}
	return true;
}

void ll_twin_label(const char *chosen, const char *host, char *out, size_t len)
{
	if (!len)
		return;
	if (chosen && chosen[0])
		snprintf(out, len, "%s · PyroWave", chosen);
	else
		snprintf(out, len, "%s · OBS · PyroWave", host && host[0] ? host : "OBS");
}

bool ll_twin_goes(bool wanted, bool video, const char *codec)
{
	return wanted && video && !(codec && codec[0]);
}

static const char *or_empty(const char *text)
{
	return text ? text : "";
}

void ll_stream_end_record(struct ll_stream_end *end, const char *video_destination,
			  const char *codec, const char *audio_destination,
			  const LlSenderContinuity *at)
{
	memset(end, 0, sizeof(*end));
	if (!at)
		return;
	end->known = true;
	snprintf(end->video_destination, sizeof(end->video_destination), "%s",
		 or_empty(video_destination));
	snprintf(end->codec, sizeof(end->codec), "%s", or_empty(codec));
	snprintf(end->audio_destination, sizeof(end->audio_destination), "%s",
		 or_empty(audio_destination));
	end->at = *at;
}

const LlSenderContinuity *ll_stream_end_continue(const struct ll_stream_end *end,
						 const char *video_destination,
						 const char *codec,
						 const char *audio_destination,
						 LlSenderContinuity *scratch)
{
	if (!end || !end->known)
		return NULL;
	memset(scratch, 0, sizeof(*scratch));
	if (end->at.video && video_destination && video_destination[0] &&
	    strcmp(end->video_destination, video_destination) == 0 &&
	    strcmp(end->codec, or_empty(codec)) == 0) {
		scratch->video = 1;
		scratch->video_next_sequence = end->at.video_next_sequence;
		scratch->video_source_port = end->at.video_source_port;
	}
	if (end->at.audio && audio_destination && audio_destination[0] &&
	    strcmp(end->audio_destination, audio_destination) == 0) {
		scratch->audio = 1;
		scratch->audio_next_sequence = end->at.audio_next_sequence;
		scratch->audio_source_port = end->at.audio_source_port;
	}
	return scratch->video || scratch->audio ? scratch : NULL;
}
