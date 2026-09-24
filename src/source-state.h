/*
 * LunaLux OBS — the source's small decisions, apart from OBS.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-08. Three rules the source lives by that are worth a test of their
 * own, kept here with no libobs in them so `ctest` can run them in
 * milliseconds.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Where a source gets its stream. */
enum ll_source_mode {
	/* A controller routes one here — Bench's Connections page, or any
	 * NMOS controller. The default. */
	LL_MODE_NMOS,
	/* The operator pasted a stream description. The manual path:
	 * permanent and first-class, just not the first thing anyone sees. */
	LL_MODE_SDP,
};

#define LL_MODE_NMOS_VALUE "nmos"
#define LL_MODE_SDP_VALUE "sdp"

/*
 * Which mode a source is in, from what its settings hold.
 *
 * `saved_mode` is the mode the operator chose, or NULL if the settings have
 * never held one — every source made before OBS-08. Such a source with an
 * SDP pasted into it was being driven by that SDP, so it stays in SDP mode;
 * one with nothing pasted was waiting for a controller, which is NMOS mode.
 * An existing configuration is never changed underneath its operator.
 */
enum ll_source_mode ll_source_mode_of(const char *saved_mode, const char *sdp);

/*
 * When to look again at whether the machine's node has this source, and
 * whether what it says has changed.
 *
 * The node client retries by itself in the background; what the source
 * owes the operator is to *show* the change — log it once, and redraw a
 * properties panel that is open — rather than go on displaying what was
 * true when the panel opened. That is OBS-08 finding 2 as the operator saw
 * it. Looked at once a second from the tick, and only a change counts, so
 * a panel is redrawn on a transition and never under someone's cursor
 * otherwise.
 */
struct ll_presence_watch {
	bool known;
	bool attached;
	uint64_t note_hash;
	uint64_t next_look_ns;
};

#define LL_PRESENCE_LOOK_NS (1000000000ULL)

/* Whether it is time to look (at most once a second). Sets the next time. */
bool ll_presence_watch_due(struct ll_presence_watch *watch, uint64_t now_ns);

/*
 * Record what the node says now. True if it differs from what was last
 * recorded — including the first time, so the first state is logged.
 */
bool ll_presence_watch_changed(struct ll_presence_watch *watch, bool attached, const char *note);

/* The first line of `text`, into `out` (for a log line). */
void ll_first_line(const char *text, char *out, size_t len);
