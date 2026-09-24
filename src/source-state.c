/*
 * LunaLux OBS — the source's small decisions, apart from OBS.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "source-state.h"

#include <string.h>

enum ll_source_mode ll_source_mode_of(const char *saved_mode, const char *sdp)
{
	if (saved_mode && strcmp(saved_mode, LL_MODE_SDP_VALUE) == 0)
		return LL_MODE_SDP;
	if (saved_mode && strcmp(saved_mode, LL_MODE_NMOS_VALUE) == 0)
		return LL_MODE_NMOS;
	/* Never chosen (or not a value this build knows): judge by what the
	 * source was actually doing. Whitespace is not a pasted SDP. */
	if (sdp && sdp[strspn(sdp, " \t\r\n")] != '\0')
		return LL_MODE_SDP;
	return LL_MODE_NMOS;
}

bool ll_presence_watch_due(struct ll_presence_watch *watch, uint64_t now_ns)
{
	if (watch->known && now_ns < watch->next_look_ns)
		return false;
	watch->next_look_ns = now_ns + LL_PRESENCE_LOOK_NS;
	return true;
}

/* FNV-1a: a change detector, not a security boundary. */
static uint64_t hash_of(const char *text)
{
	uint64_t hash = 1469598103934665603ULL;
	for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p; p++) {
		hash ^= *p;
		hash *= 1099511628211ULL;
	}
	return hash;
}

bool ll_presence_watch_changed(struct ll_presence_watch *watch, bool attached, const char *note)
{
	uint64_t hash = hash_of(note);
	bool changed = !watch->known || watch->attached != attached || watch->note_hash != hash;
	watch->known = true;
	watch->attached = attached;
	watch->note_hash = hash;
	return changed;
}

void ll_first_line(const char *text, char *out, size_t len)
{
	if (!len)
		return;
	if (!text)
		text = "";
	size_t n = strcspn(text, "\n");
	if (n >= len)
		n = len - 1;
	memcpy(out, text, n);
	out[n] = '\0';
}

void ll_scenes_note(struct ll_scenes *scenes, enum ll_scenes_event event)
{
	switch (event) {
	case LL_SCENES_QUITTING:
		scenes->quitting = true;
		break;
	case LL_SCENES_CLOSING:
		scenes->closing = true;
		break;
	case LL_SCENES_OPEN:
		scenes->closing = false;
		break;
	}
}

enum ll_departure ll_departure_of(const struct ll_scenes *scenes)
{
	return (scenes->quitting || scenes->closing) ? LL_DEPARTURE_LEAVING
						     : LL_DEPARTURE_REMOVED;
}
