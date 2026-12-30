/* SPDX-License-Identifier: GPL-3.0-only */
/* check-portkeys-flow: portkeys's half of the way back into a port after a
 * power-off (src/portstates.h). Its own lines, from the first frame's
 * questions to the menu's end (tools/portkeys-flow-check.py cuts them out),
 * over stand-ins for the helper, the menu and the save:
 *   - the menu comes up by itself, once, over the port's first frame, when
 *     the start went back into it, and in no other start;
 *   - "off" goes under the "playing" record only with the state on the card
 *     and the handheld turning off. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "portmenu.h"
#include "portstates.h"
#include "portwhy.h"

static int fails;
static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	fails += !ok;
}

static char hand[256], game[256], rec[256];
#undef PORT_STATES_FILE
#undef PORT_STATES_GAME
#define PORT_STATES_FILE hand
#define PORT_STATES_GAME game

static long clock_ms;
static long now_ms(void) { return clock_ms; }
static int  group;                      /* 0: nothing of the port plays yet */
static pid_t port_group(void) { return group; }

/* The helper: `can` says no until the port has drawn, `why` its note */
static bool drawn;
static const char *note = "none", *asked;
static int  asks;
static bool fake_ask(ps_call *c, const char *line) { c->fd = 7; asked = line; asks++; return true; }
static int  fake_answer(ps_call *c, char *out, size_t n, int ms)
{
	(void)c; (void)ms;
	snprintf(out, n, "%s", !strcmp(asked, "why") ? note : drawn ? "yes" : "no starting");
	return 1;
}
static void fake_end(ps_call *c) { c->fd = -1; }
static void fake_wait(const char *line, char *out, size_t n, int ms)
{
	ps_call c;

	fake_ask(&c, line);
	fake_answer(&c, out, n, ms);
}
#define ps_ask fake_ask
#define ps_answer fake_answer
#define ps_end fake_end
#define ps_ask_wait fake_wait

static bool saves;                      /* the save as the port ends works */
static int  menus;
static char said[32];
#include "portkeys-states.inc"
static bool port_autosave(char *why, size_t n)
{
	states_now();
	snprintf(why, n, "%s", saves ? "" : "full");
	return auto_saved = saves;
}
static void menu_why(const char *code) { snprintf(said, sizeof said, "%s", code); }
static int menu_show_as(const char *extra) { menus += extra == NULL; return 1; }

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	fputs(text, f);
	fclose(f);
}

static bool rec_is(const char *want)
{
	char b[256] = "";
	FILE *f = fopen(rec, "r");
	size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;

	if (f) fclose(f);
	b[n] = '\0';
	return f ? want && !strcmp(b, want) : !want;
}

#define RECORD "PORTS\nStar Farm.sh\n"

/* A start handed over: resumed, by itself (`back`), its `why` */
static void start(bool resumed, bool back, const char *why)
{
	char b[1200];

	snprintf(b, sizeof b, "/x/Star Farm.sh\n%s\n%s\n%s\n%s\n", resumed ? "/x/Star Farm.sh.auto.state" : "",
	         resumed ? "taken" : "", back ? "back" : "", rec);
	put(hand, b);
	put(rec, RECORD);
	memset(&FS, 0, sizeof FS);
	FS.call.fd = -1;
	group = asks = menus = 0;
	drawn = keys_again = auto_saved = false;
	said[0] = '\0';
	note = why;
}

/* `ms` of passes; the longest a pass was told to wait */
static long passes(long ms)
{
	long end = clock_ms + ms, most = 0;

	while (clock_ms < end) {
		int w = states_tick();

		if (w < 0) return most;
		if (w > most) most = w;
		clock_ms += w ? w : 1;
	}
	return most;
}

int main(void)
{
	char dir[] = "/tmp/portkeys-back.XXXXXX", lost[32];
	long most;

	if (!mkdtemp(dir)) return 1;
	snprintf(hand, sizeof hand, "%s/hand", dir);
	snprintf(game, sizeof game, "%s/game", dir);
	snprintf(rec, sizeof rec, "%s/playing", dir);

	printf("back into a port after a power-off:\n");
	start(true, true, "none");
	most = passes(3000);
	ck(!menus && most <= 100, "while the state loads: no menu, and a look often");
	group = 900;
	passes(1000);
	ck(!menus, "it runs, and no frame yet: no menu");
	drawn = true;
	most = passes(1000);
	ck(menus == 1 && keys_again && most <= 100, "its first frame: the menu, by itself, at once");
	passes(3000);
	ck(menus == 1, "once");
	start(true, false, "none");
	group = 900; drawn = true;
	passes(3000);
	ck(!menus && !said[0], "A on the port, resumed: no menu");
	start(false, false, "none");
	group = 900; drawn = true;
	passes(3000);
	ck(!menus, "A, from the beginning: none");
	start(true, true, "started damaged");
	group = 900; drawn = true;
	passes(3000);
	ck(!menus && !strcmp(said, "damaged"), "started anew all the same: why, and not the menu");

	printf("the record as the port ends:\n");
	start(true, false, "none");
	group = 900;
	put(game, "-\n");
	saves = true;
	{
		char why[32];

		port_autosave(why, sizeof why);
		ck(rec_is(RECORD), "saved: no word before the end");
		off_mark();
		ck(rec_is(RECORD "off\n"), "POWER, saved: the next start goes back into it");
		off_mark();
		ck(rec_is(RECORD "off\n"), "said once");
		put(rec, RECORD);
		saves = false;
		port_autosave(why, sizeof why);
		off_mark();
		ck(rec_is(RECORD), "POWER, not saved: the next start is the home");
		saves = true;
		unlink(rec);
		port_autosave(why, sizeof why);
		off_mark();
		ck(rec_is(NULL), "no record: none is made");
	}
	/* A load that waits as the menu ends: this side saves the port */
	for (int how = 0; how < 2; how++) {
		put(rec, RECORD);
		keep_loading(game, "1");
		menu_went(how ? PORT_MENU_POWER : PORT_MENU_QUIT, lost, sizeof lost);
		ck(rec_is(how ? RECORD "off\n" : RECORD), how ? "POWER after a load in the menu: back into it" :
		                                               "Quit after a load in the menu: the home");
	}
	unlink(hand); unlink(game); unlink(rec);
	rmdir(dir);
	printf(fails ? "portkeys-back: %d failed\n" : "ok: portkeys, back into a port after a power-off\n", fails);
	return fails != 0;
}
