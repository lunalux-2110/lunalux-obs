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

bool obs_module_load(void)
{
	engine = lunalux_engine_new();
	if (!engine) {
		blog(LOG_ERROR, "[lunalux] engine would not start: %s", lunalux_last_error());
		return false;
	}

	obs_register_source(&lunalux_source_info);
	blog(LOG_INFO, "[lunalux] loaded version %s (ST 2110-20 source, arm64 macOS)",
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
	lunalux_engine_free(engine);
	engine = NULL;
	blog(LOG_INFO, "[lunalux] unloaded");
}
