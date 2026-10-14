/*
 * LunaLux OBS — tests for carriage.c (OBS-13).
 * Copyright (C) 2026 the LunaLux 2110 project. GPLv2-or-later; see LICENSE.
 */

#include "carriage.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                             \
	do {                                                                    \
		if (!(cond)) {                                                  \
			fprintf(stderr, "%s:%d: FAIL: %s\n", __FILE__, __LINE__, #cond); \
			failures++;                                             \
		}                                                               \
	} while (0)

/* The 2026-09-26 bench's output: uncompressed, stereo, to the default
 * multicast group on the media NIC. */
static struct ll_carriage uncompressed(void)
{
	struct ll_carriage c;
	memset(&c, 0, sizeof(c));
	c.bpp = 4.0;
	snprintf(c.destination, sizeof(c.destination), "239.21.10.9:5004");
	snprintf(c.interface, sizeof(c.interface), "en7");
	c.video = true;
	c.audio = true;
	snprintf(c.audio_destination, sizeof(c.audio_destination), "239.21.10.9:5006");
	c.mix = 2;
	snprintf(c.shape, sizeof(c.shape), "2110");
	return c;
}

/*
 * A stand-in for the node: what the output last registered, as the media
 * type a controller routes by. The output's own rule, `advertise`, calls
 * `ll_carriage_advertised` with the running carriage (NULL when stopped)
 * and the settings; this does the same and records the answer.
 */
struct node {
	char media_type[80];
	int registrations;
};

static void advertise(struct node *node, const struct ll_carriage *running,
		      const struct ll_carriage *wanted)
{
	const struct ll_carriage *c = ll_carriage_advertised(running, wanted);
	snprintf(node->media_type, sizeof(node->media_type), "video/%s",
		 c->codec[0] ? c->codec : "raw");
	node->registrations++;
}

/* The bench's repro, and the brief's unit test: change the codec while
 * sending, and the node still advertises what the wire carries until the
 * transmission restarts. */
static void codec_change_while_sending(void)
{
	struct node node = {0};
	struct ll_carriage settings = uncompressed();

	/* Stopped: the node advertises what a start would send. */
	advertise(&node, NULL, &settings);
	CHECK(strcmp(node.media_type, "video/raw") == 0);

	/* Started: the running carriage is a copy of the settings. */
	struct ll_carriage running = settings;
	advertise(&node, &running, &settings);
	CHECK(strcmp(node.media_type, "video/raw") == 0);

	/* The operator chooses PyroWave. The settings change; the wire does
	 * not, and neither does the node. */
	snprintf(settings.codec, sizeof(settings.codec), "pyrowave");
	advertise(&node, &running, &settings);
	CHECK(strcmp(node.media_type, "video/raw") == 0);

	/* ...and the change says it restarts the stream. */
	const unsigned diff = ll_carriage_diff(&running, &settings);
	CHECK(diff == LL_FIELD_PICTURE);
	CHECK(ll_carriage_needs_restart(diff));

	/* Stop: between the two halves of the restart the node advertises
	 * what the next start will send. */
	advertise(&node, NULL, &settings);
	CHECK(strcmp(node.media_type, "video/pyrowave") == 0);

	/* Start: the wire carries PyroWave and the node says so. */
	running = settings;
	advertise(&node, &running, &settings);
	CHECK(strcmp(node.media_type, "video/pyrowave") == 0);
	CHECK(ll_carriage_diff(&running, &settings) == 0);
}

/* A typed field waits for the next start, and says so. */
static void next_start_fields(void)
{
	struct ll_carriage running = uncompressed();
	struct ll_carriage settings = running;
	snprintf(settings.destination, sizeof(settings.destination), "239.21.10.20:5004");
	snprintf(settings.audio_destination, sizeof(settings.audio_destination),
		 "239.21.10.20:5006");

	const unsigned diff = ll_carriage_diff(&running, &settings);
	CHECK(diff == (LL_FIELD_DESTINATION | LL_FIELD_AUDIO_DESTINATION));
	CHECK(!ll_carriage_needs_restart(diff));
	CHECK(ll_carriage_advertised(&running, &settings) == &running);

	char line[256];
	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(strcmp(line, "Pending — restart the output to send destination "
			   "239.21.10.20:5004 and audio destination 239.21.10.20:5006.") == 0);

	char names[128];
	ll_fields_named(diff, LL_EFFECT_NEXT_START, names, sizeof(names));
	CHECK(strcmp(names, "Destination and Audio destination") == 0);
	ll_fields_named(diff, LL_EFFECT_RESTARTS, names, sizeof(names));
	CHECK(names[0] == '\0');
}

/* Every field has one effect, and the split is the one the brief asks for:
 * the Picture restarts the stream like Audio does. */
static void effects(void)
{
	CHECK(ll_field_effect(LL_FIELD_PICTURE) == LL_EFFECT_RESTARTS);
	/* OBS-17: a per-essence enable restarts, as Audio on/off always has. */
	CHECK(ll_field_effect(LL_FIELD_VIDEO) == LL_EFFECT_RESTARTS);
	CHECK(ll_field_effect(LL_FIELD_AUDIO) == LL_EFFECT_RESTARTS);
	CHECK(ll_field_effect(LL_FIELD_CHANNELS) == LL_EFFECT_RESTARTS);
	CHECK(ll_field_effect(LL_FIELD_SHAPE) == LL_EFFECT_RESTARTS);
	CHECK(ll_field_effect(LL_FIELD_DESTINATION) == LL_EFFECT_NEXT_START);
	CHECK(ll_field_effect(LL_FIELD_INTERFACE) == LL_EFFECT_NEXT_START);
	CHECK(ll_field_effect(LL_FIELD_AUDIO_DESTINATION) == LL_EFFECT_NEXT_START);
	CHECK(ll_field_effect(LL_FIELD_BPP) == LL_EFFECT_NEXT_START);
}

/* Differences that mean nothing on the wire are not differences. */
static void meaningless_differences(void)
{
	struct ll_carriage running = uncompressed();
	struct ll_carriage settings = running;

	/* A rate for a codec nobody is using. */
	settings.bpp = 2.0;
	CHECK(ll_carriage_diff(&running, &settings) == 0);

	/* But a rate for the codec the next start will use is. */
	snprintf(settings.codec, sizeof(settings.codec), "pyrowave");
	CHECK(ll_carriage_diff(&running, &settings) == (LL_FIELD_PICTURE | LL_FIELD_BPP));

	/* The shape of sound nobody is sending, on either side. */
	struct ll_carriage silent = uncompressed();
	silent.audio = false;
	struct ll_carriage silent_settings = silent;
	silent_settings.mix = 8;
	snprintf(silent_settings.shape, sizeof(silent_settings.shape), "sdi-embed");
	CHECK(ll_carriage_diff(&silent, &silent_settings) == 0);

	/* Audio switched on says everything; its shape is not named too. */
	silent_settings.audio = true;
	CHECK(ll_carriage_diff(&silent, &silent_settings) == LL_FIELD_AUDIO);

	/* OBS-20: the take restarts a picture, and is nothing without one. */
	struct ll_carriage live = uncompressed();
	snprintf(live.take, sizeof(live.take), "live");
	struct ll_carriage smooth = live;
	snprintf(smooth.take, sizeof(smooth.take), "queued");
	CHECK(ll_carriage_diff(&live, &smooth) == LL_FIELD_TAKE);
	CHECK(ll_carriage_needs_restart(LL_FIELD_TAKE));
	char named[128];
	ll_pending_line(&live, &smooth, named, sizeof(named));
	CHECK(strstr(named, "the smoothest take") != NULL);
	live.video = smooth.video = false;
	CHECK(ll_carriage_diff(&live, &smooth) == 0);

	/* LAT-02: the margin is the sound's alone — a restart when sound is
	 * carried, nothing when it is not (it sized the picture's queue too,
	 * until the picture's queue became one frame at every margin). */
	struct ll_carriage marginal = uncompressed();
	snprintf(marginal.margin, sizeof(marginal.margin), "normal");
	struct ll_carriage marginal_settings = marginal;
	snprintf(marginal_settings.margin, sizeof(marginal_settings.margin), "high");
	CHECK(ll_carriage_diff(&marginal, &marginal_settings) == LL_FIELD_MARGIN);
	marginal.audio = marginal_settings.audio = false;
	CHECK(ll_carriage_diff(&marginal, &marginal_settings) == 0);

	/* OBS-17: the picture of a transmission sending none — codec, rate
	 * and destination — on either side. */
	struct ll_carriage sound_only = uncompressed();
	sound_only.video = false;
	struct ll_carriage sound_only_settings = sound_only;
	snprintf(sound_only_settings.codec, sizeof(sound_only_settings.codec), "pyrowave");
	sound_only_settings.bpp = 2.0;
	snprintf(sound_only_settings.destination, sizeof(sound_only_settings.destination),
		 "239.21.10.77:5004");
	CHECK(ll_carriage_diff(&sound_only, &sound_only_settings) == 0);

	/* Video switched back on says everything, and restarts. */
	sound_only_settings.video = true;
	CHECK(ll_carriage_diff(&sound_only, &sound_only_settings) == LL_FIELD_VIDEO);
	CHECK(ll_carriage_needs_restart(LL_FIELD_VIDEO));
}

/* OBS-17: Send video off, while sending, is a restart and says so. */
static void video_off_while_sending(void)
{
	struct ll_carriage running = uncompressed();
	struct ll_carriage settings = running;
	settings.video = false;
	const unsigned diff = ll_carriage_diff(&running, &settings);
	CHECK(diff == LL_FIELD_VIDEO);
	CHECK(ll_carriage_needs_restart(diff));
	char names[64];
	ll_fields_named(diff, LL_EFFECT_RESTARTS, names, sizeof(names));
	CHECK(strcmp(names, "Video") == 0);
	char line[256];
	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(strcmp(line, "Pending — restart the output to send video off.") == 0);
}

/* OBS-18: large packets are a new stream, so changing them while sending
 * restarts; they mean nothing to a transmission with no picture. */
static void large_packets_restart_the_stream(void)
{
	struct ll_carriage running = uncompressed();
	struct ll_carriage settings = running;
	settings.large_packets = true;
	const unsigned diff = ll_carriage_diff(&running, &settings);
	CHECK(diff == LL_FIELD_LARGE_PACKETS);
	CHECK(ll_field_effect(LL_FIELD_LARGE_PACKETS) == LL_EFFECT_RESTARTS);
	CHECK(ll_carriage_needs_restart(diff));
	char line[256];
	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(strcmp(line, "Pending — restart the output to send large packets on.") == 0);

	running.video = false;
	settings.video = false;
	CHECK(ll_carriage_diff(&running, &settings) == 0);
}

/* The pending line names each field with what it will be. */
static void pending_words(void)
{
	struct ll_carriage running = uncompressed();
	struct ll_carriage settings = running;
	char line[512];

	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(line[0] == '\0');

	/* A restart that did not happen leaves the picture pending. */
	snprintf(settings.codec, sizeof(settings.codec), "pyrowave");
	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(strcmp(line, "Pending — restart the output to send picture pyrowave.") == 0);

	settings = running;
	settings.interface[0] = '\0';
	snprintf(settings.shape, sizeof(settings.shape), "sdi-embed-every-pair");
	settings.mix = 6;
	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(strcmp(line, "Pending — restart the output to send interface chosen by the "
			   "system, 6 audio channels and SDI embed, every pair audio shape.") == 0);

	/* Too small: cut, never overrun. */
	char tight[16];
	ll_pending_line(&running, &settings, tight, sizeof(tight));
	CHECK(strlen(tight) == sizeof(tight) - 1);

	char names[128];
	ll_fields_named(LL_FIELD_PICTURE | LL_FIELD_AUDIO | LL_FIELD_SHAPE, LL_EFFECT_RESTARTS,
			names, sizeof(names));
	CHECK(strcmp(names, "Picture, Audio and Audio shape") == 0);
}

/* OBS-22: the PyroWave twin is a second sender, started and stopped on its
 * own — switching it is no restart of the picture's stream; its rate waits
 * for the next start, and means nothing while it is off. */
static void the_twin_is_live_and_its_rate_waits(void)
{
	struct ll_carriage running = uncompressed();
	struct ll_carriage settings = running;
	settings.twin = true;
	settings.twin_bpp = 1.0;
	unsigned diff = ll_carriage_diff(&running, &settings);
	CHECK(diff == LL_FIELD_TWIN);
	CHECK(ll_field_effect(LL_FIELD_TWIN) == LL_EFFECT_LIVE);
	CHECK(!ll_carriage_needs_restart(diff));
	/* A twin that would not start is said, as anything left undone is. */
	char line[256];
	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(strcmp(line, "Pending — restart the output to send the PyroWave twin on.") == 0);

	running.twin = true;
	running.twin_bpp = 4.0;
	diff = ll_carriage_diff(&running, &settings);
	CHECK(diff == LL_FIELD_TWIN_BPP);
	CHECK(ll_field_effect(LL_FIELD_TWIN_BPP) == LL_EFFECT_NEXT_START);
	CHECK(!ll_carriage_needs_restart(diff));
	ll_pending_line(&running, &settings, line, sizeof(line));
	CHECK(strcmp(line, "Pending — restart the output to send the PyroWave twin at 1.0 bits "
			   "per pixel.") == 0);

	running.twin = false;
	settings.twin = false;
	CHECK(ll_carriage_diff(&running, &settings) == 0);
}

int main(void)
{
	codec_change_while_sending();
	next_start_fields();
	effects();
	meaningless_differences();
	video_off_while_sending();
	large_packets_restart_the_stream();
	pending_words();
	the_twin_is_live_and_its_rate_waits();
	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	printf("carriage: all passed\n");
	return 0;
}
