/*
 * LunaLux OBS — the PyroWave twin's pairing, and a stream going on across a
 * restart (OBS-22).
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * Runs in milliseconds, needs no OBS and no network: `ctest` in the build
 * directory, or `./test-twin`. The wire half — that a sender started from a
 * finished one's record carries each flow's sequence and port on — is the
 * engine's own C-ABI test (`c_abi_sender.rs`, `c_abi_codec.rs`).
 */

#include "twin.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, ...)                                            \
	do {                                                        \
		if (!(cond)) {                                      \
			fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
			fprintf(stderr, __VA_ARGS__);               \
			fprintf(stderr, "\n");                      \
			failures++;                                 \
		}                                                   \
	} while (0)

static void pairing(void)
{
	char out[128];
	/* The next ports on the output's own group (ADR 0037 §3): the picture
	 * and its RTCP, the sound and its RTCP, then the twin. */
	CHECK(ll_twin_destination("239.21.10.9:5004", out, sizeof(out)), "a group");
	CHECK(strcmp(out, "239.21.10.9:5008") == 0, "four ports along: %s", out);
	CHECK(ll_twin_destination("127.0.0.1:5004", out, sizeof(out)), "loopback");
	CHECK(strcmp(out, "127.0.0.1:5008") == 0, "loopback too: %s", out);
	CHECK(!ll_twin_destination("239.21.10.9:65532", out, sizeof(out)) && !out[0],
	      "no port past 65535");
	CHECK(!ll_twin_destination("239.21.10.9", out, sizeof(out)), "no port");
	CHECK(!ll_twin_destination("239.21.10.9:50x", out, sizeof(out)), "not a port");
	CHECK(!ll_twin_destination("", out, sizeof(out)), "empty");
	CHECK(!ll_twin_destination(NULL, out, sizeof(out)), "null");
	CHECK(!ll_twin_destination("239.21.10.9:5004", out, 8) && !out[0], "no room");

	/* Named by host, then what it is (name-things-by-host-not-lunalux). */
	ll_twin_label("", "studio-mac", out, sizeof(out));
	CHECK(strcmp(out, "studio-mac · OBS · PyroWave") == 0, "%s", out);
	ll_twin_label(NULL, "studio-mac", out, sizeof(out));
	CHECK(strcmp(out, "studio-mac · OBS · PyroWave") == 0, "%s", out);
	ll_twin_label("Studio B programme", "studio-mac", out, sizeof(out));
	CHECK(strcmp(out, "Studio B programme · PyroWave") == 0, "a chosen name: %s", out);

	/* Beside an uncompressed picture only. */
	CHECK(ll_twin_goes(true, true, ""), "raw picture, box ticked");
	CHECK(ll_twin_goes(true, true, NULL), "raw picture, no codec named");
	CHECK(!ll_twin_goes(false, true, ""), "box unticked: off by default");
	CHECK(!ll_twin_goes(true, true, "pyrowave"), "a PyroWave picture has no raw copy");
	CHECK(!ll_twin_goes(true, false, ""), "the sound alone has no picture");
}

static LlSenderContinuity ended(uint32_t video_seq, uint16_t video_port, uint16_t audio_seq,
				uint16_t audio_port)
{
	LlSenderContinuity at = {0};
	at.video = video_port != 0;
	at.video_next_sequence = video_seq;
	at.video_source_port = video_port;
	at.audio = audio_port != 0;
	at.audio_next_sequence = audio_seq;
	at.audio_source_port = audio_port;
	return at;
}

static void continuity(void)
{
	LlSenderContinuity scratch;
	struct ll_stream_end end = {0};
	CHECK(!ll_stream_end_continue(&end, "239.1.1.1:5004", "", "239.1.1.1:5006", &scratch),
	      "nothing has finished: start fresh");

	const LlSenderContinuity at = ended(0x0002FFFF, 50123, 17900, 50124);
	ll_stream_end_record(&end, "239.1.1.1:5004", "", "239.1.1.1:5006", &at);

	/* A margin, take or packet-size restart: the same stream, both flows on. */
	const LlSenderContinuity *from =
		ll_stream_end_continue(&end, "239.1.1.1:5004", "", "239.1.1.1:5006", &scratch);
	CHECK(from && from->video && from->audio, "both flows go on");
	CHECK(from && from->video_next_sequence == 0x0002FFFF && from->video_source_port == 50123,
	      "the picture from where it was");
	CHECK(from && from->audio_next_sequence == 17900 && from->audio_source_port == 50124,
	      "the sound from where it was");

	/* A new destination is a new stream: the picture starts fresh, the
	 * sound — still where it was — goes on. */
	from = ll_stream_end_continue(&end, "239.1.1.2:5004", "", "239.1.1.1:5006", &scratch);
	CHECK(from && !from->video && from->audio, "only the sound goes on");

	/* So is a new codec: Picture → PyroWave is another SSRC. */
	from = ll_stream_end_continue(&end, "239.1.1.1:5004", "pyrowave", "239.1.1.1:5006",
				      &scratch);
	CHECK(from && !from->video && from->audio, "a new picture starts fresh");

	/* Send video off: the sound alone goes on (OBS-21: it is the same
	 * stream either way). */
	from = ll_stream_end_continue(&end, "", "", "239.1.1.1:5006", &scratch);
	CHECK(from && !from->video && from->audio, "the sound alone goes on");

	/* Audio off, then on again: what the last sender did not carry starts
	 * fresh. */
	const LlSenderContinuity picture_only = ended(400, 50200, 0, 0);
	ll_stream_end_record(&end, "239.1.1.1:5004", "", "", &picture_only);
	from = ll_stream_end_continue(&end, "239.1.1.1:5004", "", "239.1.1.1:5006", &scratch);
	CHECK(from && from->video && !from->audio, "the sound starts fresh");

	/* Nothing in common: start fresh. */
	CHECK(!ll_stream_end_continue(&end, "10.0.0.5:6000", "", "", &scratch), "a new stream");

	/* The twin's own record: a picture, no sound. */
	struct ll_stream_end twin = {0};
	const LlSenderContinuity twin_at = ended(77, 50300, 0, 0);
	ll_stream_end_record(&twin, "239.1.1.1:5008", LL_TWIN_CODEC, "", &twin_at);
	from = ll_stream_end_continue(&twin, "239.1.1.1:5008", LL_TWIN_CODEC, "", &scratch);
	CHECK(from && from->video && from->video_next_sequence == 77 && !from->audio,
	      "the twin goes on");

	/* A sender that never finished cleanly leaves nothing to go on from. */
	ll_stream_end_record(&end, "239.1.1.1:5004", "", "", NULL);
	CHECK(!end.known, "no record");
}

int main(void)
{
	pairing();
	continuity();
	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	printf("twin: ok\n");
	return 0;
}
