/*
 * LunaLux OBS — when a start's destination group is checked (N-29).
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * Runs in milliseconds, needs no OBS and no network: `ctest` in the build
 * directory, or `./test-group-accept`.
 */

#include "group-accept.h"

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

int main(void)
{
	CHECK(ll_is_multicast_destination("239.21.10.9:5004"), "a group");
	CHECK(ll_is_multicast_destination("224.1.2.3:20000"), "the bottom of multicast");
	CHECK(!ll_is_multicast_destination("127.0.0.1:5004"), "loopback");
	CHECK(!ll_is_multicast_destination("10.0.0.5:5004"), "unicast");
	CHECK(!ll_is_multicast_destination("239.21.10.9"), "a group needs its port");
	CHECK(!ll_is_multicast_destination("239.21.10.9:5004x"), "nothing after the port");
	CHECK(!ll_is_multicast_destination(""), "empty");
	CHECK(!ll_is_multicast_destination(NULL), "null");

	/* An output saved before N-29 keeps what it has. */
	CHECK(!ll_group_needs_check("239.21.10.9:5004", ""), "nothing accepted yet");
	/* The group it is on is never re-checked. */
	CHECK(!ll_group_needs_check("239.21.10.9:5004", "239.21.10.9:5004"), "its own");
	/* A new one is. */
	CHECK(ll_group_needs_check("239.21.12.1:5021", "127.0.0.1:5004"), "loopback to a group");
	CHECK(ll_group_needs_check("239.21.10.9:5006", "239.21.10.9:5004"), "another port");
	/* Point to point is nobody else's. */
	CHECK(!ll_group_needs_check("10.0.0.5:5004", "239.21.10.9:5004"), "unicast");

	char line[160];
	ll_group_refusal("239.21.12.1 is in use by studio-mac · Pattern 1.", line, sizeof(line));
	CHECK(strcmp(line, "239.21.12.1 is in use by studio-mac · Pattern 1.\n"
			   "Pick another group, or press Use it anyway.") == 0,
	      "the refusal reads: %s", line);

	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	printf("group-accept: ok\n");
	return 0;
}
