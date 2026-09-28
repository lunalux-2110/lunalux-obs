/*
 * LunaLux OBS — the panels' shared parts: the four lines, Details, and
 * `Save report…` with the log it keeps.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS draws a panel's info text as a label nobody can select, and the owner
 * was left to screenshot the panel and have a session read the picture. So
 * the copy path is a file: the whole panel, the versions, the stream
 * description and this plugin's last log lines, written beside the
 * plugin's settings and shown in Finder — something to attach, paste from,
 * or hand to a session on another machine.
 */

#include "panel.h"
#include "lunalux-source.h"
#include "plugin-version.h"

#include <obs-module.h>
#include <util/base.h>
#include <util/dstr.h>
#include <util/platform.h>

#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

/* ------------------------------------------------------------------ */
/* The plugin's own log lines                                          */
/* ------------------------------------------------------------------ */

/*
 * libobs has one log handler, and OBS's frontend owns it — it is what
 * writes the log file. So this one goes in front of it and hands every
 * message on unchanged, keeping a copy of the ones that are this plugin's.
 * Every one of those starts `[lunalux]` in its format string, which is
 * checked before anything is formatted: the rest of OBS's logging pays one
 * `strstr`.
 */
static log_handler_t obs_handler = NULL;
static void *obs_param = NULL;
static bool capturing = false;

static void keep_and_pass(int level, const char *format, va_list args, void *param)
{
	UNUSED_PARAMETER(param);
	if (format && strstr(format, "[lunalux]")) {
		char line[LL_LOG_LINE_BYTES];
		/* The time as OBS's own log file writes it, so a line in a
		 * report can be found in the file. */
		struct timeval now;
		struct tm local;
		gettimeofday(&now, NULL);
		localtime_r(&now.tv_sec, &local);
		int at = (int)strftime(line, sizeof(line), "%H:%M:%S", &local);
		at += snprintf(line + at, sizeof(line) - (size_t)at, ".%03d: ",
			       (int)(now.tv_usec / 1000));
		va_list copy;
		va_copy(copy, args);
		vsnprintf(line + at, sizeof(line) - (size_t)at, format, copy);
		va_end(copy);
		ll_log_keep(line);
	}
	if (obs_handler)
		obs_handler(level, format, args, obs_param);
}

void lunalux_log_capture_start(void)
{
	if (capturing)
		return;
	base_get_log_handler(&obs_handler, &obs_param);
	base_set_log_handler(keep_and_pass, NULL);
	capturing = true;
}

void lunalux_log_capture_stop(void)
{
	if (!capturing)
		return;
	/* Put OBS's back only if ours is still the one in front: taking out
	 * a handler somebody chained after ours would take theirs out too. */
	log_handler_t current = NULL;
	void *param = NULL;
	base_get_log_handler(&current, &param);
	if (current == keep_and_pass)
		base_set_log_handler(obs_handler, obs_param);
	capturing = false;
}

/* ------------------------------------------------------------------ */
/* The file                                                            */
/* ------------------------------------------------------------------ */

/*
 * What this machine says about its versions: whether the plugin is attached
 * to the LunaLux running here, that LunaLux's version (NULL when it did not
 * say; free with `lunalux_string_free`) and the port dialled. One reading
 * for the panel's line and the report's block, so the two cannot disagree.
 */
static char *running_version(bool *attached, unsigned *port)
{
	LlNode *node = lunalux_node();
	int32_t is_attached = 0;
	uint16_t dialled = 0;
	char *here = NULL;
	if (node) {
		char *presence = lunalux_node_presence(node, &is_attached);
		lunalux_string_free(presence);
		here = lunalux_node_host_version(node, &dialled);
	}
	*attached = is_attached != 0;
	*port = dialled;
	return here;
}

/*
 * OBS-12's Versions block — this plugin, the LunaLux it was built with, and
 * the LunaLux running here (`ll_versions_text`), for a report. True when
 * the two LunaLux versions differ.
 */
static bool versions_block(char *out, size_t len)
{
	bool attached;
	unsigned port;
	char *here = running_version(&attached, &port);
	const bool differ =
		ll_versions_text(PLUGIN_VERSION, lunalux_version(), attached, here, port, out, len);
	lunalux_string_free(here);
	return differ;
}

