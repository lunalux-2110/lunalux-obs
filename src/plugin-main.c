/*
 * LunaLux OBS — module entry point.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * This plugin links libobs, which is GPLv2, so it is GPLv2-or-later. It
 * consumes the LunaLux engine crates under the *MIT* arm of their
 * "MIT OR Apache-2.0" offer — see NOTICE, and lunalux-meta ADR 0003
 * (amended 2026-09-13).
 */

#include <obs-module.h>

#include <unistd.h>

#include "lunalux-output.h"
#include "lunalux-source.h"
#include "plugin-version.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("lunalux-obs", "en-US")

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Plugin.Description");
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return "LunaLux 2110";
}

/*
 * The module-wide engine. See lunalux-source.h for why there is one.
 *
 * Not guarded by a mutex here: `lunalux_engine_new` runs once on the module
 * load thread before any source can exist, and the engine handle itself is
 * internally locked on the Rust side — which is where that lock belongs,
 * because the engine's own control plane is single-threaded by contract and
 * it is this consumer's job to serialise it, not the engine's to change.
 */
static LlEngine *engine = NULL;

LlEngine *lunalux_engine(void)
{
	return engine;
}

/*
 * This process's attachment to the machine's NMOS node (ADR 0022).
 *
 * One per module, not one per source: an attachment is "this application,
 * on this machine", and every source registers its own resource under it.
 * It is created whether or not anything is listening — attaching costs
 * nothing and blocks nobody, and a LunaLux Bench started an hour from now
 * will find these sources waiting for it.
 *
 * NULL only if the client itself would not start, which is a bug rather
 * than a machine without a node; every caller checks, and a source with no
 * attachment is a source that works from its SDP and says it has no NMOS
 * presence.
 */
static LlNode *node = NULL;

LlNode *lunalux_node(void)
{
	return node;
}

bool obs_module_load(void)
{
	engine = lunalux_engine_new();
	if (!engine) {
		blog(LOG_ERROR, "[lunalux] engine would not start: %s", lunalux_last_error());
		return false;
	}

	/*
	 * The pid tells two OBS processes on one machine apart. It is not
	 * identity — a source's identity is its own OBS uuid, which is what
	 * makes the same source next launch the same NMOS resource — so it
	 * is free to change on every run, which is exactly what a pid does.
	 */
	char instance[32];
	snprintf(instance, sizeof(instance), "%d", (int)getpid());
	node = lunalux_node_attach("lunalux-obs", instance, 0);
	if (!node) {
		/* Not fatal, and deliberately so: NMOS presence is a bonus on
		 * top of a source that works from a pasted SDP. */
		blog(LOG_WARNING, "[lunalux] no NMOS client: %s", lunalux_last_error());
	}

	obs_register_source(&lunalux_source_info);
	/*
	 * The output registers its own two types, reads its persisted
	 * settings and adds its Tools-menu entries here; it creates the
	 * single output instance later, when the frontend says loading has
	 * finished — see lunalux-output.c.
	 */
	lunalux_output_load();
	blog(LOG_INFO, "[lunalux] loaded version %s (ST 2110-20 source and output, arm64 macOS)",
	     PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	/*
	 * Sources are destroyed before modules are unloaded, so every
	 * receiver is already closed by the time this runs. Freeing the
	 * engine here is the belt to that braces: the ABI makes the order
	 * safe either way, because a receiver holds its engine alive.
	 */
	/*
	 * Detach before the engine, and before this module's code is
	 * unmapped: detaching gives the lease back — so this machine's node
	 * stops advertising these sources now rather than in thirty seconds
	 * — and joins the client's threads, which is what must happen before
	 * the dylib their code lives in goes away.
	 */
	/*
	 * The output first: it has a transmission to stop and a sender to
	 * take off the node, and both of those need the node client that the
	 * next line gives back.
	 */
	lunalux_output_unload();
	lunalux_node_detach(node);
	node = NULL;
	lunalux_engine_free(engine);
	engine = NULL;
	blog(LOG_INFO, "[lunalux] unloaded");
}
