/*
 * LunaLux OBS — the panels' shared parts: the Status group and the other
 * groups, Debug, and `Save report…` with the log it keeps.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <obs-module.h>

#include <stdbool.h>
#include <stddef.h>

#include "report.h"

/*
 * Keep this plugin's own log lines from now on (`report.h`'s ring), by
 * putting a handler in front of OBS's. Called once at module load; the
 * stop puts OBS's handler back, if nothing has been put in front of ours
 * since.
 */
void lunalux_log_capture_start(void);
void lunalux_log_capture_stop(void);

/*
 * Write a report beside the plugin's settings and, when `reveal`, show it
 * in Finder. `kind` names the file (`output`, `source`); `title` heads it;
 * `panel` is `ll_panel_text`'s block and `sdp` the stream description, or
 * NULL. The path written goes in `path` (when not NULL). False, and the
 * reason in the log, when it could not be written.
 */
bool lunalux_report_save(const char *kind, const char *title, const char *panel, const char *sdp,
			 bool reveal, char *path, size_t path_len);

/*
 * OBS-17: this machine's versions into `top` — the plugin, the LunaLux it
 * was built with and the LunaLux running here, as one line, and the
 * mismatch sentence when they differ (`ll_versions_line`).
 */
void lunalux_panel_versions(struct ll_panel_top *top);

/*
 * OBS-17: a group of like controls, drawn as OBS's own lighter rectangle
 * (`OBS_GROUP_NORMAL`). Returns its content, owned by the group, for the
 * caller to fill.
 */
obs_properties_t *lunalux_panel_add_group(obs_properties_t *props, const char *name,
					  const char *label);

/*
 * OBS-17: the Status group — the owner's "status section" at the top, above
 * everything that can be edited. The state, green for going and red for
 * stopped (`operator-ui-density`); the restart note; the format and the
 * interface; the fourth line unless `top` hides it, with `restart` — when
 * not NULL — as a button right under it; and the versions, with a mismatch
 * in red here rather than below the fold. Returns the group's content.
 */
obs_properties_t *lunalux_panel_add_status(obs_properties_t *props, const struct ll_panel_top *top,
					   obs_property_clicked_t restart, void *restart_priv);

/*
 * The Debug group: `content` (owned by it from here) and `Save report…`,
 * collapsed until its box is ticked. `opened` is called, with `priv`, when
 * the box is ticked — the panel's cue to redraw itself with figures from
 * now. `was_open` is the caller's to keep for as long as the panel can be
 * open: every redraw builds new properties, and it is what tells a tick
 * from a redraw. `report` is the button's callback, with `priv`.
 */
void lunalux_panel_add_debug(obs_properties_t *props, obs_properties_t *content, bool *was_open,
			     void (*opened)(void *priv), obs_property_clicked_t report, void *priv);

/*
 * OBS-17: `props` as the window would draw it — every property in order,
 * one per line, indented under its group: its kind, its label, its value
 * when it is a line of text, and `(hidden)` when it is not shown — after
 * applying `settings` the way the window does, so every modified callback
 * has had its say. For a test to read; returned with `bmalloc`.
 */
char *lunalux_panel_dump(obs_properties_t *props, obs_data_t *settings);

/* Whether the Debug group's content is shown; its switch in the settings.
 * The key OBS-14's Details used, so nothing that saved it changes. */
#define LL_DETAILS_KEY "details"
