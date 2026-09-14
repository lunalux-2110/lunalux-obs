/*
 * LunaLux OBS — the ST 2110-20 output.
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
extern struct obs_output_info lunalux_output_info;

/*
 * The output's control surface, and the reason it is a *source* type.
 *
 * OBS gives an output no user interface of its own: the Settings window
 * knows about streaming, recording and the virtual camera, and nothing
 * else. A plugin that wants a panel either brings Qt or borrows one, and
 * this plugin is C. So the borrowed one: a hidden source type whose
 * properties *are* the output's settings, opened from the Tools menu with
 * `obs_frontend_open_source_properties`. It is `OBS_SOURCE_CAP_DISABLED`,
 * so it is never offered in the add-source list and cannot end up in a
 * scene; it renders nothing and is created only while its window is open.
 *
 * The settings themselves live in the module's own config file, not in the
 * scene collection — this output is a property of the machine (it has one
 * destination on one network), not of a scene.
 */
extern struct obs_source_info lunalux_output_settings_info;

/*
 * Bring the output up, and take it down.
 *
 * `load` registers the two types above, reads the persisted settings,
 * creates the single output instance, adds the Tools-menu entries, and
 * starts advertising the sender on this machine's NMOS node.
 * `unload` stops the transmission, takes the sender off the node and
 * releases everything — in that order, so nothing is left advertising a
 * stream that has stopped.
 */
void lunalux_output_load(void);
void lunalux_output_unload(void);
