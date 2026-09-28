/*
 * LunaLux OBS — tests for report.c (OBS-14).
 * Copyright (C) 2026 the LunaLux 2110 project. GPLv2-or-later; see LICENSE.
 */

#include "report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                             \
	do {                                                                    \
		if (!(cond)) {                                                  \
			fprintf(stderr, "%s:%d: FAIL: %s\n", __FILE__, __LINE__, #cond); \
			failures++;                                             \
		}                                                               \
	} while (0)

/* Whether `text` has `line` as a whole line. */
static bool has_line(const char *text, const char *line)
{
	const size_t n = strlen(line);
	for (const char *p = text; (p = strstr(p, line)) != NULL; p++)
		if ((p == text || p[-1] == '\n') && (p[n] == '\n' || p[n] == '\0'))
			return true;
	return false;
}

/* The Status group comes first, each line labelled, then the details. */
static void test_panel_text(void)
{
	struct ll_panel_top top = {.ok = true};
	snprintf(top.state, sizeof(top.state), "Sending since 14:32:05.");
	snprintf(top.what, sizeof(top.what), "1920×1080 @ 60 · uncompressed");
	snprintf(top.where, sizeof(top.where), "en5 · \"OBS\" on NMOS");
	snprintf(top.fourth, sizeof(top.fourth), "nothing.");
	char text[2048];
	ll_panel_text(&top, "Frames sent 10.", text, sizeof(text));
	CHECK(strncmp(text, "Output status — Sending since 14:32:05.\n", 40) == 0);
	CHECK(has_line(text, "Output format — 1920×1080 @ 60 · uncompressed"));
	CHECK(has_line(text, "Output interface — en5 · \"OBS\" on NMOS"));
	/* No fourth label means Pending: the output's. Said in the text even
	 * when the panel leaves it out. */
	top.fourth_hidden = true;
	ll_panel_text(&top, "Frames sent 10.", text, sizeof(text));
	CHECK(has_line(text, "Pending — nothing."));
	CHECK(strstr(text, "nothing.\n\nFrames sent 10.") != NULL);
	CHECK(strstr(text, "Note —") == NULL && strstr(text, "Versions —") == NULL);

	/* OBS-17: the restart note under the status, and the versions last. */
	snprintf(top.note, sizeof(top.note), "Restarted for the Picture change.");
	snprintf(top.versions, sizeof(top.versions), "Plugin a · built with LunaLux b · LunaLux here c");
	snprintf(top.versions_warning, sizeof(top.versions_warning), "Reinstall.");
	ll_panel_text(&top, NULL, text, sizeof(text));
	CHECK(strstr(text, "Output status — Sending since 14:32:05.\n"
			   "Note — Restarted for the Picture change.\n"
			   "Output format — ") == text);
	CHECK(has_line(text, "Versions — Plugin a · built with LunaLux b · LunaLux here c"));
	CHECK(has_line(text, "Reinstall."));
	CHECK(text[strlen(text) - 1] == '.');

	/* The source's own labels. */
	struct ll_panel_top source = {.state_label = LL_LABEL_SOURCE_STATE,
				      .what_label = LL_LABEL_SOURCE_WHAT,
				      .where_label = LL_LABEL_SOURCE_WHERE,
				      .fourth_label = LL_LABEL_SOUND};
	snprintf(source.fourth, sizeof(source.fourth), "nothing.");
	ll_panel_text(&source, NULL, text, sizeof(text));
	CHECK(strncmp(text, "Source status — ", 18) == 0);
	CHECK(has_line(text, "Sound — nothing."));
}

/* R-40: the bench-day fallback, as the Status line says it. */
static void test_fallback_state(void)
{
	char out[768];
	ll_fallback_state("Receiving since 14:32:05.", 1830000, 9570000,
			  "BPF unavailable: all 4 group-accessible BPF devices are in use, and "
			  "/dev/bpf4 is not group-accessible. Run once: sudo bash '/Applications/"
			  "LunaLux Bench.app/x. y/setup-macos-bpf-capture.sh' (it provisions 32 "
			  "group-accessible devices). Receiving on the UDP socket path instead.",
			  out, sizeof(out));
	CHECK(strcmp(out, "Receiving since 14:32:05. 84% of packets lost.\n"
			  "BPF unavailable: all 4 group-accessible BPF devices are in use, and "
			  "/dev/bpf4 is not group-accessible.\n"
			  "Run once: sudo bash '/Applications/LunaLux Bench.app/x. "
			  "y/setup-macos-bpf-capture.sh' (it provisions 32 group-accessible "
			  "devices).\n"
			  "Receiving on the UDP socket path instead.") == 0);

	/* Before the first packet there is no figure to give. */
	ll_fallback_state("Waiting for the first frame.", 0, 0, "BPF unavailable: x.", out,
			  sizeof(out));
	CHECK(strcmp(out, "Waiting for the first frame.\nBPF unavailable: x.") == 0);

	/* A little loss is not rounded away to "0%". */
	ll_fallback_state("S.", 100000, 1, "R.", out, sizeof(out));
	CHECK(strcmp(out, "S. Under 1% of packets lost.\nR.") == 0);

	/* Too small a buffer is cut, and still terminated. */
	char tiny[12];
	ll_fallback_state("Receiving since 14:32:05.", 1, 1, "R. S.", tiny, sizeof(tiny));
	CHECK(strlen(tiny) == sizeof(tiny) - 1);
}

static void test_rate_text(void)
{
	char rate[16];
	ll_rate_text(60, 1, rate, sizeof(rate));
	CHECK(strcmp(rate, "60") == 0);
	ll_rate_text(60000, 1001, rate, sizeof(rate));
	CHECK(strcmp(rate, "59.94") == 0);
	ll_rate_text(30000, 1001, rate, sizeof(rate));
	CHECK(strcmp(rate, "29.97") == 0);
	ll_rate_text(50, 2, rate, sizeof(rate));
	CHECK(strcmp(rate, "25") == 0);
	ll_rate_text(60, 0, rate, sizeof(rate));
	CHECK(strcmp(rate, "?") == 0);
}

static void test_one_line(void)
{
	char out[64];
	ll_one_line("Stopped.\nLower the rate,\n\nor choose Uncompressed.\n", out, sizeof(out));
	CHECK(strcmp(out, "Stopped. Lower the rate, or choose Uncompressed.") == 0);
	ll_one_line("\nleading", out, sizeof(out));
	CHECK(strcmp(out, "leading") == 0);
	ll_one_line("cut here", out, 4);
	CHECK(strcmp(out, "cut") == 0);
	ll_one_line(NULL, out, sizeof(out));
	CHECK(out[0] == '\0');
}

static void test_brief(void)
{
	char out[256];
	ll_brief("Waiting for a stream.\nRoute one here from Bench's Connections page,\n"
		 "or from any NMOS controller.",
		 160, out, sizeof(out));
	CHECK(strcmp(out, "Waiting for a stream. Route one here from Bench's Connections page, "
			  "or from any NMOS controller.") == 0);
	/* Too long for one line: the first line, and where the rest is. */
	ll_brief("Stopped: pyrowave cannot keep up with this canvas.\n"
		 "Each frame took 20.1 ms to encode (2.0 ms of it unpacking),\n"
		 "and a frame at 60/1 fps has 16.7 ms.\n"
		 "It was over for 3 seconds running, so frames were being skipped.",
		 160, out, sizeof(out));
	CHECK(strcmp(out, "Stopped: pyrowave cannot keep up with this canvas. See Details.") == 0);
	ll_brief(NULL, 160, out, sizeof(out));
	CHECK(out[0] == '\0');
}

/* The engine's own sentences (lunalux-node-service's client.rs). */
static void test_presence_brief(void)
{
	char out[256];
	ll_presence_brief("NMOS: registered with this machine's node.\nIt is advertised as x.", true,
			  out, sizeof(out));
	CHECK(strcmp(out, "on NMOS") == 0);
	ll_presence_brief("NMOS: not available.\nLunaLux Bench is not running.\nIt hosts this "
			  "machine's node.\nThis keeps trying, and joins by itself.",
			  false, out, sizeof(out));
	CHECK(strcmp(out, "not on NMOS (LunaLux Bench is not running)") == 0);
	ll_presence_brief(NULL, false, out, sizeof(out));
	CHECK(strcmp(out, "not on NMOS") == 0);
	/* No client, whatever `attached` says. */
	ll_presence_brief(NULL, true, out, sizeof(out));
	CHECK(strcmp(out, "not on NMOS") == 0);
}

/* The shapes the output sends and a converter publishes. */
static void test_sdp_destination(void)
{
	static const char both[] = "v=0\r\n"
				   "o=- 1 1 IN IP4 10.0.0.100\r\n"
				   "s=OBS\r\n"
				   "t=0 0\r\n"
				   "m=video 5004 RTP/AVP 96\r\n"
				   "c=IN IP4 239.21.10.9/64\r\n"
				   "a=rtpmap:96 raw/90000\r\n"
				   "m=audio 5006 RTP/AVP 97\r\n"
				   "c=IN IP4 239.21.10.10/64\r\n"
				   "a=rtpmap:97 L24/48000/2\r\n";
	char where[64];
	CHECK(ll_sdp_destination(both, "video", where, sizeof(where)));
	CHECK(strcmp(where, "239.21.10.9:5004") == 0);
	CHECK(ll_sdp_destination(both, "audio", where, sizeof(where)));
	CHECK(strcmp(where, "239.21.10.10:5006") == 0);

	/* A session-level address, Unix line ends, no TTL. */
	static const char session[] = "v=0\ns=x\nc=IN IP4 127.0.0.1\nt=0 0\n"
				      "m=video 44000 RTP/AVP 96\na=rtpmap:96 raw/90000\n";
	CHECK(ll_sdp_destination(session, "video", where, sizeof(where)));
	CHECK(strcmp(where, "127.0.0.1:44000") == 0);
	CHECK(!ll_sdp_destination(session, "audio", where, sizeof(where)));
	/* "video" is not "videox". */
	CHECK(!ll_sdp_destination("m=videox 5 RTP/AVP 96\nc=IN IP4 1.2.3.4\n", "video", where,
				  sizeof(where)));
	CHECK(!ll_sdp_destination(NULL, "video", where, sizeof(where)));
	CHECK(!ll_sdp_destination("m=video 5004 RTP/AVP 96\n", "video", where, sizeof(where)));
}

/* OBS-12: three lines; "not attached"; an old Bench; a mismatch said once. */
static void test_versions(void)
{
	char out[512], warning[256];

	/* OBS-17: one line for the Status group, in ADR 0033's words. */
	CHECK(!ll_versions_line("v0.3.1-10-g1a2b3c4", "v0.3.1-29-gd221be5", true,
				"v0.3.1-29-gd221be5", 7811, out, sizeof(out), warning,
				sizeof(warning)));
	CHECK(strcmp(out, "Plugin v0.3.1-10-g1a2b3c4 · built with LunaLux v0.3.1-29-gd221be5 · "
			  "LunaLux here v0.3.1-29-gd221be5") == 0);
	CHECK(warning[0] == '\0');

	/* Built before what is running: the bench day's -84 against -88. */
	CHECK(ll_versions_line("p", "v0.3.1-84-gaaaaaaa", true, "v0.3.1-88-gbbbbbbb", 7811, out,
			       sizeof(out), warning, sizeof(warning)));
	CHECK(strcmp(warning, "This plugin was built with an older LunaLux than the one running — "
			      "reinstall the plugin.") == 0);
	/* After it: the other thing to update. */
	CHECK(ll_versions_line("p", "v0.3.2", true, "v0.3.1-88-gbbbbbbb", 7811, out, sizeof(out),
			       warning, sizeof(warning)));
	CHECK(strstr(warning, "newer LunaLux") && strstr(warning, "update LunaLux on this machine"));
	/* Not versions a person could order: only different. */
	CHECK(ll_versions_line("p", "dev", true, "v0.3.1", 7811, out, sizeof(out), warning,
			       sizeof(warning)));
	CHECK(strstr(warning, "different LunaLux") != NULL);

	CHECK(!ll_versions_line("p", "e", false, NULL, 7811, out, sizeof(out), warning,
				sizeof(warning)));
	CHECK(strstr(out, "LunaLux here: not running (looked at localhost:7811)") != NULL);
	CHECK(!ll_versions_line("p", "e", true, NULL, 7811, out, sizeof(out), warning,
				sizeof(warning)));
	CHECK(strstr(out, "too old to say its version") != NULL);
	/* A version heard before the attachment went is not a mismatch now. */
	CHECK(!ll_versions_line("p", "e", false, "x", 7811, out, sizeof(out), warning,
				sizeof(warning)));

	/* The report's block, one per line, with the same warning. */
	CHECK(!ll_versions_text("v0.3.1-10-g1a2b3c4", "v0.3.1-29-gd221be5", true,
				"v0.3.1-29-gd221be5", 7811, out, sizeof(out)));
	CHECK(strcmp(out, "Plugin v0.3.1-10-g1a2b3c4\n"
			  "Built with LunaLux v0.3.1-29-gd221be5\n"
			  "LunaLux on this machine v0.3.1-29-gd221be5 at localhost:7811") == 0);
	CHECK(!ll_versions_text("p", "e", false, NULL, 7811, out, sizeof(out)));
	CHECK(has_line(out, "LunaLux on this machine not running (looked at localhost:7811)"));
	CHECK(ll_versions_text("p", "v0.3.0-144-gd6fddb4", true, "v0.3.1-29-gd221be5", 7811, out,
			       sizeof(out)));
	CHECK(has_line(out, "This plugin was built with an older LunaLux than the one running — "
			    "reinstall the plugin."));
	CHECK(!ll_versions_text(NULL, NULL, false, NULL, 7811, out, sizeof(out)));
	CHECK(strncmp(out, "Plugin ?\nBuilt with LunaLux ?\n", 30) == 0);
}

static void test_report(void)
{
	struct ll_report report = {
		.title = "LunaLux 2110 Output",
		.when = "2026-09-26 14:32:05",
		.versions = "Plugin 0.3.1",
		.panel = "Output status — Sending since 14:32:05.\nOutput format — x\nOutput interface — y\nPending — nothing.",
		.sdp = "v=0\r\nm=video 5004 RTP/AVP 96\r\n",
		.log = NULL,
	};
	char *text = ll_report_compose(&report);
	CHECK(text != NULL);
	if (!text)
		return;
	CHECK(strncmp(text, "LunaLux report — LunaLux 2110 Output\n", 38) == 0);
	CHECK(has_line(text, "== Versions =="));
	CHECK(has_line(text, "Output status — Sending since 14:32:05."));
	CHECK(has_line(text, "Pending — nothing."));
	CHECK(strstr(text, "m=video 5004 RTP/AVP 96") != NULL);
	CHECK(has_line(text, "(nothing logged yet)"));
	/* The sections come in the order a reader wants them. */
	CHECK(strstr(text, "== Versions ==") < strstr(text, "== Panel ==") &&
	      strstr(text, "== Panel ==") < strstr(text, "== Stream description ==") &&
	      strstr(text, "== Stream description ==") < strstr(text, "== Plugin log, last lines =="));
	free(text);
}

/* The last LL_LOG_LINES lines, oldest first; a long one is cut and says so. */
static void test_log_ring(void)
{
	ll_log_clear();
	static char out[LL_LOG_LINES * LL_LOG_LINE_BYTES + 1];
	CHECK(ll_log_lines(out, sizeof(out)) == 0 && out[0] == '\0');

	char line[64];
	for (int i = 1; i <= LL_LOG_LINES + 50; i++) {
		snprintf(line, sizeof(line), "[lunalux] line %d", i);
		ll_log_keep(line);
	}
	CHECK(ll_log_lines(out, sizeof(out)) == LL_LOG_LINES);
	CHECK(strncmp(out, "[lunalux] line 51\n", 18) == 0);
	CHECK(has_line(out, "[lunalux] line 250"));
	CHECK(!has_line(out, "[lunalux] line 50"));

	/* Too small for all of them: the newest are the ones kept. */
	char small[64];
	const size_t kept = ll_log_lines(small, sizeof(small));
	CHECK(kept >= 1 && kept < 4);
	CHECK(has_line(small, "[lunalux] line 250"));
	CHECK(!has_line(small, "[lunalux] line 51"));

	static char longest[LL_LOG_LINE_BYTES * 2];
	memset(longest, 'x', sizeof(longest) - 1);
	longest[sizeof(longest) - 1] = '\0';
	ll_log_keep(longest);
	ll_log_lines(out, sizeof(out));
	const char *last = strrchr(out, '\n');
	CHECK(last != NULL);
	/* The last line ends with the cut mark and fits its slot. */
	CHECK(strstr(out, "x …\n") != NULL);
	ll_log_clear();
	CHECK(ll_log_lines(out, sizeof(out)) == 0);
}

int main(void)
{
	test_panel_text();
	test_fallback_state();
	test_rate_text();
	test_one_line();
	test_brief();
	test_presence_brief();
	test_sdp_destination();
	test_versions();
	test_report();
	test_log_ring();
	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	printf("report: all tests passed\n");
	return 0;
}