void lunalux_panel_versions(struct ll_panel_top *top)
{
	bool attached;
	unsigned port;
	char *here = running_version(&attached, &port);
	ll_versions_line(PLUGIN_VERSION, lunalux_version(), attached, here, port, top->versions,
			 sizeof(top->versions), top->versions_warning, sizeof(top->versions_warning));
	lunalux_string_free(here);
}

/* The Versions block, then the OBS running it and the machine. Whether it
 * is on NMOS is in the panel's Where line and Details already. */
static void versions(char *out, size_t len)
{
	char host[128] = "?";
	gethostname(host, sizeof(host) - 1);
	char macos[64] = "?";
	size_t macos_len = sizeof(macos);
	if (sysctlbyname("kern.osproductversion", macos, &macos_len, NULL, 0) != 0)
		snprintf(macos, sizeof(macos), "?");
	char block[512];
	versions_block(block, sizeof(block));
	snprintf(out, len,
		 "%s\n"
		 "OBS: %s (this plugin was built for OBS %s)\n"
		 "Machine: %s, macOS %s",
		 block, obs_get_version_string(), PLUGIN_OBS_VERSION, host, macos);
}

/* `kind` and the time, as a file name a shell does not need quoting for. */
static void file_name(const char *kind, time_t when, char *out, size_t len)
{
	struct tm local;
	localtime_r(&when, &local);
	char stamp[32];
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
	char safe[64];
	size_t n = 0;
	for (const char *p = kind; *p && n + 1 < sizeof(safe); p++) {
		const char c = *p;
		const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
				   (c >= '0' && c <= '9') || c == '-' || c == '_';
		safe[n++] = plain ? c : '-';
	}
	safe[n] = '\0';
	snprintf(out, len, "report-%s-%s.txt", safe, stamp);
}

/* Finder, with the file selected. `open -R` returns as soon as Finder has
 * been asked. */
static void reveal_in_finder(const char *path)
{
	char *const argv[] = {"/usr/bin/open", "-R", (char *)path, NULL};
	pid_t pid;
	if (posix_spawn(&pid, argv[0], NULL, NULL, argv, environ) != 0) {
		blog(LOG_WARNING, "[lunalux] could not show the report in Finder");
		return;
	}
	int status;
	waitpid(pid, &status, 0);
}

bool lunalux_report_save(const char *kind, const char *title, const char *panel, const char *sdp,
			 bool reveal, char *path_out, size_t path_len)
{
	if (path_out && path_len)
		path_out[0] = '\0';
	const time_t now = time(NULL);
	char when[64];
	struct tm local;
	localtime_r(&now, &local);
	strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S %Z", &local);

	char version_lines[1024];
	versions(version_lines, sizeof(version_lines));

	static char log[LL_LOG_LINES * LL_LOG_LINE_BYTES + 1];
	static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&log_lock);
	ll_log_lines(log, sizeof(log));
	const struct ll_report report = {
		.title = title,
		.when = when,
		.versions = version_lines,
		.panel = panel,
		.sdp = sdp,
		.log = log,
	};
	char *text = ll_report_compose(&report);
	pthread_mutex_unlock(&log_lock);
	if (!text) {
		blog(LOG_WARNING, "[lunalux] could not put the report together");
		return false;
	}

	char name[128];
	file_name(kind, now, name, sizeof(name));
	char *dir = obs_module_config_path("");
	char *path = obs_module_config_path(name);
	bool written = false;
	if (dir && path) {
		os_mkdirs(dir);
		written = os_quick_write_utf8_file(path, text, strlen(text), false);
	}
	free(text);
	if (written) {
		blog(LOG_INFO, "[lunalux] saved a report to %s", path);
		if (path_out)
			snprintf(path_out, path_len, "%s", path);
		if (reveal)
			reveal_in_finder(path);
	} else {
		blog(LOG_WARNING, "[lunalux] could not write a report to %s", path ? path : "(no path)");
	}
	bfree(dir);
	bfree(path);
	return written;
}

