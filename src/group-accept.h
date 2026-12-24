/*
 * LunaLux OBS — whether a start's destination group needs the network asked.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

/*
 * N-29 (ADR 0037): a multicast group belongs to a sender, and a group
 * somebody else on the network has is refused, naming them, unless the
 * operator says to use it anyway. The engine answers who has it
 * (`lunalux_group_check`); this decides when to ask.
 *
 * Only when the destination is a multicast group the output has not
 * already accepted: a sender is never refused the group it is on. An
 * output with nothing accepted yet — every output saved before N-29 —
 * keeps the destination it has, the way every pattern row kept its group.
 * Loopback and unicast are a point-to-point link, never a group anyone
 * else can be on.
 */
bool ll_group_needs_check(const char *destination, const char *accepted);

/* Whether `destination` (`239.21.10.9:5004`) is an IPv4 multicast group. */
bool ll_is_multicast_destination(const char *destination);

/*
 * The panel's line for a refused group: the engine's sentence, then what to
 * do — `239.21.12.1 is in use by studio-mac · Pattern 1.` and, on the next
 * line, `Pick another group, or press Use it anyway.`
 */
void ll_group_refusal(const char *sentence, char *out, size_t len);
