/*
 * LunaLux OBS — choosing a codec, and holding it to the frame rate.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "codec-choice.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *ll_codec_dir(void)
{
	const char *dir = getenv("LUNALUX_CODEC_DIR");
	return (dir && dir[0]) ? dir : NULL;
}

/*
 * Walk the listing a line at a time, handing each `codec` line's fields to
 * `visit`. Fields are copied into bounded buffers; a line longer than them
 * is truncated rather than overrun.
 */
struct codec_line {
	char id[64];
	char subtype[64];
	bool encodes;
	bool decodes;
};

static bool next_codec(const char **cursor, struct codec_line *line)
{
	while (*cursor && **cursor) {
		const char *start = *cursor;
		const char *end = strchr(start, '\n');
		*cursor = end ? end + 1 : start + strlen(start);
		const size_t length = end ? (size_t)(end - start) : strlen(start);

		char copy[512];
		const size_t n = length < sizeof(copy) - 1 ? length : sizeof(copy) - 1;
		memcpy(copy, start, n);
		copy[n] = '\0';

		char *fields[6] = {0};
		char *at = copy;
		for (int i = 0; i < 6 && at; i++) {
			fields[i] = at;
			char *tab = strchr(at, '\t');
			if (tab && i < 5) {
				*tab = '\0';
				at = tab + 1;
			} else {
				at = NULL;
			}
		}
		if (!fields[0] || strcmp(fields[0], "codec") != 0 || !fields[4])
			continue;
		snprintf(line->id, sizeof(line->id), "%s", fields[1]);
		snprintf(line->subtype, sizeof(line->subtype), "%s", fields[2]);
		line->encodes = strcmp(fields[3], "1") == 0;
		line->decodes = strcmp(fields[4], "1") == 0;
		return true;
	}
	return false;
}

void ll_decodable_media_types(const char *listing, char *out, size_t len)
{
	if (!out || !len)
		return;
	snprintf(out, len, "video/raw");
	const char *cursor = listing;
	struct codec_line line;
	while (next_codec(&cursor, &line)) {
		if (!line.decodes || !line.subtype[0] || strcasecmp(line.subtype, "raw") == 0)
			continue;
		char type[80];
		snprintf(type, sizeof(type), "video/%s", line.subtype);
		if (strstr(out, type))
			continue;
		const size_t used = strlen(out);
		/* A type that would not fit whole is left out rather than
		 * advertised truncated. */
		if (used + 1 + strlen(type) + 1 > len)
			break;
		snprintf(out + used, len - used, ",%s", type);
	}
}

bool ll_codec_can_encode(const char *listing, const char *name)
{
	if (!name || !name[0])
		return false;
	const char *cursor = listing;
	struct codec_line line;
	while (next_codec(&cursor, &line)) {
		if (line.encodes &&
		    (strcasecmp(line.id, name) == 0 || strcasecmp(line.subtype, name) == 0))
			return true;
	}
	return false;
}

uint64_t ll_encode_budget_ns(uint32_t fps_num, uint32_t fps_den, double fraction)
{
	if (fps_num == 0 || fps_den == 0 || fraction <= 0.0)
		return 0;
	const double period = 1e9 * (double)fps_den / (double)fps_num;
	return (uint64_t)(period * fraction);
}

enum ll_encode_verdict ll_encode_watch_step(struct ll_encode_watch *watch, uint64_t frames,
					    uint64_t cost_ns, uint64_t budget_ns)
{
	if (frames == 0 || budget_ns == 0)
		return LL_ENCODE_KEEPING_UP;
	if (cost_ns <= budget_ns) {
		watch->strikes = 0;
		return LL_ENCODE_KEEPING_UP;
	}
	watch->strikes++;
	return watch->strikes >= LL_ENCODE_STRIKES ? LL_ENCODE_REFUSE : LL_ENCODE_BEHIND;
}
