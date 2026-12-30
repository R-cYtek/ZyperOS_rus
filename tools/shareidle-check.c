/* SPDX-License-Identifier: GPL-3.0-only */
/* When a share left alone ends (src/shareidle.h), on a computer, with Auto
 * Off's own clock (src/idle.c) under it as in the launcher and portkeys. Time
 * is a number this file chooses; the programs' states are scratch files,
 * never the real ones, and nothing is ever signalled. */
#include "../src/idle.h"
#include "../src/shareidle.h"

#include <stdio.h>
#include <stdlib.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define MINUTE 60000u
#define STEP   500u          /* a look every half second, inside IDLE_GAP_MS */

typedef struct {
	idle_clock clock;
	screenshare_alone alone;
	unsigned now;
	int said, ended;
	unsigned said_at, ended_at;
} handheld;

/* The handheld looked at for `ms`, as every loop does it: the clock, what
 * plays, the rule */
static void run(handheld *h, unsigned ms, bool on, bool plays, bool charging)
{
	unsigned k;

	for (k = 0; k < ms; k += STEP) {
		h->now += STEP;
		idle_check(&h->clock, h->now, false, charging);
		if (plays) idle_use(&h->clock, h->now);
		switch (screenshare_alone_step(&h->alone, on && !h->ended, plays, idle_unused_ms(&h->clock, h->now), h->now)) {
		case SCREENSHARE_ALONE_SAY: h->said++; h->said_at = h->now; break;
		case SCREENSHARE_ALONE_END: h->ended++; h->ended_at = h->now; break;
		case SCREENSHARE_ALONE_NOTHING: break;
		}
	}
}

static void button(handheld *h)
{
	h->now += STEP;
	idle_check(&h->clock, h->now, true, false);
}

static handheld fresh(int auto_off, unsigned at)
{
	handheld h = { .clock = { .seconds = auto_off }, .now = at };

	button(&h);
	return h;
}

static void rule(void)
{
	CHECK(!screenshare_left_alone(true, false, SCREENSHARE_ALONE_MS - 1) && screenshare_left_alone(true, false, SCREENSHARE_ALONE_MS));
	CHECK(!screenshare_left_alone(false, false, SCREENSHARE_ALONE_MS) && !screenshare_left_alone(true, true, SCREENSHARE_ALONE_MS));
}

static void hour(void)
{
	/* Auto Off at two minutes or at Never, on the battery or the charger,
	 * and across the counter's wrap: the hour is the same */
	for (int c = 0; c < 8; c++) {
		handheld h = fresh(c & 1 ? 120 : 0, c & 4 ? 0u - 30u * MINUTE : 1000);
		const unsigned from = h.now;

		run(&h, 59 * MINUTE, true, false, c & 2);
		CHECK(!h.said && !h.ended);
		run(&h, 2 * MINUTE, true, false, c & 2);
		CHECK(h.said == 1 && h.ended == 1);
		CHECK(h.said_at - from == SCREENSHARE_ALONE_MS && h.ended_at - h.said_at == SCREENSHARE_ALONE_SAY_MS);
	}
	/* No share: nothing to end, and one that starts late has the button that started it */
	{
		handheld h = fresh(0, 1000);

		run(&h, 90 * MINUTE, false, false, false);
		CHECK(!h.said);
		button(&h);
		run(&h, 59 * MINUTE, true, false, false);
		CHECK(!h.said);
	}
}

static void used(void)
{
	handheld h = fresh(120, 1000);

	/* A button at 59 minutes: a whole hour again */
	run(&h, 59 * MINUTE, true, false, false);
	button(&h);
	run(&h, 59 * MINUTE, true, false, false);
	CHECK(!h.said);
	/* Three hours of music, and a whole hour after it */
	run(&h, 180 * MINUTE, true, true, false);
	CHECK(!h.said);
	run(&h, 59 * MINUTE, true, false, false);
	CHECK(!h.said);
	/* Nobody read the buttons for a while (a game in between): not counted */
	h.now += 30 * MINUTE;
	CHECK(idle_unused_ms(&h.clock, h.now) == 0);
	run(&h, 59 * MINUTE, true, false, false);
	CHECK(!h.said);
	/* A button after the pop-up does not take it back */
	run(&h, 2 * MINUTE - 58 * 1000u, true, false, false);
	CHECK(h.said == 1 && !h.ended);
	button(&h);
	run(&h, SCREENSHARE_ALONE_SAY_MS, true, false, false);
	CHECK(h.said == 1 && h.ended == 1);
	/* The next share has its own hour */
	h.ended = 0;
	run(&h, STEP, false, false, false);
	button(&h);
	run(&h, 59 * MINUTE, true, false, false);
	CHECK(h.said == 1);
	run(&h, 2 * MINUTE, true, false, false);
	CHECK(h.said == 2 && h.ended == 1);
}

static void put(const char *file, const char *text)
{
	FILE *f = fopen(file, "w");

	if (!f) { CHECK(!"a scratch file"); return; }
	fputs(text, f);
	fclose(f);
}

static void programs(void)
{
	char file[] = "/tmp/shareidle-check.XXXXXX", text[64];
	const int fd = mkstemp(file);

	if (fd < 0) { CHECK(!"a scratch file"); return; }
	close(fd);
	snprintf(text, sizeof text, "pid %ld\nport 81\n", (long)getpid());
	put(file, text);
#ifdef __linux__
	CHECK(!screenshare_pid_in(file, "zystream"));       /* it lives, and is not ours */
	prctl(PR_SET_NAME, "zystream");
	CHECK(!screenshare_pid_in(file, "zycast"));
#else
	puts("  skipped: a pid given again, no /proc here");
#endif
	CHECK(screenshare_pid_in(file, "zystream") == (long)getpid());
	put(file, "pid 1\n");
	CHECK(!screenshare_pid_in(file, "zystream"));
	put(file, "pid -1\n");
	CHECK(!screenshare_pid_in(file, "zystream"));
	put(file, "port 81\n");
	CHECK(!screenshare_pid_in(file, "zystream"));
	put(file, "");
	CHECK(!screenshare_pid_in(file, "zystream"));
	unlink(file);
	CHECK(!screenshare_pid_in(file, "zystream"));
}

int main(void)
{
	rule();
	hour();
	used();
	programs();
	if (fails) { printf("shareidle-check: %d failed\n", fails); return 1; }
	printf("shareidle-check: ok\n");
	return 0;
}
