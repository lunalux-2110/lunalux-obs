/*
 * LunaLux OBS — this OBS's run log, following the machine's switch.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * See runlog.h.
 */

#include "runlog.h"

#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>

#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "lunalux.h"

#define LOG_ENV "LUNALUX_OBS_LOG"
/* How often the switch is asked: a settings file read, off every media
 * thread. */
#define FOLLOW_MS 2000
/* How often the thread looks up to see whether it should stop. */
#define STEP_MS 100

static pthread_t thread;
static bool started;
static volatile bool stopping;
static bool open_now;

/* `LUNALUX_OBS_LOG` wins when it says 1 or 0; anything else in it is
 * ignored and the machine's switch decides. */
static bool wanted_given(const char *env, bool machine)
{
	if (env && strcmp(env, "1") == 0)
		return true;
	if (env && strcmp(env, "0") == 0)
		return false;
	return machine;
}

static void follow(void)
{
	const bool wanted = wanted_given(getenv(LOG_ENV), lunalux_log_wanted() != 0);
	if (wanted == open_now)
		return;
	if (!wanted) {
		lunalux_log_close();
		open_now = false;
		blog(LOG_INFO, "[lunalux] run log: closed (logging is off)");
		return;
	}
	char path[1024];
	if (lunalux_log_open("obs", path, sizeof(path)) == LL_OK) {
		open_now = true;
		blog(LOG_INFO, "[lunalux] run log: writing this OBS's stages to %s", path);
	} else {
		/* Said once, then asked again next time round: a results folder
		 * that comes back is followed. */
		blog(LOG_WARNING, "[lunalux] run log: not logging — %s", lunalux_last_error());
	}
}

static void *run(void *data)
{
	(void)data;
	os_set_thread_name("lunalux: run log");
	uint32_t waited = FOLLOW_MS;
	while (!stopping) {
		if (waited >= FOLLOW_MS) {
			follow();
			waited = 0;
		}
		os_sleep_ms(STEP_MS);
		waited += STEP_MS;
	}
	return NULL;
}

void ll_runlog_start(void)
{
	if (started)
		return;
	stopping = false;
	started = pthread_create(&thread, NULL, run, NULL) == 0;
	if (!started)
		blog(LOG_WARNING, "[lunalux] run log: no thread to follow the logging switch");
}

void ll_runlog_stop(void)
{
	if (started) {
		stopping = true;
		pthread_join(thread, NULL);
		started = false;
	}
	if (open_now) {
		lunalux_log_close();
		open_now = false;
	}
}
