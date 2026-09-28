/*
 * LunaLux OBS — the panel's four lines, and the report behind them.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * See report.h. No libobs here.
 */

#include "report.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ll_panel_text(const struct ll_panel_top *top, const char *details, char *out, size_t len)
{
	char note[sizeof(top->note) + 16] = "";
	if (top->note[0])
		snprintf(note, sizeof(note), LL_LABEL_NOTE " — %s\n", top->note);
	char versions[sizeof(top->versions) + sizeof(top->versions_warning) + 32] = "";
	if (top->versions[0])
		snprintf(versions, sizeof(versions), "\n" LL_LABEL_VERSIONS " — %s%s%s", top->versions,
			 top->versions_warning[0] ? "\n" : "", top->versions_warning);
	snprintf(out, len, "%s — %s\n%s%s — %s\n%s — %s\n%s — %s%s%s%s",
		 top->state_label ? top->state_label : LL_LABEL_STATE, top->state, note,
		 top->what_label ? top->what_label : LL_LABEL_WHAT, top->what,
		 top->where_label ? top->where_label : LL_LABEL_WHERE, top->where,
		 top->fourth_label ? top->fourth_label : LL_LABEL_PENDING, top->fourth, versions,
		 details && details[0] ? "\n\n" : "", details ? details : "");
}

void ll_rate_text(uint32_t num, uint32_t den, char *out, size_t len)
{
	if (!den) {
		snprintf(out, len, "?");
		return;
	}
	if (num % den == 0) {
		snprintf(out, len, "%u", (unsigned)(num / den));
		return;
	}
	/* 60000/1001 is 59.94 to a person, and 24000/1001 is 23.98. */
	snprintf(out, len, "%.2f", (double)num / (double)den);
}

void ll_clock_text(time_t when, char *out, size_t len)
{
	struct tm local;
	if (!localtime_r(&when, &local) || !strftime(out, len, "%H:%M:%S", &local))
		snprintf(out, len, "?");
}

void ll_fallback_state(const char *state, uint64_t placed, uint64_t lost, const char *reason,
		       char *out, size_t len)
{
	if (!len)
		return;
	char loss[64] = "";
	const uint64_t total = placed + lost;
	if (total) {
		const double share = 100.0 * (double)lost / (double)total;
		if (lost && share < 1.0)
			snprintf(loss, sizeof(loss), " Under 1%% of packets lost.");
		else
			snprintf(loss, sizeof(loss), " %.0f%% of packets lost.", share);
	}
	size_t at = (size_t)snprintf(out, len, "%s%s", state ? state : "", loss);
	if (at >= len)
		return;
	if (reason && reason[0] && at + 1 < len)
		out[at++] = '\n';
	/* The reason, a sentence to a line. A ". " inside quotes is part of a
	 * path, not the end of a sentence. */
	bool quoted = false;
	for (const char *p = reason ? reason : ""; *p && at + 1 < len; p++) {
		if (*p == '\'')
			quoted = !quoted;
		if (!quoted && p[0] == '.' && p[1] == ' ') {
			out[at++] = '.';
			if (at + 1 < len)
				out[at++] = '\n';
			p++;
			continue;
		}
		out[at++] = *p;
	}
	out[at] = '\0';
}

void ll_one_line(const char *in, char *out, size_t len)
{
	if (!len)
		return;
	size_t at = 0;
	bool gap = false;
	for (const char *p = in ? in : ""; *p && at + 1 < len; p++) {
		if (*p == '\n' || *p == '\r') {
			gap = at > 0;
			continue;
		}
		if (gap) {
			out[at++] = ' ';
			gap = false;
			if (at + 1 >= len)
				break;
		}
		out[at++] = *p;
	}
	out[at] = '\0';
}

void ll_brief(const char *text, size_t max, char *out, size_t len)
{
	ll_one_line(text, out, len);
	if (strlen(out) <= max || !text)
		return;
	const char *start = text;
	while (*start == '\n' || *start == '\r')
		start++;
	snprintf(out, len, "%.*s See Details.", (int)strcspn(start, "\r\n"), start);
}

void ll_presence_brief(const char *presence, bool attached, char *out, size_t len)
{
	if (presence && attached) {
		snprintf(out, len, "on NMOS");
		return;
	}
	const char *why = presence ? strchr(presence, '\n') : NULL;
	char reason[160] = "";
	if (why) {
		snprintf(reason, sizeof(reason), "%.*s", (int)strcspn(why + 1, "\n"), why + 1);
		const size_t n = strlen(reason);
		if (n && reason[n - 1] == '.')
			reason[n - 1] = '\0';
	}
	if (reason[0])
		snprintf(out, len, "not on NMOS (%s)", reason);
	else
		snprintf(out, len, "not on NMOS");
}

