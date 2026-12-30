/* The PSP's Frame Rate on Auto (src/framerate.h): made-up play in, the rate
 * and its changes out. Each number of the rule has a case that fails without
 * it (test/framerate_mutate.py takes them out one at a time). */
#include <stdio.h>
#include <string.h>

#include "framerate.h"

#define P 16683.0
static int failed, changes;
static framerate f;
static double debt;

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failed++;
}

/* `secs` of play, as the frame loop has it with frameskip=late: a drawn
 * picture's work, one left out's, the GPU's a picture (ms; under 0 not
 * known), and `own` 2 for a game that shows 30 itself */
static void play(double secs, double drawn, double left, double gpu, int own)
{
	double g = 0, gpu_us = 0;

	drawn *= 1000; left *= 1000;
	while (g < secs * 1e6) {
		fr_turn t = { 0 };

		t.undrawn = f.rate == 60 && debt > P / 2;
		t.limited = f.rate == 30 && !f.own_wait && own == 1;
		t.busy_us = drawn + (t.undrawn || t.limited ? left : 0);
		t.sound_us = P * own * (t.undrawn ? 2 : 1);
		if (f.rate == 30 && own == 1) t.sound_us = P * 2;
		t.wall_us = t.sound_us - debt > t.busy_us ? t.sound_us - debt : t.busy_us;
		debt += t.busy_us - t.sound_us;
		if (debt < 0) debt = 0;
		if (debt > 4 * P) debt = 4 * P;
		g += t.sound_us;
		gpu_us += gpu * 1000;
		if (framerate_turn(&f, &t)) {
			if (framerate_second(&f, gpu < 0 ? -1 : gpu_us)) changes++;
			gpu_us = 0;
		}
	}
}
/* About `secs` of a light game loading: waits for the card, each too short
 * for FR_STALL_US, and light pictures between them */
static void load(int secs)
{
	for (int i = 0; i < secs * 14; i++) {
		const bool half = f.rate == 30 && !f.own_wait;
		const double work = i % 7 < 2 ? 200000 : 4700, sound = half ? 2 * P : P;
		const fr_turn t = { work > sound ? work : sound, work, sound, false, half };

		if (framerate_turn(&f, &t) && framerate_second(&f, 2000 * 14)) changes++;
	}
	debt = 0;
}
/* `secs` of a light game as the core hands it over: `gaps` has the refreshes
 * from each picture to the next, over and over, 0 at its end. A turn ends on
 * a drawn picture, or after ten refreshes with none. At 30 it leaves out the
 * first one if the last two came a refresh apart, and counts it before it
 * knows if there is one: so on a still screen it counts one a turn. Returns
 * the seconds it ran at 30 */
static int flip;                                /* refreshes between the last two pictures */
static double show(double secs, const int *gaps)
{
	double g = 0, at30 = 0;
	int k = 0, next = gaps[0];

	while (g < secs * 1e6) {
		const bool half = f.rate == 30 && !f.own_wait && flip == 1;
		bool leave = half, end = false;
		fr_turn t = { 0 };
		int n = 0;

		for (int dup = 0; !end; ) {
			n++;
			dup++;
			if (--next <= 0) {
				flip = dup;
				dup = 0;
				next = gaps[++k] ? gaps[k] : gaps[k = 0];
				if (leave) leave = false; else end = true;
			} else if (dup == 10) end = true;
		}
		t.limited = half;
		t.sound_us = n * P;
		t.busy_us = 3000;
		t.wall_us = t.sound_us;
		g += t.sound_us;
		if (f.rate == 30) at30 += t.sound_us / 1e6;
		if (framerate_turn(&f, &t) && framerate_second(&f, 500 * 30)) changes++;
	}
	return at30;
}
static const int UNEVEN[] = { 1, 3, 0 };        /* its own 30, which the limit makes 15 */
static const int EVEN[]   = { 1, 0 };
static const int STILL[]  = { 1 << 30, 0 };
static const int TYPED[]  = { 1, 1, 1, 13, 0 }; /* a text, a word at a time */
static const int SHORT[]  = { 1, 1, 13, 0 };
static const int FILM30[] = { 2, 2, 2, 2, 2, 1, 3, 0 }; /* a film, even but for one picture in seven */
/* One picture late at 30, and the next one left out for it */
static void late(void)
{
	const fr_turn turn[] = { { 45000, 45000, 2 * P, false, 1 }, { 2 * P - 11600, 16000, 2 * P, true, 1 } };

	for (int i = 0; i < 2; i++) if (framerate_turn(&f, &turn[i]) && framerate_second(&f, -1)) changes++;
}
static void start(int rate, bool own) { framerate_begin(&f, rate, P, own); changes = 0; debt = 0; flip = 1; }

#define FIGHT 24, 17, 14, 1      /* God of War's, about 0.8x */
#define CALM  19, 12, 14, 1      /* 47 pictures a second, full speed */
#define LIGHT 10, 6, 7, 1        /* room */
#define FILM  3, 2, 2, 2
#define MENU  3, 2, 2, 1
#define MENU3 3, 2               /* the same, the GPU's time to follow */

