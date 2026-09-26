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
#include <stdlib.h>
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

/* OBS-09: a description with a live m=audio line has audio; one with only
 * video, or with its audio switched off (port 0), is a video-only source. */
static void audio_is_found_in_a_description_that_carries_it(void)
{
	CHECK(ll_sdp_has_audio("v=0\r\nm=video 5004 RTP/AVP 96\r\nm=audio 5006 RTP/AVP 97\r\n"),
	      "both essences");
	CHECK(ll_sdp_has_audio("v=0\nm=audio 5006 RTP/AVP 97\n"), "audio alone, LF line ends");
	CHECK(!ll_sdp_has_audio("v=0\r\nm=video 5004 RTP/AVP 96\r\n"), "video only");
	CHECK(!ll_sdp_has_audio("v=0\r\nm=video 5004 RTP/AVP 96\r\nm=audio 0 RTP/AVP 97\r\n"),
	      "audio switched off");
	CHECK(!ll_sdp_has_audio("v=0\r\na=x:m=audio 5006\r\n"), "only a line that starts m=audio");
	CHECK(!ll_sdp_has_audio(NULL), "no description");
}

/* OBS-09: the first audio waits for a measured alignment, but never more
 * than two seconds. */
static void audio_starts_when_measured_or_after_two_seconds(void)
{
	CHECK(ll_audio_may_start(true, 0), "measured starts at once");
	CHECK(!ll_audio_may_start(false, LL_AUDIO_ALIGN_WAIT_NS - 1), "declared waits");
	CHECK(ll_audio_may_start(false, LL_AUDIO_ALIGN_WAIT_NS), "but not for ever");
}

/* N-10: a converter's two transport files, as its NMOS senders publish
 * them (the SDI 1 pair), joined into the one the audio is aligned from. */
static const char *CONVERTER_VIDEO =
	"v=0\r\n"
	"o=- 2626469105 185 IN IP4 10.0.0.2\r\n"
	"s=SDI 1\r\n"
	"t=0 0\r\n"
	"m=video 5004 RTP/AVP 96\r\n"
	"c=IN IP4 239.10.10.1/255\r\n"
	"a=source-filter:incl IN IP4 239.10.10.1 10.0.0.2\r\n"
	"a=rtpmap:96 raw/90000\r\n"
	"a=ts-refclk:ptp=IEEE1588-2008:7C-2E-0D-FF-FE-1B-A4-74:127\r\n"
	"a=mediaclk:direct=0\r\n";

static const char *CONVERTER_AUDIO =
	"v=0\r\n"
	"o=- 2626469106 185 IN IP4 10.0.0.2\r\n"
	"s=SDI 1/Audio\r\n"
	"t=0 0\r\n"
	"m=audio 5004 RTP/AVP 97\r\n"
	"c=IN IP4 239.10.10.2/255\r\n"
	"a=source-filter:incl IN IP4 239.10.10.2 10.0.0.2\r\n"
	"a=rtpmap:97 L24/48000/16\r\n"
	"a=ptime:0.125\r\n"
	"a=ts-refclk:ptp=IEEE1588-2008:7C-2E-0D-FF-FE-1B-A4-74:127\r\n"
	"a=mediaclk:direct=0\r\n";

static void two_routed_descriptions_join_into_one(void)
{
	char *joined = ll_sdp_combine(CONVERTER_VIDEO, CONVERTER_AUDIO);
	const char *expected =
		"v=0\r\n"
		"o=- 2626469105 185 IN IP4 10.0.0.2\r\n"
		"s=SDI 1\r\n"
		"t=0 0\r\n"
		"m=video 5004 RTP/AVP 96\r\n"
		"c=IN IP4 239.10.10.1/255\r\n"
		"a=source-filter:incl IN IP4 239.10.10.1 10.0.0.2\r\n"
		"a=rtpmap:96 raw/90000\r\n"
		"a=ts-refclk:ptp=IEEE1588-2008:7C-2E-0D-FF-FE-1B-A4-74:127\r\n"
		"a=mediaclk:direct=0\r\n"
		"m=audio 5004 RTP/AVP 97\r\n"
		"c=IN IP4 239.10.10.2/255\r\n"
		"a=source-filter:incl IN IP4 239.10.10.2 10.0.0.2\r\n"
		"a=rtpmap:97 L24/48000/16\r\n"
		"a=ptime:0.125\r\n"
		"a=ts-refclk:ptp=IEEE1588-2008:7C-2E-0D-FF-FE-1B-A4-74:127\r\n"
		"a=mediaclk:direct=0\r\n";
	CHECK(joined && strcmp(joined, expected) == 0, "the converter's pair:\n%s",
	      joined ? joined : "(null)");
	CHECK(ll_sdp_has_audio(joined), "the result has the sound");
	free(joined);
}

