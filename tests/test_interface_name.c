/*
 * LunaLux OBS — the interface normalizer, against the settings it has to
 * survive.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-FIX-01: an `OBS_COMBO_TYPE_EDITABLE` combo stores the displayed text,
 * not the chosen item's value, so a picker selection round-trips through
 * `output.json` as the whole decorated label. These are the three shapes
 * `S_INTERFACE` is found in: a label the picker wrote, a bare name an older
 * build (or a hand edit) wrote, and empty, meaning "let the kernel route".
 *
 * Runs in milliseconds, needs no OBS and no network: `ctest` in the build
 * directory, or `./test-interface-name`.
 */

#include "interface-name.h"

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

static void a_decorated_label_resolves_to_the_kernel_name(void)
{
	char scratch[64];
	const char *out = lunalux_normalize_interface("en5 — 10.0.0.100 · MTU 1500 · up", scratch,
						      sizeof(scratch));
	CHECK(out && strcmp(out, "en5") == 0, "got %s", out ? out : "(null)");
}

static void a_not_usable_label_resolves_too(void)
{
	char scratch[64];
	const char *out = lunalux_normalize_interface(
		"bridge0 — Thunderbolt Bridge · no IPv4 address · MTU 1500 · up  (not usable)",
		scratch, sizeof(scratch));
	CHECK(out && strcmp(out, "bridge0") == 0, "got %s", out ? out : "(null)");
}

static void a_bare_kernel_name_still_works(void)
{
	char scratch[64];
	const char *out = lunalux_normalize_interface("en5", scratch, sizeof(scratch));
	CHECK(out && strcmp(out, "en5") == 0, "got %s", out ? out : "(null)");
}

static void a_hand_typed_address_still_works(void)
{
	char scratch[64];
	const char *out = lunalux_normalize_interface("10.0.0.100", scratch, sizeof(scratch));
	CHECK(out && strcmp(out, "10.0.0.100") == 0, "got %s", out ? out : "(null)");
}

static void empty_still_means_let_the_kernel_route(void)
{
	char scratch[64];
	CHECK(lunalux_normalize_interface("", scratch, sizeof(scratch)) == NULL,
	      "empty should resolve to no interface");
	CHECK(lunalux_normalize_interface(NULL, scratch, sizeof(scratch)) == NULL,
	      "NULL should resolve to no interface");
	CHECK(lunalux_normalize_interface("   ", scratch, sizeof(scratch)) == NULL,
	      "whitespace-only should resolve to no interface");
}

static void a_token_too_long_for_scratch_is_refused_not_truncated(void)
{
	char scratch[4];
	CHECK(lunalux_normalize_interface("en5", scratch, sizeof(scratch)) != NULL,
	      "en5 fits in 4 bytes with the NUL");
	CHECK(lunalux_normalize_interface("bridge0", scratch, sizeof(scratch)) == NULL,
	      "bridge0 does not fit in 4 bytes and must not be silently cut to \"bri\"");
}

int main(void)
{
	a_decorated_label_resolves_to_the_kernel_name();
	a_not_usable_label_resolves_too();
	a_bare_kernel_name_still_works();
	a_hand_typed_address_still_works();
	empty_still_means_let_the_kernel_route();
	a_token_too_long_for_scratch_is_refused_not_truncated();

	if (failures) {
		printf("\n%d check(s) failed\n", failures);
		return 1;
	}
	printf("interface-name: all checks passed\n");
	return 0;
}
