/*
 * LunaLux OBS — the source's mode and presence rules.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-08. Every earlier test of this source used a *configured* one; these
 * are about the two moments that are not: a source OBS has just made, and
 * one made before this build that has to keep doing what it did.
 *
 * Runs in milliseconds, needs no OBS and no network: `ctest` in the build
 * directory, or `./test-source-state`.
 */

#include "source-state.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, ...)                                            \
	do {                                                        \
		if (!(cond)) {                                      \
			printf("FAIL %s:%d: ", __func__, __LINE__); \
			printf(__VA_ARGS__);                        \
			printf("\n");                               \
			failures++;                                 \
		}                                                   \
	} while (0)

static void a_fresh_source_is_an_nmos_source(void)
{
	CHECK(ll_source_mode_of(NULL, NULL) == LL_MODE_NMOS, "no settings at all");
	CHECK(ll_source_mode_of(NULL, "") == LL_MODE_NMOS, "empty SDP");
	CHECK(ll_source_mode_of(NULL, "  \r\n") == LL_MODE_NMOS, "whitespace is not an SDP");
}

static void an_old_source_with_a_pasted_sdp_keeps_playing_it(void)
{
	CHECK(ll_source_mode_of(NULL, "v=0\r\n") == LL_MODE_SDP,
	      "a source from before the switch, driven by its SDP");
}

static void the_operators_choice_wins(void)
{
	CHECK(ll_source_mode_of("nmos", "v=0\r\n") == LL_MODE_NMOS,
	      "NMOS chosen, with an SDP kept behind the switch");
	CHECK(ll_source_mode_of("sdp", "") == LL_MODE_SDP, "SDP chosen, nothing pasted yet");
	CHECK(ll_source_mode_of("bogus", "") == LL_MODE_NMOS, "an unknown value falls back");
}

static void presence_is_looked_at_once_a_second(void)
{
	struct ll_presence_watch watch = {0};
	CHECK(ll_presence_watch_due(&watch, 5), "the first look is due at once");
	ll_presence_watch_changed(&watch, false, "NMOS: not available.");
	CHECK(!ll_presence_watch_due(&watch, 5 + LL_PRESENCE_LOOK_NS / 2), "not twice a second");
	CHECK(ll_presence_watch_due(&watch, 5 + LL_PRESENCE_LOOK_NS), "due again after a second");
}

static void only_a_change_redraws(void)
{
	struct ll_presence_watch watch = {0};
	CHECK(ll_presence_watch_changed(&watch, false,
					"NMOS: not available.\nBench is not running."),
	      "the first state counts, so it is logged");
	CHECK(!ll_presence_watch_changed(&watch, false,
					 "NMOS: not available.\nBench is not running."),
	      "the same state again is not a change");
	CHECK(ll_presence_watch_changed(&watch, false, "NMOS: not available.\nBench is too old."),
	      "a different reason is a change");
	CHECK(ll_presence_watch_changed(&watch, true, "NMOS: registered."), "attaching is");
	CHECK(ll_presence_watch_changed(&watch, false, "NMOS: not available."),
	      "and so is losing it: Bench quit");
}

static void a_log_line_is_the_first_line(void)
{
	char out[16];
	ll_first_line("NMOS: registered\nwith the node", out, sizeof(out));
	CHECK(strcmp(out, "NMOS: registere") == 0, "truncated to fit: '%s'", out);
	ll_first_line("one line", out, sizeof(out));
	CHECK(strcmp(out, "one line") == 0, "'%s'", out);
	ll_first_line(NULL, out, sizeof(out));
	CHECK(out[0] == '\0', "null is empty");
}

/* N-08: the operator deletes a source in an open collection — removed. */
static void a_source_deleted_by_the_operator_is_removed(void)
{
	struct ll_scenes scenes = {0};
	CHECK(ll_departure_of(&scenes) == LL_DEPARTURE_REMOVED, "nothing said: a deletion");
	ll_scenes_note(&scenes, LL_SCENES_CLOSING);
	ll_scenes_note(&scenes, LL_SCENES_OPEN);
	CHECK(ll_departure_of(&scenes) == LL_DEPARTURE_REMOVED,
	      "in the collection opened after a switch: still a deletion");
}

/* Quitting OBS: every source leaves, whatever the frontend says after. */
static void quitting_obs_is_leaving(void)
{
	struct ll_scenes scenes = {0};
	ll_scenes_note(&scenes, LL_SCENES_QUITTING);
	CHECK(ll_departure_of(&scenes) == LL_DEPARTURE_LEAVING, "quitting");
	ll_scenes_note(&scenes, LL_SCENES_OPEN);
	CHECK(ll_departure_of(&scenes) == LL_DEPARTURE_LEAVING, "quitting is for good");
}

/* Switching scene collections: the old collection's sources leave, and
 * come back routed when it is opened again. */
static void closing_a_collection_is_leaving(void)
{
	struct ll_scenes scenes = {0};
	ll_scenes_note(&scenes, LL_SCENES_CLOSING);
	CHECK(ll_departure_of(&scenes) == LL_DEPARTURE_LEAVING, "closing a collection");
	ll_scenes_note(&scenes, LL_SCENES_OPEN);
	CHECK(ll_departure_of(&scenes) == LL_DEPARTURE_REMOVED, "and open again");
}

int main(void)
{
	a_fresh_source_is_an_nmos_source();
	an_old_source_with_a_pasted_sdp_keeps_playing_it();
	the_operators_choice_wins();
	presence_is_looked_at_once_a_second();
	only_a_change_redraws();
	a_log_line_is_the_first_line();
	a_source_deleted_by_the_operator_is_removed();
	quitting_obs_is_leaving();
	closing_a_collection_is_leaving();
	if (failures) {
		printf("%d failure(s)\n", failures);
		return 1;
	}
	printf("source-state: all passed\n");
	return 0;
}
