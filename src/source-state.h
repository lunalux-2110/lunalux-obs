/*
 * LunaLux OBS — the source's small decisions, apart from OBS.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 *
 * OBS-08. The rules the source lives by that are worth a test of their
 * own, kept here with no libobs in them so `ctest` can run them in
 * milliseconds. N-08 added the last: whether a source going away was
 * deleted, or is only being put away.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Where a source gets its stream. */
enum ll_source_mode {
	/* A controller routes one here — Bench's Connections page, or any
	 * NMOS controller. The default. */
	LL_MODE_NMOS,
	/* The operator pasted a stream description. The manual path:
	 * permanent and first-class, just not the first thing anyone sees. */
	LL_MODE_SDP,
};

#define LL_MODE_NMOS_VALUE "nmos"
#define LL_MODE_SDP_VALUE "sdp"

/*
 * Which mode a source is in, from what its settings hold.
 *
 * `saved_mode` is the mode the operator chose, or NULL if the settings have
 * never held one — every source made before OBS-08. Such a source with an
 * SDP pasted into it was being driven by that SDP, so it stays in SDP mode;
 * one with nothing pasted was waiting for a controller, which is NMOS mode.
 * An existing configuration is never changed underneath its operator.
 */
enum ll_source_mode ll_source_mode_of(const char *saved_mode, const char *sdp);

/*
 * When to look again at whether the machine's node has this source, and
 * whether what it says has changed.
 *
 * The node client retries by itself in the background; what the source
 * owes the operator is to *show* the change — log it once, and redraw a
 * properties panel that is open — rather than go on displaying what was
 * true when the panel opened. That is OBS-08 finding 2 as the operator saw
 * it. Looked at once a second from the tick, and only a change counts, so
 * a panel is redrawn on a transition and never under someone's cursor
 * otherwise.
 */
struct ll_presence_watch {
	bool known;
	bool attached;
	uint64_t note_hash;
	uint64_t next_look_ns;
};

#define LL_PRESENCE_LOOK_NS (1000000000ULL)

/* Whether it is time to look (at most once a second). Sets the next time. */
bool ll_presence_watch_due(struct ll_presence_watch *watch, uint64_t now_ns);

/*
 * Record what the node says now. True if it differs from what was last
 * recorded — including the first time, so the first state is logged.
 */
bool ll_presence_watch_changed(struct ll_presence_watch *watch, bool attached, const char *note);

/* The first line of `text`, into `out` (for a log line). */
void ll_first_line(const char *text, char *out, size_t len);

/*
 * N-08 — ADR 0022 addendum §3: a source going away is either **removed**
 * (the operator deleted it: a controller's route to it is forgotten) or
 * **leaving** (OBS is quitting, or closing a scene collection it may open
 * again: the route is kept, and the same source comes back routed).
 *
 * OBS cannot be asked which. Quitting and switching collections both call
 * `obs_source_remove` on every source (OBS 32, `ClearSceneData`), so a
 * source looks deleted either way. What tells them apart is what the
 * frontend said just before: `SCRIPTING_SHUTDOWN` then `EXIT` around a
 * quit, `SCENE_COLLECTION_CHANGING` then `SCENE_COLLECTION_CHANGED` around
 * a switch — and `ClearSceneData` waits for every source to be destroyed
 * before it returns, so every destroy lands inside its bracket.
 */
enum ll_scenes_event {
	/* OBS is quitting: `SCRIPTING_SHUTDOWN` or `EXIT`. For good — nothing
	 * after it is a deletion. */
	LL_SCENES_QUITTING,
	/* `SCENE_COLLECTION_CHANGING`: the open collection is about to be
	 * closed. */
	LL_SCENES_CLOSING,
	/* `SCENE_COLLECTION_CHANGED`: a collection is open again, and a
	 * source destroyed from here on was deleted by someone. */
	LL_SCENES_OPEN,
};

enum ll_departure {
	LL_DEPARTURE_REMOVED,
	LL_DEPARTURE_LEAVING,
};

struct ll_scenes {
	bool quitting;
	bool closing;
};

void ll_scenes_note(struct ll_scenes *scenes, enum ll_scenes_event event);

/* What a source destroyed now is doing. With no frontend at all (a bare
 * libobs host) nothing is ever noted, and every destroy is a removal —
 * the behaviour before N-08, and the safe way to be wrong. */
enum ll_departure ll_departure_of(const struct ll_scenes *scenes);

/*
 * OBS-09: whether a stream description carries an audio essence this
 * source could hear — a line `m=audio <port> …` with a port that is not 0
 * (RFC 4566's "this stream is off"). The engine is the authority on whether
 * that audio is *receivable*; this only decides whether to ask it, so a
 * video-only stream is never an error, just a video-only source.
 */
bool ll_sdp_has_audio(const char *sdp);

/*
 * When the first audio may go to OBS.
 *
 * OBS places an async source's audio by the timestamp of its *first* block
 * and snaps every later one within 70 ms of where it expected it (libobs
 * `TS_SMOOTHING_THRESHOLD`), so the first block is where lip-sync is set,
 * and a better figure a moment later does not move it. The source therefore
 * waits for the pairing's *measured* skew — Sender Reports, or a shared
 * `mediaclk`, both of which normally arrive within a second — and starts on
 * the description's declared figure only if that does not come in
 * LL_AUDIO_ALIGN_WAIT_NS. Audio pulled while waiting is dropped, not
 * queued: the wait is at most two seconds at the start of a stream.
 */
#define LL_AUDIO_ALIGN_WAIT_NS (2000000000ULL)
bool ll_audio_may_start(bool measured, uint64_t waited_ns);

/*
 * N-10: one description the audio can be lined up from, out of the two a
 * controller routes separately.
 *
 * A converter publishes its picture and its sound as two NMOS senders with
 * a transport file each, and the source registers two receivers to take
 * them. But the engine lines the sound up with the picture from *one*
 * description that carries both — it needs both sections' `mediaclk` and
 * RTP clocks to pair them — and an audio-only file gives it nothing to
 * pair against. This is `scripts/sdp_combine.py` in C: the video's session
 * lines and its `m=video` section, then the audio's `m=audio` section.
 *
 * The audio's session-level `c=`, `a=ts-refclk`, `a=mediaclk` and
 * `a=source-filter` lines move into its section when the section has none
 * of its own, because once the two are joined the session level belongs to
 * the video. Nothing else is rewritten. Any `m=audio` in the video's file
 * is dropped: the route to the sound receiver is the operator's statement
 * of which sound this is.
 *
 * Returns text the caller frees with `free`, or NULL when the video has no
 * `m=video` section or the audio no `m=audio` one.
 */
char *ll_sdp_combine(const char *video, const char *audio);
