/*
 * LunaLux OBS — this OBS's run log, following the machine's switch.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * TOOL-08. Bench's Timing page draws where each frame's time goes from the
 * `stages` records in run logs, and OBS could only give it a budget at the
 * end of a run. Now OBS writes a run log of its own — the engine's, opened
 * through `lunalux_log_open` as `<results>/logs/obs/obs-<stamp>.jsonl` —
 * with one `stages` record a second for every source and for the output
 * (`latency-trace.h`), beside the wall's on one time axis.
 *
 * **It follows the machine's logging switch** (`bench.logging`, in LunaLux
 * Settings): a thread of its own asks every two seconds and opens or closes
 * the log to match, so switching logging on reaches a running OBS without a
 * restart, and off means off. `LUNALUX_OBS_LOG=1` (or `0`) overrides the
 * switch for a run, which is how an acceptance script logs without touching
 * the machine's settings.
 */

#pragma once

/* Start following the switch. Once, at module load, after the engine. */
void ll_runlog_start(void);

/* Stop, and finish the file if one is open. Once, at module unload. */
void ll_runlog_stop(void);
