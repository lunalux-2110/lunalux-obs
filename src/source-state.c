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

#include <stdlib.h>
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

bool ll_sdp_has_audio(const char *sdp)
{
	if (!sdp)
		return false;
	const char *line = sdp;
	while (*line) {
		if (strncmp(line, "m=audio ", 8) == 0) {
			const char *port = line + 8;
			while (*port == ' ')
				port++;
			/* Port 0 is RFC 4566's "this stream is off". */
			if (*port >= '1' && *port <= '9')
				return true;
		}
		const char *next = strchr(line, '\n');
		if (!next)
			break;
		line = next + 1;
	}
	return false;
}

bool ll_audio_may_start(bool measured, uint64_t waited_ns)
{
	return measured || waited_ns >= LL_AUDIO_ALIGN_WAIT_NS;
}

/* ------------------------------------------------------------------ */
/* N-10: joining a picture's description and a sound's                 */
/* ------------------------------------------------------------------ */

struct sdp_line {
	const char *text;
	size_t len;
};

/* The line at `*at`, without its line ending, and `*at` moved past it.
 * False at the end of the text. */
static bool take_line(const char **at, struct sdp_line *line)
{
	if (!*at || !**at)
		return false;
	const char *start = *at;
	size_t n = strcspn(start, "\n");
	*at = start[n] ? start + n + 1 : start + n;
	if (n && start[n - 1] == '\r')
		n--;
	line->text = start;
	line->len = n;
	return true;
}

static bool starts(const struct sdp_line *line, const char *prefix)
{
	size_t n = strlen(prefix);
	return line->len >= n && memcmp(line->text, prefix, n) == 0;
}

struct sdp_out {
	char *text;
	size_t len;
	size_t cap;
	bool failed;
};

static void put(struct sdp_out *out, const struct sdp_line *line)
{
	if (out->failed || !line->len)
		return;
	size_t need = out->len + line->len + 3;
	if (need > out->cap) {
		size_t cap = out->cap ? out->cap : 1024;
		while (cap < need)
			cap *= 2;
		char *grown = realloc(out->text, cap);
		if (!grown) {
			out->failed = true;
			return;
		}
		out->text = grown;
		out->cap = cap;
	}
	memcpy(out->text + out->len, line->text, line->len);
	out->len += line->len;
	memcpy(out->text + out->len, "\r\n", 3);
	out->len += 2;
}

/* The session-level lines of `sdp` that describe a section's transport, in
 * the order the section wants them: the connection first. */
static const char *const MOVED[] = {"c=", "a=ts-refclk:", "a=mediaclk:", "a=source-filter:"};
#define MOVED_KINDS (sizeof(MOVED) / sizeof(MOVED[0]))

/* Every session-level line of `sdp` that starts `prefix`. */
static void put_session(struct sdp_out *out, const char *sdp, const char *prefix)
{
	const char *at = sdp;
	struct sdp_line line;
	while (take_line(&at, &line) && !starts(&line, "m="))
		if (starts(&line, prefix))
			put(out, &line);
}

/* Copy the first section of `sdp` whose `m=` line starts `m_prefix`, and
 * say whether one was found. `session` copies the session lines before it;
 * `moved` carries the session lines named in MOVED into the section, each
 * kind only when the section has none of its own. */
static bool copy_section(struct sdp_out *out, const char *sdp, const char *m_prefix, bool session,
			 bool moved)
{
	/* What the section declares of each moved kind. */
	bool has[MOVED_KINDS] = {false};
	bool found = false;
	bool in_section = false;
	const char *at = sdp;
	struct sdp_line line;
	while (take_line(&at, &line)) {
		if (starts(&line, "m=")) {
			if (found)
				break;
			in_section = starts(&line, m_prefix);
			found = in_section;
			continue;
		}
		if (in_section)
			for (size_t k = 0; k < MOVED_KINDS; k++)
				if (starts(&line, MOVED[k]))
					has[k] = true;
	}
	if (!found)
		return false;

	/* Session lines, then the section; the moved kinds go in after the
	 * `m=` line (the connection) or at its end (the attributes). */
	bool seen_m = false;
	in_section = false;
	found = false;
	at = sdp;
	while (take_line(&at, &line)) {
		if (starts(&line, "m=")) {
			if (found)
				break;
			seen_m = true;
			in_section = starts(&line, m_prefix);
			found = in_section;
			if (!in_section)
				continue;
			put(out, &line);
			if (moved && !has[0])
				put_session(out, sdp, MOVED[0]);
			continue;
		}
		if (in_section || (session && !seen_m))
			put(out, &line);
	}
	if (moved)
		for (size_t k = 1; k < MOVED_KINDS; k++)
			if (!has[k])
				put_session(out, sdp, MOVED[k]);
	return true;
}

char *ll_sdp_combine(const char *video, const char *audio)
{
	if (!video || !audio)
		return NULL;
	struct sdp_out out = {0};
	if (!copy_section(&out, video, "m=video ", true, false) ||
	    !copy_section(&out, audio, "m=audio ", false, true) || out.failed) {
		free(out.text);
		return NULL;
	}
	out.text[out.len] = '\0';
	return out.text;
}