/*
 * A `git describe` version — `v0.3.1-29-gd221be5`, `0.3.1` — as numbers to
 * compare: major, minor, patch, commits past the tag. False when it is not
 * one, which is then only "different", never older or newer.
 */
static bool version_numbers(const char *text, unsigned long out[4])
{
	if (!text)
		return false;
	if (*text == 'v')
		text++;
	char *end = NULL;
	for (int i = 0; i < 3; i++) {
		if (*text < '0' || *text > '9')
			return false;
		out[i] = strtoul(text, &end, 10);
		text = end;
		if (i < 2) {
			if (*text != '.')
				return false;
			text++;
		}
	}
	out[3] = 0;
	if (*text == '-' && text[1] >= '0' && text[1] <= '9')
		out[3] = strtoul(text + 1, &end, 10);
	return true;
}

/* The mismatch sentence, or "" and false when there is none to say. */
static bool versions_warning(const char *built, bool attached, const char *here, char *out,
			     size_t len)
{
	if (len)
		out[0] = '\0';
	const bool known = attached && here && here[0] && built && built[0];
	if (!known || strcmp(built, here) == 0)
		return false;
	unsigned long b[4], h[4];
	int order = 0;
	if (version_numbers(built, b) && version_numbers(here, h))
		for (int i = 0; i < 4 && !order; i++)
			order = b[i] < h[i] ? -1 : b[i] > h[i] ? 1 : 0;
	if (order < 0)
		snprintf(out, len, "This plugin was built with an older LunaLux than the one running "
				   "— reinstall the plugin.");
	else if (order > 0)
		snprintf(out, len, "This plugin was built with a newer LunaLux than the one running "
				   "— update LunaLux on this machine.");
	else
		snprintf(out, len, "This plugin was built with a different LunaLux from the one "
				   "running — reinstall the plugin.");
	return true;
}

bool ll_versions_line(const char *plugin, const char *built, bool attached, const char *here,
		      unsigned port, char *out, size_t len, char *warning, size_t warning_len)
{
	char running[96];
	if (!attached)
		snprintf(running, sizeof(running), "LunaLux here: not running (looked at localhost:%u)",
			 port);
	else if (!here || !here[0])
		snprintf(running, sizeof(running), "LunaLux here too old to say its version");
	else
		snprintf(running, sizeof(running), "LunaLux here %s", here);
	if (len)
		snprintf(out, len, "Plugin %s · built with LunaLux %s · %s",
			 plugin && plugin[0] ? plugin : "?", built && built[0] ? built : "?",
			 running);
	return versions_warning(built, attached, here, warning, warning_len);
}

bool ll_versions_text(const char *plugin, const char *built, bool attached, const char *here,
		      unsigned port, char *out, size_t len)
{
	if (!len)
		return false;
	char where[96];
	if (!attached)
		snprintf(where, sizeof(where), "not running (looked at localhost:%u)", port);
	else if (!here || !here[0])
		snprintf(where, sizeof(where), "at localhost:%u, too old to say its version", port);
	else
		snprintf(where, sizeof(where), "%s at localhost:%u", here, port);
	char warning[192];
	const bool differ = versions_warning(built, attached, here, warning, sizeof(warning));
	snprintf(out, len, "Plugin %s\nBuilt with LunaLux %s\nLunaLux on this machine %s%s%s",
		 plugin && plugin[0] ? plugin : "?", built && built[0] ? built : "?", where,
		 differ ? "\n" : "", warning);
	return differ;
}

/* The value of an SDP `c=IN IP4 <address>[/ttl]` line, into `out`. */
static bool connection_address(const char *line, size_t line_len, char *out, size_t len)
{
	const char *space = NULL;
	/* The address is the third field. */
	int fields = 0;
	for (size_t i = 0; i < line_len; i++)
		if (line[i] == ' ' && ++fields == 2) {
			space = line + i + 1;
			break;
		}
	if (!space)
		return false;
	size_t n = 0;
	while (space + n < line + line_len && space[n] != '/' && space[n] != ' ')
		n++;
	if (!n || n + 1 > len)
		return false;
	memcpy(out, space, n);
	out[n] = '\0';
	return true;
}

bool ll_sdp_destination(const char *sdp, const char *media, char *out, size_t len)
{
	if (!sdp || !media || !len)
		return false;
	char session[64] = "", section[64] = "";
	long port = -1;
	bool in_media = false, seen_media = false;
	const size_t media_len = strlen(media);
	const char *line = sdp;
	while (*line) {
		size_t n = strcspn(line, "\r\n");
		if (n > 2 && line[0] == 'm' && line[1] == '=') {
			if (in_media)
				break; /* the section we wanted is over */
			seen_media = true;
			if (n > 2 + media_len && strncmp(line + 2, media, media_len) == 0 &&
			    line[2 + media_len] == ' ') {
				in_media = true;
				port = strtol(line + 3 + media_len, NULL, 10);
			}
		} else if (n > 2 && line[0] == 'c' && line[1] == '=') {
			if (in_media)
				connection_address(line, n, section, sizeof(section));
			else if (!seen_media)
				connection_address(line, n, session, sizeof(session));
		}
		line += n;
		while (*line == '\r' || *line == '\n')
			line++;
	}
	const char *address = section[0] ? section : session;
	if (!in_media || port <= 0 || !address[0])
		return false;
	snprintf(out, len, "%s:%ld", address, port);
	return true;
}