/* A sender that says its transport at session level: once joined, the
 * session is the video's, so the audio's own lines go into its section. */
static void the_sounds_session_lines_move_into_its_section(void)
{
	const char *audio = "v=0\n"
			    "o=- 1 1 IN IP4 10.0.0.9\n"
			    "s=Tone\n"
			    "c=IN IP4 239.30.0.2/32\n"
			    "t=0 0\n"
			    "a=ts-refclk:localmac=00-11-22-33-44-55\n"
			    "a=mediaclk:direct=1234\n"
			    "a=source-filter:incl IN IP4 239.30.0.2 10.0.0.9\n"
			    "m=audio 6000 RTP/AVP 97\n"
			    "a=rtpmap:97 L24/48000/2\n";
	char *joined = ll_sdp_combine(CONVERTER_VIDEO, audio);
	const char *section = joined ? strstr(joined, "m=audio") : NULL;
	CHECK(section != NULL, "joined");
	if (section) {
		CHECK(strcmp(section, "m=audio 6000 RTP/AVP 97\r\n"
				      "c=IN IP4 239.30.0.2/32\r\n"
				      "a=rtpmap:97 L24/48000/2\r\n"
				      "a=ts-refclk:localmac=00-11-22-33-44-55\r\n"
				      "a=mediaclk:direct=1234\r\n"
				      "a=source-filter:incl IN IP4 239.30.0.2 10.0.0.9\r\n") == 0,
		      "moved in:\n%s", section);
		CHECK(!strstr(joined, "s=Tone"), "the audio's own session is not kept");
	}
	free(joined);
}

/* A picture that brings its own sound: the routed sound replaces it, and
 * a section's own lines are never doubled by the session's. */
static void the_routed_sound_replaces_the_pictures_own(void)
{
	const char *pattern = "v=0\r\n"
			      "o=- 1 1 IN IP4 10.0.0.100\r\n"
			      "s=Pattern\r\n"
			      "c=IN IP4 239.21.10.1/64\r\n"
			      "t=0 0\r\n"
			      "m=video 6000 RTP/AVP 96\r\n"
			      "a=rtpmap:96 raw/90000\r\n"
			      "m=audio 6002 RTP/AVP 97\r\n"
			      "a=rtpmap:97 L24/48000/2\r\n";
	char *joined = ll_sdp_combine(pattern, CONVERTER_AUDIO);
	CHECK(joined && !strstr(joined, "m=audio 6002"), "the pattern's sound is dropped");
	CHECK(joined && strstr(joined, "m=audio 5004"), "the routed sound is there");
	CHECK(joined && strstr(joined, "c=IN IP4 239.21.10.1/64"), "the video's session c= stays");
	/* One c= in the audio section: its own, not the session's too. */
	const char *section = joined ? strstr(joined, "m=audio") : NULL;
	CHECK(section && strstr(section, "c=") == strstr(section, "c=IN IP4 239.10.10.2") &&
		      !strstr(strstr(section, "c=") + 2, "c="),
	      "one connection line");
	free(joined);
}

static void nothing_to_join_is_null(void)
{
	CHECK(!ll_sdp_combine(CONVERTER_AUDIO, CONVERTER_AUDIO), "no picture");
	CHECK(!ll_sdp_combine(CONVERTER_VIDEO, CONVERTER_VIDEO), "no sound");
	CHECK(!ll_sdp_combine(NULL, CONVERTER_AUDIO), "nothing routed to the picture");
	CHECK(!ll_sdp_combine(CONVERTER_VIDEO, NULL), "nothing routed to the sound");
	CHECK(!ll_sdp_combine("", ""), "empty");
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
	audio_is_found_in_a_description_that_carries_it();
	audio_starts_when_measured_or_after_two_seconds();
	two_routed_descriptions_join_into_one();
	the_sounds_session_lines_move_into_its_section();
	the_routed_sound_replaces_the_pictures_own();
	nothing_to_join_is_null();
	if (failures) {
		printf("%d failure(s)\n", failures);
		return 1;
	}
	printf("source-state: all passed\n");
	return 0;
}
