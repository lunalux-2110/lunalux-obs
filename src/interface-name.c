/*
 * LunaLux OBS — the interface setting, normalized to a kernel name.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "interface-name.h"

#include <string.h>

const char *lunalux_normalize_interface(const char *raw, char *scratch, size_t len)
{
	if (!raw)
		return NULL;

	/* Every kernel name and every address an operator could type is one
	 * token with no space in it; the decorated label's first space is
	 * exactly where the name ends and the note ("— 10.0.0.100 · ...")
	 * begins. */
	size_t n = strspn(raw, " \t");
	const char *token = raw + n;
	n = strcspn(token, " \t");
	if (n == 0 || n >= len)
		return NULL;

	memcpy(scratch, token, n);
	scratch[n] = '\0';
	return scratch;
}
