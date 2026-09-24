/*
 * LunaLux OBS — the ST 2110-20 source.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <obs-module.h>

#include "lunalux.h"

/* Registered by obs_module_load(). */
extern struct obs_source_info lunalux_source_info;

/*
 * The engine every source instance opens its receiver on, created once at
 * module load.
 *
 * One rather than one-per-source because sessions are already independent
 * of each other inside the engine — each owns its thread, pools and
 * counters — so a second engine would buy isolation that is already there,
 * and would foreclose the one optimisation worth keeping the door open for:
 * several receivers sharing a single Darwin BPF tap. On Darwin a tap costs
 * the kernel work on *every* packet the interface sees, not only the ones
 * that tap wants, so N taps for N sources is the thing to avoid if anyone
 * ever runs four of these at once.
 *
 * Null if the engine failed to start; every source checks.
 */
extern LlEngine *lunalux_engine(void);

/*
 * This process's attachment to the machine's NMOS node, created once at
 * module load (ADR 0022).
 *
 * One per module rather than one per source, because an attachment is this
 * *application* on this machine: each source registers its own resource
 * under it, keyed on the source's own OBS uuid.
 *
 * Null if the client would not start. A source with no attachment works
 * exactly as it always has, from the SDP in its properties, and says it has
 * no NMOS presence — which is also what it says on a machine where nothing
 * is hosting the node service.
 */
extern LlNode *lunalux_node(void);

/*
 * Whether a source destroyed right now was deleted by the operator, or is
 * leaving because OBS is quitting or closing its scene collection — the
 * difference between a controller's route being forgotten and being kept
 * (N-08, ADR 0022 addendum §3). Kept by the module from the frontend's
 * events; see `ll_departure_of` in source-state.h for the rule.
 */
extern bool lunalux_scenes_leaving(void);