/* Append `text` to the growing buffer, doubling as needed. */
struct text {
	char *data;
	size_t len, cap;
	bool failed;
};

static void add(struct text *t, const char *s)
{
	if (t->failed || !s)
		return;
	const size_t n = strlen(s);
	if (t->len + n + 1 > t->cap) {
		size_t cap = t->cap ? t->cap : 4096;
		while (t->len + n + 1 > cap)
			cap *= 2;
		char *grown = realloc(t->data, cap);
		if (!grown) {
			t->failed = true;
			return;
		}
		t->data = grown;
		t->cap = cap;
	}
	memcpy(t->data + t->len, s, n + 1);
	t->len += n;
}

static void add_section(struct text *t, const char *heading, const char *body, const char *none)
{
	add(t, "\n== ");
	add(t, heading);
	add(t, " ==\n");
	const bool have = body && body[0];
	add(t, have ? body : none);
	if (!have || body[strlen(body) - 1] != '\n')
		add(t, "\n");
}

char *ll_report_compose(const struct ll_report *r)
{
	struct text t = {0};
	add(&t, "LunaLux report — ");
	add(&t, r->title ? r->title : "LunaLux");
	add(&t, "\n");
	if (r->when) {
		add(&t, "Saved ");
		add(&t, r->when);
		add(&t, "\n");
	}
	add_section(&t, "Versions", r->versions, "(not known)");
	add_section(&t, "Panel", r->panel, "(empty)");
	add_section(&t, "Stream description", r->sdp, "(none — nothing is being sent or received)");
	add_section(&t, "Plugin log, last lines", r->log, "(nothing logged yet)");
	if (t.failed) {
		free(t.data);
		return NULL;
	}
	return t.data;
}

/* ------------------------------------------------------------------ */
/* The kept log lines                                                  */
/* ------------------------------------------------------------------ */

static struct {
	pthread_mutex_t lock;
	char lines[LL_LOG_LINES][LL_LOG_LINE_BYTES];
	/* The next slot to write, and how many are filled. */
	size_t next, count;
} ring = {.lock = PTHREAD_MUTEX_INITIALIZER};

void ll_log_keep(const char *line)
{
	if (!line)
		return;
	pthread_mutex_lock(&ring.lock);
	char *slot = ring.lines[ring.next];
	const size_t n = strlen(line);
	if (n < LL_LOG_LINE_BYTES) {
		memcpy(slot, line, n + 1);
	} else {
		/* Cut, and said to be cut. */
		static const char cut[] = " …";
		size_t keep = LL_LOG_LINE_BYTES - sizeof(cut);
		/* Not through the middle of a UTF-8 character. */
		while (keep && ((unsigned char)line[keep] & 0xC0) == 0x80)
			keep--;
		memcpy(slot, line, keep);
		memcpy(slot + keep, cut, sizeof(cut));
	}
	ring.next = (ring.next + 1) % LL_LOG_LINES;
	if (ring.count < LL_LOG_LINES)
		ring.count++;
	pthread_mutex_unlock(&ring.lock);
}

size_t ll_log_lines(char *out, size_t len)
{
	if (!len)
		return 0;
	out[0] = '\0';
	pthread_mutex_lock(&ring.lock);
	const size_t oldest = (ring.next + LL_LOG_LINES - ring.count) % LL_LOG_LINES;
	/* From the newest back, as many as fit; then written oldest first. */
	size_t take = 0, bytes = 0;
	while (take < ring.count) {
		const size_t i = (oldest + ring.count - 1 - take) % LL_LOG_LINES;
		const size_t n = strlen(ring.lines[i]) + 1;
		if (bytes + n + 1 > len)
			break;
		bytes += n;
		take++;
	}
	size_t at = 0;
	for (size_t k = ring.count - take; k < ring.count; k++) {
		const char *line = ring.lines[(oldest + k) % LL_LOG_LINES];
		const size_t n = strlen(line);
		memcpy(out + at, line, n);
		at += n;
		out[at++] = '\n';
	}
	out[at] = '\0';
	pthread_mutex_unlock(&ring.lock);
	return take;
}

void ll_log_clear(void)
{
	pthread_mutex_lock(&ring.lock);
	ring.next = 0;
	ring.count = 0;
	pthread_mutex_unlock(&ring.lock);
}