int main(void)
{
	double secs;
	int up = 0;

	start(60, true); play(4, FIGHT); ck(changes == 0, "a few slow seconds change nothing");
	play(8, FIGHT); ck(changes == 1 && f.rate == 30, "a slow fight goes down to 30");
	play(600, FIGHT); play(600, CALM); ck(changes == 1, "and stays there, in the fight and in a calm scene at 47");
	play(120, 14, 9, 8, 1); ck(changes == 1, "14 ms a picture is not room enough");
	play(300, FILM); play(300, MENU); ck(changes == 1, "a film and a menu prove no room");
	play(50, LIGHT); ck(changes == 1, "50 s of room is not enough");
	play(20, LIGHT); ck(changes == 2 && f.rate == 60, "a minute of room goes up to 60");
	play(600, LIGHT); ck(changes == 2, "and stays there");
	play(15, FIGHT); ck(changes == 3 && f.rate == 30, "a later heavy scene goes down again");
	play(70, LIGHT); ck(changes == 4 && f.rate == 60, "a second climb");
	play(100, LIGHT); play(15, FIGHT); play(70, LIGHT); play(100, LIGHT); play(15, FIGHT); play(600, LIGHT);
	ck(changes == 7 && f.rate == 30, "the one that held ten minutes gave one back; two that held less do not");

	start(30, true); play(70, LIGHT); play(15, FIGHT); ck(changes == 2 && f.rate == 30, "a climb that fails");
	play(600, LIGHT); ck(changes == 2, "ends climbing for this play");

	start(60, false); play(300, 60, 40, 30, 2); ck(changes == 0, "a slow game that shows 30 itself is left alone (GTA)");
	start(60, false); play(300, 17.0, 11, 9, 1); ck(changes == 0, "a few pictures left out are no trouble (Tekken 6, 53 a second)");
	start(60, false); play(300, 21, 13, 9, 1); ck(changes == 1 && f.rate == 30, "36 to 40 pictures a second go to an even 30");
	start(60, false);
	for (int i = 0; i < 30; i++) { play(27, LIGHT); play(3, FIGHT); }
	ck(changes == 0, "a heavy effect of 3 s in a light game changes nothing");

	start(60, false); play(20, 20, 12, 9, 1); play(70, 10, 6, 7, 1); ck(f.rate == 60, "a game with pictures left out climbs by the drawn one's share");
	start(30, false); play(300, 10, 6, 7, 2); ck(changes == 0, "a 30 of the game's own proves nothing");
	start(30, true); play(300, 10, 6, 15, 1); ck(changes == 0, "no climb with the GPU full");

	/* The GPU's time not known (the TrimUI handhelds with a PowerVR) */
	start(30, false); play(70, 10, 6, -1, 1); ck(changes == 1 && f.rate == 60, "the GPU's time not known: a minute of even pictures climbs");
	play(600, 10, 6, -1, 1); ck(changes == 1, "and stays where the GPU keeps 60");
	start(30, false); play(70, 10, 6, -1, 1); play(15, 21, 13, -1, 1); play(1200, 10, 6, -1, 1);
	ck(changes == 2 && f.rate == 30, "where it does not, that was the one try of the play");
	start(30, false); play(300, 14, 9, -1, 1); ck(changes == 0, "no try with the CPU full");
	start(30, false);
	for (int i = 0; i < 10; i++) { play(50, 10, 6, -1, 1); late(); }
	ck(changes == 0, "nor with a late picture in each minute");
	start(30, true); play(300, MENU3, -1, 1); ck(changes == 0, "nor from God of War's menu");

	start(60, true); play(5, FIGHT); framerate_moved(&f); play(4, FIGHT); ck(changes == 0, "a state loaded starts the judging again");
	start(30, true); play(50, LIGHT); framerate_moved(&f); play(50, LIGHT); ck(changes == 0, "and the room");
	start(30, true); play(50, LIGHT); framerate_pause(&f); play(15, LIGHT); ck(changes == 1, "the menu does not");
	/* A light game: taken to 30 by a slow load, or started there */
	start(60, false); play(20, MENU); load(20); ck(changes == 1 && f.rate == 30, "a slow load takes a light game to 30");
	play(70, MENU); ck(changes == 2 && f.rate == 60, "and a minute of its light pictures takes it back to 60");
	start(30, false); play(50, MENU); ck(changes == 0, "a light game started at 30: 50 s are not enough");
	play(20, MENU); ck(changes == 1 && f.rate == 60, "a minute is");
	start(30, false); play(70, MENU); play(15, FIGHT); play(600, MENU);
	ck(changes == 2 && f.rate == 30, "a heavy game's light menu: one climb that fails, and no more");

	/* A slow load each five minutes: each time back to 60 */
	start(60, false);
	for (int i = 0; i < 20; i++) { play(300, MENU); up += f.rate == 60; load(20); }
	ck(up == 20 && changes == 39, "a light game with twenty slow loads in 100 minutes is back at 60 before each");

	/* A game that shows 30 by itself, unevenly: the limit makes it 15 */
	start(60, false); show(300, UNEVEN); ck(changes == 0, "an uneven 30 at up to 60 is left alone");
	start(30, false); secs = show(20, UNEVEN); ck(changes == 1 && f.rate == 60 && secs < 10, "started at 30 it is let go within 10 s");
	show(300, UNEVEN); ck(changes == 1, "and stays there");
	start(30, false); f.stay = true; show(20, UNEVEN); ck(changes == 1, "also in a play with no climb left");
	start(30, false); f.stay = true; show(6, UNEVEN); play(3, FILM); show(3, UNEVEN); ck(changes == 0, "a few seconds of it are not enough");
	start(30, false); show(6, UNEVEN); framerate_moved(&f); show(6, UNEVEN); ck(changes == 0, "nor a few before a state loaded and a few after");
	start(30, false); show(50, FILM30); ck(changes == 0, "nor a film that loses one picture in seven");
	start(30, true); show(300, UNEVEN); ck(changes == 0, "God of War's own wait is not this");
	/* A load at 60 pictures, too slow for 5 s, takes it to 30 again a moment after */
	start(30, false); show(20, UNEVEN);
	for (int i = 0; i < 20 && f.rate == 60; i++) load(1);
	ck(changes == 2 && f.rate == 30, "let go, and a slow load within the minute: 30 again");
	secs = show(300, UNEVEN); printf("       %.0f s at 15 pictures a second, then 30\n", secs);
	ck(changes == 3 && f.rate == 60 && secs > 38 && secs < 43, "it comes out after 40 s, once and for good");
	start(30, false); show(20, UNEVEN); load(12); secs = 0;
	for (int i = 0; i < 20; i++) { secs += show(14, UNEVEN); show(1.5, STILL); }
	printf("       %.0f s with a still moment each 14 s\n", secs);
	ck(changes == 3 && f.rate == 60 && secs < 50, "and with still moments in between");
	start(30, false); show(20, UNEVEN); load(12); secs = 0; f.stay = true;    /* by the halved seconds, no climb */
	for (int i = 0; i < 20; i++) { secs += show(14, UNEVEN); show(1, EVEN); }
	printf("       %.0f s with a second of 60 pictures each 14 s\n", secs);
	ck(changes == 3 && f.rate == 60 && secs < 90, "or with a second of other pictures");
	/* The same in a game that shows 60 after it: the let go was no climb */
	start(30, false); show(20, UNEVEN); load(12); play(70, MENU);
	ck(changes == 3 && f.rate == 60, "a let go that failed ends no climbing: a minute of room, and 60");
	/* A slow load after each let go: the wait for the next one has an end */
	start(30, false);
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 100 && f.rate == 30; j++) show(5, UNEVEN);
		load(12);
	}
	secs = show(600, UNEVEN); printf("       %.0f s at 15 pictures a second after the third\n", secs);
	ck(changes == 7 && f.rate == 60 && secs > 318 && secs < 325, "after a third the next let go takes 320 s, not 43 minutes");
	/* Slow seconds minutes apart in such a game: each one more pictures too */
	start(60, false);
	for (int i = 0; i < 30; i++) { show(120, UNEVEN); load(2); }
	ck(changes == 0, "thirty slow seconds in an hour, two minutes apart, are not in a row");
	start(60, false);
	for (int i = 0; i < 30; i++) { show(120, UNEVEN); play(3, 18.1, 17.9, 9, 1); }
	ck(changes == 0, "nor are bad ones that are not as slow");

	/* A heavy game with something else in turn */
	start(60, false);
	for (int i = 0; i < 20; i++) { play(60, FIGHT); show(10, STILL); play(60, FIGHT); show(10, TYPED); play(60, FIGHT); show(10, SHORT); }
	ck(changes == 1 && f.rate == 30, "a fight, then a still screen or a text, sixty times: one change");
	show(300, STILL); ck(changes == 1, "five minutes of a still screen prove no room");
	start(60, false); play(20, FIGHT);
	for (int i = 0; i < 20; i++) { show(20, UNEVEN); play(120, FIGHT); }
	ck(changes == 3 && f.rate == 30, "a fight and 20 s of an uneven 30, twenty times: three changes");
	start(60, false); play(20, FIGHT);
	for (int i = 0; i < 20; i++) { show(45, UNEVEN); play(120, FIGHT); }
	ck(changes == 5 && f.rate == 30, "45 s of it: five");
	start(30, false);
	for (int i = 0; i < 9; i++) { play(5, MENU); show(5, STILL); }
	ck(changes == 0, "a light game that is still half of the time: 45 s of its pictures are not enough");
	for (int i = 0; i < 6; i++) { play(5, MENU); show(5, STILL); }
	ck(changes == 1 && f.rate == 60, "75 are");

	start(60, true);
	for (int i = 0; i < 200; i++) {
		const fr_turn slept = { 9e6, 9e6, P, false, 0 };

		play(0.2, LIGHT); if (framerate_turn(&f, &slept) && framerate_second(&f, 0)) changes++;
	}
	ck(changes == 0, "a turn the handheld slept in is nobody's work");
	if (failed) { printf("%d failed\n", failed); return 1; }
	printf("ok: Frame Rate's rule\n");
	return 0;
}