/* ------------------------------------------------------------------ */
/* The panel's parts                                                   */
/* ------------------------------------------------------------------ */

/* One of the four lines: its label, and the value beside it. */
static void add_top_line(obs_properties_t *props, const char *name, const char *label,
			 const char *value, enum obs_text_info_type type)
{
	obs_property_t *line = obs_properties_add_text(props, name, label, OBS_TEXT_INFO);
	/* An info property with no value in the settings and a long
	 * description is drawn as a label and a value, like a field. */
	obs_property_set_long_description(line, value);
	obs_property_text_set_info_type(line, type);
}

/* A value as the panel shows it: beside its label, it reads as a sentence
 * — "nothing." is "Nothing.", "a pasted SDP" is "A pasted SDP". */
static void add_value_line(obs_properties_t *props, const char *name, const char *label,
			   const char *value)
{
	char shown[640];
	snprintf(shown, sizeof(shown), "%s", value);
	/* ...but a name is a name: `en5` and `lo0` stay as the system spells
	 * them. A first word with a digit in it is a device, not a sentence. */
	const size_t first_word = strcspn(shown, " ");
	const bool named = strcspn(shown, "0123456789") < first_word;
	if (!named && shown[0] >= 'a' && shown[0] <= 'z')
		shown[0] = (char)(shown[0] - 'a' + 'A');
	add_top_line(props, name, label, shown, OBS_TEXT_INFO_NORMAL);
}

obs_properties_t *lunalux_panel_add_group(obs_properties_t *props, const char *name,
					  const char *label)
{
	obs_properties_t *content = obs_properties_create();
	obs_properties_add_group(props, name, label, OBS_GROUP_NORMAL, content);
	return content;
}

obs_properties_t *lunalux_panel_add_status(obs_properties_t *props, const struct ll_panel_top *top,
					   obs_property_clicked_t restart, void *restart_priv)
{
	obs_properties_t *status =
		lunalux_panel_add_group(props, "status_group", obs_module_text("Group.Status"));

	/* OBS's themes have a red for info text and no green, so going is
	 * drawn in one. */
	char state[640];
	if (top->ok)
		snprintf(state, sizeof(state), "<span style=\"color:#3fb950;\">%s</span>", top->state);
	else
		snprintf(state, sizeof(state), "%s", top->state);
	add_top_line(status, "top_state", top->state_label ? top->state_label : LL_LABEL_STATE,
		     state, top->ok ? OBS_TEXT_INFO_NORMAL : OBS_TEXT_INFO_ERROR);
	/* Why it last restarted, under the status it explains (bench
	 * 2026-09-27: switching the Picture showed no sign it had restarted —
	 * the sentence was in Details). */
	if (top->note[0])
		add_top_line(status, "top_note", "", top->note, OBS_TEXT_INFO_NORMAL);
	add_value_line(status, "top_what", top->what_label ? top->what_label : LL_LABEL_WHAT,
		       top->what);
	add_value_line(status, "top_where", top->where_label ? top->where_label : LL_LABEL_WHERE,
		       top->where);
	if (!top->fourth_hidden) {
		add_value_line(status, "top_fourth",
			       top->fourth_label ? top->fourth_label : LL_LABEL_PENDING, top->fourth);
		if (restart) {
			obs_property_t *button = obs_properties_add_button2(
				status, "restart", obs_module_text("Restart"), restart, restart_priv);
			obs_property_set_long_description(button, obs_module_text("Restart.Hint"));
		}
	}
	if (top->versions[0])
		add_top_line(status, "versions", obs_module_text("Versions"), top->versions,
			     OBS_TEXT_INFO_NORMAL);
	if (top->versions_warning[0])
		add_top_line(status, "versions_differ", "", top->versions_warning,
			     OBS_TEXT_INFO_ERROR);
	return status;
}

/* What `details_modified` needs. Freed with the properties. */
struct details_watch {
	void (*opened)(void *priv);
	void *priv;
	/* Whether the box was ticked at the last look, so ticking it — and
	 * only that — calls `opened`. The callback also runs every time the
	 * panel is built, so a redraw of an open panel must not count. */
	bool *was_open;
};

