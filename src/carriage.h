/*
 * LunaLux OBS — what a transmission carries, and what a setting needs.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-13. At the 2026-09-26 bench the output was sending uncompressed, the
 * operator chose PyroWave in the panel, and the node re-registered the
 * sender as `video/pyrowave` at once. Bench let a PyroWave tile be patched
 * to it and the tile showed NO SIGNAL, because the wire was still carrying
 * ST 2110-20. The node had been told what the *settings* said, not what the
 * *transmission* was doing.
 *
 * So there are two carriages, and this file keeps them apart:
 *
 *   - **running**: what the transmission on the wire was started with.
 *     While it runs, the node advertises this and nothing else.
 *   - **wanted**: what the settings say now. What the next start sends,
 *     and what a stopped output advertises — because a controller enabling
 *     a stopped sender *is* its next start.
 *
 * Every setting says what it needs to reach the wire (`ll_field_effect`):
 * it applies now, it restarts the stream, or it waits for the next start.
 * The difference between the two carriages, filtered by that, is the
 * panel's one pending line. Kept free of libobs and the engine so
 * `tests/test_carriage.c` can hold it to its word.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/* The output's settings that decide what a transmission carries. */
struct ll_carriage {
	/* The codec id, or "" for uncompressed ST 2110-20. */
	char codec[64];
	/* Bits per pixel; means nothing when `codec` is "". */
	double bpp;
	char destination[128];
	/* OBS-18: an 8000-byte payload budget instead of the standard 1208
	 * (ADR 0035). Means nothing when `video` is false. */
	bool large_packets;
	/* The interface name as resolved (`lunalux_normalize_interface`). */
	char interface[64];
	/* OBS-17: whether the picture is sent at all (Send video). The three
	 * picture fields above mean nothing when it is false. */
	bool video;
	bool audio;
	/* Resolved: an empty setting is already "two ports past the video".
	 * Means nothing when `audio` is false, as do the two below. */
	char audio_destination[128];
	long mix;
	char shape[32];
	/* OBS-15: "low", "normal" or "high" — see Output.Audio.Margin. */
	char margin[8];
	/* OBS-20: "live" (Lowest latency) or "queued" (Smoothest) — the
	 * picture's take. Means nothing when `video` is false. */
	char take[8];
	/* OBS-22: the PyroWave twin beside the picture (`twin.h`). Wanted:
	 * its box is ticked and the picture is uncompressed. Running: it is on
	 * the wire. Its bits per pixel mean nothing when it is false. */
	bool twin;
	double twin_bpp;
};

/* The settings, one bit each. The name on the network and Send are not
 * here: neither changes what the wire carries. */
enum ll_field {
	LL_FIELD_PICTURE = 1u << 0,
	LL_FIELD_BPP = 1u << 1,
	LL_FIELD_DESTINATION = 1u << 2,
	LL_FIELD_INTERFACE = 1u << 3,
	LL_FIELD_AUDIO = 1u << 4,
	LL_FIELD_AUDIO_DESTINATION = 1u << 5,
	LL_FIELD_CHANNELS = 1u << 6,
	LL_FIELD_SHAPE = 1u << 7,
	LL_FIELD_MARGIN = 1u << 8,
	LL_FIELD_VIDEO = 1u << 9,
	LL_FIELD_LARGE_PACKETS = 1u << 10,
	LL_FIELD_TAKE = 1u << 11,
	LL_FIELD_TWIN = 1u << 12,
	LL_FIELD_TWIN_BPP = 1u << 13,
};

enum ll_effect {
	/* Applies the moment it is changed. */
	LL_EFFECT_LIVE = 0,
	/* Changing it while sending restarts the stream to apply it: the
	 * picture breaks for a moment. For lists and switches, which change
	 * once per click. */
	LL_EFFECT_RESTARTS = 1,
	/* Sent from the next start. For typed fields and sliders, which
	 * change on every keystroke or step — a restart per character would
	 * be a stream that never settles. */
	LL_EFFECT_NEXT_START = 2,
};

enum ll_effect ll_field_effect(enum ll_field field);

/*
 * The fields in which `wanted` differs from `running`, as a mask of
 * `ll_field`. A field that means nothing on both sides (bits per pixel for
 * two uncompressed carriages; the audio fields when neither carries audio;
 * the picture fields when neither carries video) never differs.
 */
unsigned ll_carriage_diff(const struct ll_carriage *running, const struct ll_carriage *wanted);

/* Whether any field in `diff` restarts the stream. */
bool ll_carriage_needs_restart(unsigned diff);

/*
 * The fields in `diff` whose effect is `effect`, named for a person —
 * "Picture and Audio", "Destination, Interface and Bits per pixel" — into
 * `out`. Empty when there are none.
 */
void ll_fields_named(unsigned diff, enum ll_effect effect, char *out, size_t len);

/*
 * The panel's pending line while sending: what the settings hold that the
 * wire does not carry yet, and what to do about it. Empty when the wire
 * carries everything the settings say.
 *
 * Only next-start fields are pending for long; a restart field is pending
 * only if the restart it asked for did not happen.
 */
void ll_pending_line(const struct ll_carriage *running, const struct ll_carriage *wanted,
		     char *out, size_t len);

/*
 * What the node should advertise: the running transmission while there is
 * one, the settings when there is not. The rule OBS-13 exists for, in one
 * place.
 */
const struct ll_carriage *ll_carriage_advertised(const struct ll_carriage *running,
						 const struct ll_carriage *wanted);
