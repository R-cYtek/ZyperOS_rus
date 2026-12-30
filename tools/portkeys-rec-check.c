/* SPDX-License-Identifier: GPL-3.0-only */
/* The screenshot's button over a port, and the recording it starts and ends
 * (tools/portkeys.c, DESIGN.md 11.61): the actual functions, cut out at build
 * time by tools/portkeys-flow-check.py. Doubles for the frame, the two
 * programs that record and what is drawn. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "design.h"
#include "pkkeys.h"
#include "pkshot.h"
#include "sysrec.h"

#define SHARESIGN_LOOK_MS 1000
typedef struct {
	bool     p8;
	uint8_t *whole;
	int      w, h;
} shot;

static long clock_ms = 1000;
static uint8_t g_shot[PKSHOT_BYTES];
static pkkeys K;
static bool menu_was, menu_rec;
static int frames, wrote, starts, stops, chord, shared;
static sysrec there;                     /* what a look at the recording says */
static char popup[16];

static long now_ms(void) { return clock_ms; }
static bool shot_frame(shot *s) { memset(s, 0, sizeof *s); s->whole = malloc(4); g_shot[0] = (uint8_t)++frames; return true; }
static bool shot_folder(void) { return true; }
static void shot_put(shot *s) { wrote++; free(s->whole); s->whole = NULL; }
static void shot_take(void) { wrote++; }
static void shot_name(char *path, size_t n, const char *end) { snprintf(path, n, "/card/a.%s", end); }
static void rec_popups_make(void) { }
static void rec_popup(const char *what) { snprintf(popup, sizeof popup, "%s", what); }
static bool rec_popup_show(const char *what) { (void)what; return true; }
static bool sharesign_first(int64_t *said, int64_t now) { (void)said; (void)now; return shared; }
static void pill_set(bool on, bool hidden, long ms, long now) { (void)on; (void)hidden; (void)ms; (void)now; }
static void pill_again(long now, int which) { (void)now; (void)which; }
static void pill_share(long now) { (void)now; }
static int cap_tick(long now) { (void)now; return -1; }

static int hold_double(const pkkeys *k, int64_t ms) { (void)k; (void)ms; return chord; }
#define pkkeys_shot_hold hold_double
#define sysrec_start start_double
#define sysrec_stop stop_double
#define sysrec_look look_double
#define sysrec_fewer fewer_double
static bool start_double(const char *p, const char *path, int fps)
{
	(void)p; (void)path; (void)fps;
	starts++;
	there.state = SYSREC_ON;
	return true;
}
static void stop_double(void) { stops++; }
static void look_double(sysrec *r) { *r = there; if (there.state == SYSREC_ENDED) there.state = SYSREC_NONE; }
static bool fewer_double(const sysrec *r, long ms) { (void)r; (void)ms; return false; }

#include "portkeys-rec.inc"

static int checks, failures;
static void ck(bool ok, const char *name)
{
	checks++;
	if (!ok) { failures++; printf("FAIL %s\n", name); }
}

static void pass(long ms) { clock_ms += ms; (void)rec_tick(clock_ms, clock_ms); }

/* The two buttons down for `ms`, a pass each 50 ms, and let go */
static void press(int ms)
{
	shot_pressed();
	for (chord = 0; chord < ms; chord += 50) pass(50);
	chord = -1;
	pass(50);
}

/* As the port starts: a recording may be there, begun on the home */
static void port(sysrec_state is)
{
	free(RC.s.whole);
	memset(&RC, 0, sizeof RC);
	snprintf(RC.programs, sizeof RC.programs, "/zyperos");
	RC.runs = true;
	memset(&there, 0, sizeof there);
	there.state = is;
	frames = wrote = starts = stops = shared = 0;
	chord = -1;
	popup[0] = '\0';
}

int main(void)
{
	port(SYSREC_NONE);
	press(100);
	ck(wrote == 1 && !starts && !stops, "no recording, the first press of a port: a screenshot");
	press(DS_MS_HOLD_RECORD + 100);
	ck(wrote == 1 && starts == 1 && !stops, "held: a recording, and no screenshot");

	pass(1000);
	press(100);
	ck(stops == 1 && wrote == 1, "a press while it records ends it, and is no screenshot");
	press(100);
	press(100);
	ck(stops == 1 && wrote == 1, "pressed while it is saved: nothing");
	there.state = SYSREC_ENDED;
	there.saved = true;
	pass(300);
	ck(!strcmp(popup, "saved"), "saved, and said");
	press(100);
	ck(wrote == 2 && stops == 1, "and then a press is a screenshot again");

	port(SYSREC_ON);
	pass(300);
	press(DS_MS_HOLD_RECORD + 500);
	ck(stops == 1 && !starts && !wrote, "kept down, the press that ends one starts no other");
	there.state = SYSREC_ENDED;
	there.saved = true;
	pass(300);

	port(SYSREC_ON);
	press(100);
	ck(stops == 1 && !wrote, "one begun on the home ends at the port's first press");

	port(SYSREC_NONE);
	shared = 1;
	press(100);
	ck(wrote == 1 && !stops, "a screen that is shared and not recorded: a screenshot");
	there.state = SYSREC_ON;
	RC.runs = true;
	press(100);
	ck(wrote == 1 && stops == 1, "shared and recorded: the recording ends");

	port(SYSREC_ON);
	rec_off();
	ck(stops == 1, "the handheld turns off: it ends");

	/* The menu over the port */
	port(SYSREC_NONE);
	pass(300);
	menu_was = menu_rec = true;
	pass(50);
	ck(starts == 1 && !wrote && !menu_rec, "Quick Settings' tile, once the menu has gone: a recording, and no screenshot");
	pass(1000);
	menu_was = menu_rec = true;
	pass(50);
	ck(starts == 1 && !stops, "asked for while one runs: that one goes on");
	press(100);
	ck(stops == 1 && !wrote, "and a press ends it");

	port(SYSREC_NONE);
	pass(300);
	there.state = SYSREC_ON;
	menu_was = true;
	pass(50);
	press(100);
	ck(!starts && stops == 1 && !wrote, "one that the hold began in the menu ends at a press in the port");

	port(SYSREC_NONE);
	pass(300);
	shared = 1;
	menu_was = menu_rec = true;
	pass(50);
	ck(!starts && !strcmp(popup, "shared"), "asked for while the screen is shared: said, and none begins");

	port(SYSREC_NONE);
	RC.programs[0] = '\0';
	RC.runs = false;
	press(100);
	ck(wrote == 1 && !frames, "a handheld that records nothing: the screenshot at the press");

	printf("portkeys-rec: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
