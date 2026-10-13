/*
 * LunaLux OBS — whether a start's destination group needs the network asked.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include "group-accept.h"

#include <stdio.h>
#include <string.h>

bool ll_is_multicast_destination(const char *destination)
{
	unsigned a, b, c, d, port;
	char tail;
	if (!destination ||
	    sscanf(destination, "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &port, &tail) != 5)
		return false;
	return a >= 224 && a <= 239 && b <= 255 && c <= 255 && d <= 255 && port > 0 &&
	       port <= 65535;
}

bool ll_group_needs_check(const char *destination, const char *accepted)
{
	if (!ll_is_multicast_destination(destination))
		return false;
	if (!accepted || !accepted[0])
		return false;
	return strcmp(destination, accepted) != 0;
}

void ll_group_refusal(const char *sentence, char *out, size_t len)
{
	snprintf(out, len, "%s\nPick another group, or press Use it anyway.",
		 sentence ? sentence : "");
}