/*
 * A checkable group hides nothing when unticked — Qt greys its content out.
 * Hiding the content is what makes it collapse.
 */
static bool details_modified(void *priv, obs_properties_t *props, obs_property_t *group,
			     obs_data_t *settings)
{
	UNUSED_PARAMETER(props);
	struct details_watch *watch = priv;
	const bool open = obs_data_get_bool(settings, LL_DETAILS_KEY);
	obs_properties_t *content = obs_property_group_content(group);
	for (obs_property_t *p = obs_properties_first(content); p; obs_property_next(&p))
		obs_property_set_visible(p, open);
	if (watch && watch->was_open) {
		if (open && !*watch->was_open && watch->opened)
			watch->opened(watch->priv);
		*watch->was_open = open;
	}
	return true;
}

static const char *kind_of(obs_property_t *p)
{
	switch (obs_property_get_type(p)) {
	case OBS_PROPERTY_BOOL:
		return "checkbox";
	case OBS_PROPERTY_LIST:
		return "list";
	case OBS_PROPERTY_BUTTON:
		return "button";
	case OBS_PROPERTY_GROUP:
		return "group";
	case OBS_PROPERTY_FLOAT:
		return "slider";
	case OBS_PROPERTY_TEXT:
		return obs_property_text_type(p) == OBS_TEXT_INFO ? "line" : "field";
	default:
		return "property";
	}
}

/* `text` on the dump's one line: its line breaks as " / ". */
static void cat_one_line(struct dstr *out, const char *text)
{
	for (const char *c = text; *c; c++) {
		if (*c == '\r')
			continue;
		if (*c == '\n')
			dstr_cat(out, " / ");
		else
			dstr_catf(out, "%c", *c);
	}
}

static void dump_into(struct dstr *out, obs_properties_t *props, int depth, bool shown)
{
	for (obs_property_t *p = obs_properties_first(props); p; obs_property_next(&p)) {
		const bool visible = shown && obs_property_visible(p);
		for (int i = 0; i < depth; i++)
			dstr_cat(out, "  ");
		const char *label = obs_property_description(p);
		dstr_catf(out, "%s ", kind_of(p));
		cat_one_line(out, label && label[0] ? label : "(no label)");
		const char *value = obs_property_long_description(p);
		if (obs_property_get_type(p) == OBS_PROPERTY_TEXT &&
		    obs_property_text_type(p) == OBS_TEXT_INFO && value && value[0]) {
			dstr_cat(out, ": ");
			cat_one_line(out, value);
		}
		if (!obs_property_enabled(p))
			dstr_cat(out, " (disabled)");
		if (!visible)
			dstr_cat(out, " (hidden)");
		dstr_cat(out, "\n");
		if (obs_property_get_type(p) == OBS_PROPERTY_GROUP)
			dump_into(out, obs_property_group_content(p), depth + 1, visible);
	}
}

char *lunalux_panel_dump(obs_properties_t *props, obs_data_t *settings)
{
	if (settings)
		obs_properties_apply_settings(props, settings);
	struct dstr out;
	dstr_init(&out);
	dump_into(&out, props, 0, true);
	return out.array;
}

void lunalux_panel_add_debug(obs_properties_t *props, obs_properties_t *content, bool *was_open,
			     void (*opened)(void *priv), obs_property_clicked_t report, void *priv)
{
	obs_property_t *save = obs_properties_add_button2(
		content, "save_report", obs_module_text("SaveReport"), report, priv);
	obs_property_set_long_description(save, obs_module_text("SaveReport.Hint"));
	obs_property_t *group = obs_properties_add_group(
		props, LL_DETAILS_KEY, obs_module_text("Debug"), OBS_GROUP_CHECKABLE, content);
	/* Kept with the properties, which outlive every call of the callback
	 * and free it with themselves. */
	struct details_watch *watch = bzalloc(sizeof(*watch));
	watch->opened = opened;
	watch->priv = priv;
	watch->was_open = was_open;
	obs_properties_set_param(content, watch, bfree);
	obs_property_set_modified_callback2(group, details_modified, watch);
}

