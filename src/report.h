/*
 * LunaLux OBS — the panel's four lines, and the report behind them.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-14. At the 2026-09-26 bench the owner called the output's panel "a
 * wall of unknowable debug text": every brief had added its lines, and none
 * of it could be selected, because OBS draws info text as a label. So each
 * panel now opens with four lines an operator reads in five seconds — is it
 * going, what, where, and what is waiting — and everything else is behind
 * `Details…`. The copy path OBS does not give is a file: `Save report…`
 * writes the whole block, the versions, the stream description and this
 * plugin's last log lines beside the plugin's settings.
 *
 * This file is the part of that with no libobs in it, so
 * `tests/test_report.c` can hold it to its word: the four lines as text,
 * the report's layout, and the ring the log lines are kept in.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/*
 * The Status group at the top of a panel (OBS-14's four lines; OBS-17 put
 * them in a group with the restart note and the versions). Each is a
 * value; the panel puts its label beside it and the text form puts the
 * label in front of it.
 */
struct ll_panel_top {
	/* Green when true (sending, receiving), red when false. */
	bool ok;
	/* The labels. NULL takes the output's: Output status, Output format,
	 * Output interface, Pending. */
	const char *state_label;
	const char *what_label;
	const char *where_label;
	const char *fourth_label;
	char state[512];
	char what[384];
	char where[512];
	/* The output's pending change, or the source's sound. */
	char fourth[512];
	/* OBS-17: the panel leaves the fourth line out — the output's Pending
	 * when nothing is pending. The text form says it either way. */
	bool fourth_hidden;
	/* OBS-17: why the transmission last restarted, while that is news
	 * ("Restarted for the Picture change."); "" otherwise. */
	char note[256];
	/* OBS-17: the versions as one line (`ll_versions_line`), and the
	 * mismatch sentence when there is one, else "". */
	char versions[384];
	char versions_warning[256];
};

/* The labels, as the panel and the text both say them. */
#define LL_LABEL_STATE "Output status"
#define LL_LABEL_WHAT "Output format"
#define LL_LABEL_WHERE "Output interface"
#define LL_LABEL_PENDING "Pending"
#define LL_LABEL_SOURCE_STATE "Source status"
#define LL_LABEL_SOURCE_WHAT "Source format"
#define LL_LABEL_SOURCE_WHERE "Source interface"
#define LL_LABEL_SOUND "Sound"
#define LL_LABEL_NOTE "Note"
#define LL_LABEL_VERSIONS "Versions"

/*
 * The Status group as text, one line each — `Output status — Sending since
 * 14:32:05.`, the note when there is one, format, interface, the fourth
 * line (always, hidden or not), the versions and their warning — then a
 * blank line and `details`. What the test hook logs and a report carries.
 */
void ll_panel_text(const struct ll_panel_top *top, const char *details, char *out, size_t len);

/* A frame rate for a person: `60`, `59.94`, `29.97`, `25`. */
void ll_rate_text(uint32_t num, uint32_t den, char *out, size_t len);

/* A wall-clock time as `14:32:05`, in this machine's time zone. */
void ll_clock_text(time_t when, char *out, size_t len);

/* `in` on one line: every run of newlines becomes a space. */
void ll_one_line(const char *in, char *out, size_t len);

/*
 * A reason for the Status line: the whole of `text` on one line when that
 * is at most `max` characters, else its first line and " See Details."
 */
void ll_brief(const char *text, size_t max, char *out, size_t len);

/*
 * R-40: the Status line of a receiver on the socket fallback. `state` is
 * what it would otherwise say ("Receiving since 14:32:05."); then the share
 * of packets lost so far, from the session's `placed` and `lost` counters
 * (left out before any packet); then `reason`
 * (`lunalux_receiver_capture_fallback`), which ends in the fix — one
 * sentence per line, since a wall of text is not read at the bench.
 */
void ll_fallback_state(const char *state, uint64_t placed, uint64_t lost, const char *reason,
		       char *out, size_t len);

/*
 * Whether this app is on NMOS, in a few words for the Where line, from the
 * engine's presence sentence (`lunalux_node_presence`): "on NMOS", or "not
 * on NMOS (LunaLux Bench is not running)" — the sentence's second line is
 * its reason. `presence` NULL means there is no node client at all.
 */
void ll_presence_brief(const char *presence, bool attached, char *out, size_t len);

/*
 * Where an SDP's `media` section (`video` or `audio`) is sent:
 * `239.21.10.9:5004`, from its connection line and its port. The media
 * section's own `c=` wins over the session's, as RFC 8866 says. False when
 * the description has no such section or no address.
 */
bool ll_sdp_destination(const char *sdp, const char *media, char *out, size_t len);

/*
 * OBS-17: which plugin, which LunaLux it was built with, and which LunaLux
 * is running here, as one line for the Status group, in ADR 0033's words:
 *
 *   Plugin v0.3.1-10-g1a2b3c4 · built with LunaLux v0.3.1-29-gd221be5 ·
 *   LunaLux here v0.3.1-29-gd221be5
 *
 * `here` is the attach reply's version (`lunalux_node_host_version`), NULL
 * when it did not say; `attached` whether there is an attachment at all;
 * `port` the one this plugin dials. True when the two LunaLux versions are
 * both known and differ; `warning` then says so and what to do — "This
 * plugin was built with an older LunaLux than the one running — reinstall
 * the plugin." — and is "" otherwise. Versions are told, not enforced.
 */
bool ll_versions_line(const char *plugin, const char *built, bool attached, const char *here,
		      unsigned port, char *out, size_t len, char *warning, size_t warning_len);

/*
 * The same, one per line, for a report's Versions section:
 *
 *   Plugin v0.3.1-10-g1a2b3c4
 *   Built with LunaLux v0.3.1-29-gd221be5
 *   LunaLux on this machine v0.3.1-29-gd221be5 at localhost:7811
 *
 * and the warning as a last line when they differ.
 */
bool ll_versions_text(const char *plugin, const char *built, bool attached, const char *here,
		      unsigned port, char *out, size_t len);

/* What a report is made of. Any string may be NULL. */
struct ll_report {
	/* "LunaLux 2110 Output", or the source's name. */
	const char *title;
	/* When it was saved, as a person reads it. */
	const char *when;
	/* One line each: plugin, OBS, engine, Bench, machine. */
	const char *versions;
	/* `ll_panel_text`'s whole block. */
	const char *panel;
	/* The stream description being sent or received. */
	const char *sdp;
	/* The plugin's own log lines, oldest first. */
	const char *log;
};

/* The report as one text, to free with `free`. NULL only if out of memory. */
char *ll_report_compose(const struct ll_report *report);

/*
 * The plugin's own log lines, kept so a report can carry them.
 *
 * A ring of the last LL_LOG_LINES lines, each cut at LL_LOG_LINE_BYTES.
 * Safe from any thread: the log is written from all of them.
 */
#define LL_LOG_LINES 200
#define LL_LOG_LINE_BYTES 2048

void ll_log_keep(const char *line);

/*
 * The kept lines, oldest first, one per line, into `out` (always
 * NUL-terminated). Returns how many lines were written; when `out` is too
 * small for all of them, the newest are kept and the oldest left out.
 */
size_t ll_log_lines(char *out, size_t len);

/* Forget every kept line (tests). */
void ll_log_clear(void);
