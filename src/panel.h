/*
 * LunaLux OBS — the panels' shared parts: the four lines, Details, and
 * `Save report…` with the log it keeps.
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
 * The four lines at the top of a panel (OBS-14), as label-and-value rows.
 * Green for going, red for stopped (`operator-ui-density`).
 */
void lunalux_panel_add_top(obs_properties_t *props, const struct ll_panel_top *top);

/*
 * The Details group: `content` (owned by it from here), collapsed until its
 * box is ticked. `opened` is called, with `priv`, when the box is ticked —
 * the panel's cue to redraw itself with figures from now. `was_open` is
 * the caller's to keep for as long as the panel can be open: every redraw
 * builds new properties, and it is what tells a tick from a redraw.
 */
void lunalux_panel_add_details(obs_properties_t *props, obs_properties_t *content,
			       bool *was_open, void (*opened)(void *priv), void *priv);

/* Whether a Details group's content is shown; its switch in the settings. */
#define LL_DETAILS_KEY "details"

/*
 * OBS-12: which plugin, which engine and which Bench, under the report
 * button — three short lines, and a red one when the engine and Bench
 * differ.
 */
void lunalux_panel_add_versions(obs_properties_t *props);

/* The `Save report…` button. */
void lunalux_panel_add_report_button(obs_properties_t *props, obs_property_clicked_t clicked,
				     void *priv);
