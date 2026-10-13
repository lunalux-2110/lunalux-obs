/*
 * LunaLux OBS — the output's PyroWave twin, and a stream that goes on
 * across a restart.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-22. The owner's difference tile (MV-32) wants two copies of one OBS
 * canvas, one raw and one PyroWave, and the output sent one. *Also send
 * PyroWave* is a second sender beside an uncompressed picture, fed the same
 * frames: the pattern tool's `--codec` twin (LAT-01), on the output's own
 * group, as ADR 0037 §3 puts it — "the sound and the codec twin follow the
 * video". This file is how the twin pairs with the picture: where it goes,
 * what it is called, its key on the node, and when it goes at all.
 *
 * And OBS-21's finding, for both senders: every restart began each flow's
 * sequence number at the same value again and bound a new source port, so
 * a receiver still routed to the stream counted the jump as loss. The
 * engine now says where a stopped sender's flows left off
 * (`lunalux_sender_finish`) and starts a sender from there
 * (`LlSenderConfig::continue_from`). Whether the new sender *is* the same
 * stream is this side's to judge: the same destination and the same
 * picture. `ll_stream_end` keeps that judgement.
 *
 * Free of libobs, so `tests/test_twin.c` can hold it to its word.
 */

#pragma once

#include <lunalux.h>

#include <stdbool.h>
#include <stddef.h>

/* The codec the twin sends with. */
#define LL_TWIN_CODEC "pyrowave"
/* The twin's key on the node: the output's own, with this suffix — one
 * identity, three flows, as the audio sender's `-audio` is. */
#define LL_TWIN_KEY_SUFFIX "-pyrowave"
/* How many ports past the picture the twin takes on the same group: the
 * picture and its RTCP, then the sound and its RTCP, then the twin. */
#define LL_TWIN_PORT_OFFSET 4

/*
 * Where the twin goes, given where the picture goes: the same address,
 * `LL_TWIN_PORT_OFFSET` ports along. False, with `out` empty, when the
 * picture's destination is not an address and port, or the twin's port
 * would be past 65535.
 */
bool ll_twin_destination(const char *video, char *out, size_t len);

/*
 * The twin's name on the network. With a name chosen for the output it is
 * "<name> · PyroWave"; without one, "<host> · OBS · PyroWave". `host` is
 * this machine's short name (no domain).
 */
void ll_twin_label(const char *chosen, const char *host, char *out, size_t len);

/*
 * Whether the twin goes: its box is ticked, a picture is sent, and the
 * picture is uncompressed. A PyroWave picture has no raw copy to be the
 * twin of; the sound alone has no picture at all.
 */
bool ll_twin_goes(bool wanted, bool video, const char *codec);

/*
 * Where a stream's flows ended, and what it was: the picture's destination
 * and codec ("" for uncompressed) and the sound's destination ("" for
 * none). `known` is false until a sender has finished.
 */
struct ll_stream_end {
	bool known;
	char video_destination[128];
	char codec[64];
	char audio_destination[128];
	LlSenderContinuity at;
};

/* A sender to these destinations has finished at `at`. */
void ll_stream_end_record(struct ll_stream_end *end, const char *video_destination,
			  const char *codec, const char *audio_destination,
			  const LlSenderContinuity *at);

/*
 * What a sender starting now goes on from, written into `scratch` — or
 * NULL, to start fresh. A flow goes on only if the last one to finish was
 * the same stream: the picture to the same destination with the same codec
 * (a new codec is a new stream, with a new SSRC), the sound to the same
 * destination. A flow the last sender did not carry starts fresh.
 */
const LlSenderContinuity *ll_stream_end_continue(const struct ll_stream_end *end,
						 const char *video_destination,
						 const char *codec,
						 const char *audio_destination,
						 LlSenderContinuity *scratch);
