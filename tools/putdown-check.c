/* SPDX-License-Identifier: GPL-3.0-only */
/* What the home does when nobody presses a button (src/putdown.h).
 *
 *     make check-putdown
 *
 * No SDL, no device, no battery. Time is a number this file chooses, and the
 * rule 1.1.2 had runs beside the new one, so "nobody's handheld powers off
 * sooner" is measured and not said. */
#include <limits.h>
#include <stdio.h>

#include "../src/idle.h"
#include "../src/putdown.h"

static int failures, checks;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		checks++;                                                             \
		if (!(cond)) {                                                        \
			if (failures++ < 30) {                                            \
				printf("  FAIL: ");                                           \
				printf(__VA_ARGS__);                                          \
				printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			}                                                                 \
		}                                                                     \
	} while (0)

#define PASS_MS 100u       /* between two passes: well under IDLE_GAP_MS */
#define NEVER   UINT_MAX

static const int AUTO_OFF[] = { 0, 30, 60, 120, 300, 600 };   /* both ladders of 1.1.2 */
#define RUNGS ((int)(sizeof AUTO_OFF / sizeof AUTO_OFF[0]))

/* Something true from `from` to `to`, ms after the last press */
typedef struct { unsigned from, to; } span;
#define NONE   ((span){ 1, 0 })
#define ALWAYS ((span){ 0, UINT_MAX })
static bool in_span(span s, unsigned t) { return t >= s.from && t < s.to; }

typedef struct { span cable, work, low, video, hold, full; } scene;
static const scene QUIET = { { 1, 0 }, { 1, 0 }, { 1, 0 }, { 1, 0 }, { 1, 0 }, { 1, 0 } };

/* When each stage began, ms after the last press; NEVER for one that did not */
typedef struct { unsigned saver, dim, dark, off; bool order; } film;

static film play(putdown_set set, scene s, unsigned base, unsigned ms)
{
	putdown p = { 0 };
	film f = { NEVER, NEVER, NEVER, NEVER, true };
	putdown_stage was = PUTDOWN_LIT;

	for (unsigned t = 0; t < ms; t += PASS_MS) {
		const putdown_in in = { .input = t == 0, .cable = in_span(s.cable, t), .hold = in_span(s.hold, t),
		                        .work = in_span(s.work, t), .low = in_span(s.low, t),
		                        .video = in_span(s.video, t), .full = in_span(s.full, t) };
		bool woke;
		const putdown_stage at = putdown_step(&p, &set, &in, base + t, &woke);

		if (in.low && at == PUTDOWN_SAVER) f.order = false;     /* no screensaver over a low battery */
		if (at != was) {
			/* Forward by the order, or back to the lit home */
			if (at == PUTDOWN_DARK && was != PUTDOWN_DIM) f.order = false;
			if (at == PUTDOWN_OFF && was != PUTDOWN_DARK && was != PUTDOWN_DIM) f.order = false;
			if (at == PUTDOWN_SAVER && was != PUTDOWN_LIT) f.order = false;
			if (at == PUTDOWN_SAVER && f.saver == NEVER) f.saver = t;
			if (at == PUTDOWN_DIM) f.dim = t;
			/* Dark and off in one pass: both began here */
			if (at == PUTDOWN_DARK || (at == PUTDOWN_OFF && was == PUTDOWN_DIM)) f.dark = t;
			if (at == PUTDOWN_OFF) { f.off = t; break; }
			was = at;
		}
	}
	return f;
}

/* 1.1.2: Auto Off's clock, held by the cable, work and a watched share; on
 * the cable the same time turned the screen off */
static film old_rule(int off_s, scene s, unsigned base, unsigned ms)
{
	idle_clock off = { .seconds = off_s }, dark = { .seconds = off_s };
	film f = { NEVER, NEVER, NEVER, NEVER, true };

	for (unsigned t = 0; t < ms; t += PASS_MS) {
		const bool cable = in_span(s.cable, t), held = in_span(s.work, t) || in_span(s.hold, t);

		if (idle_check(&dark, base + t, t == 0 || !cable, false) && f.dark == NEVER) f.dark = t;
		if (idle_check(&off, base + t, t == 0, cable || held)) {
			f.off = t;
			if (f.dark == NEVER) f.dark = t;
			break;
		}
	}
	return f;
}

/* What a card of 1.1.2 has once it is read */
static putdown_set kept(int saver_s, int off_s)
{
	return (putdown_set){ .saver_s = putdown_saver_kept(-1, saver_s, off_s),
	                      .play_s = putdown_play_kept(-1, saver_s, off_s, false),
	                      .off_s = off_s, .cable_on = false };
}

static void order(void)
{
	static const int plays[] = { 60, 120, 300, 600, 1800, 3600 };

	printf("putdown: the screensaver's whole time, then dim, then dark, then off\n");
	for (int s = 1; s < RUNGS; s++)
		for (unsigned p = 0; p < sizeof plays / sizeof plays[0]; p++)
			for (int o = 0; o < RUNGS; o++)
				for (int cable = 0; cable < 2; cable++) {
					const putdown_set set = { AUTO_OFF[s], plays[p], AUTO_OFF[o], false };
					scene sc = QUIET;
					const unsigned came = (unsigned)set.saver_s * 1000u, end = came + (unsigned)set.play_s * 1000u;
					film f;

					if (cable) sc.cable = ALWAYS;
					f = play(set, sc, 5000, end + 700000u);
					CHECK(f.order, "saver %d play %d off %d: out of order", set.saver_s, set.play_s, set.off_s);
					CHECK(f.saver == came, "saver %d: came at %u", set.saver_s, f.saver);
					/* Auto Off, whatever it is, does not touch it */
					CHECK(f.dim == end, "saver %d play %d off %d: dim at %u", set.saver_s, set.play_s, set.off_s, f.dim);
					CHECK(f.dark == end + PUTDOWN_DIM_MS, "dark at %u", f.dark);
					if (cable || !set.off_s) CHECK(f.off == NEVER, "powered off at %u", f.off);
					else CHECK(f.off == f.dark, "off at %u", f.off);
				}
}

static void saver_off(void)
{
	printf("putdown: no screensaver, Auto Off's time on the home\n");
	for (int o = 0; o < RUNGS; o++) {
		const film f = play((putdown_set){ 0, 300, AUTO_OFF[o], false }, QUIET, 0, 700000u);

		CHECK(f.saver == NEVER, "a screensaver that is off came");
		CHECK(f.dim == (AUTO_OFF[o] ? (unsigned)AUTO_OFF[o] * 1000u : NEVER), "off %d: dim at %u", AUTO_OFF[o], f.dim);
	}
}

static void until_press(void)
{
	const putdown_set on = { 60, PUTDOWN_UNTIL_PRESS, 120, false }, cable = { 60, 60, 120, true };
	const unsigned day = 86400000u;
	scene s = QUIET;
	putdown p = { 0 };
	bool woke;
	film f;

	printf("putdown: until a press\n");
	f = play(on, s, 0, day);
	CHECK(f.saver == 60000 && f.dim == NEVER, "it ended at %u", f.dim);
	s.low = (span){ 3600000, UINT_MAX };
	f = play(on, s, 0, day);
	/* The home comes back, and has what is left of Auto Off's time */
	CHECK(f.order && f.dim >= 3660000 - PASS_MS && f.dim <= 3660000 + PASS_MS && f.off == f.dim + PUTDOWN_DIM_MS, "a low battery: dim %u off %u", f.dim, f.off);
	s = QUIET;
	s.cable = ALWAYS;
	f = play(cable, s, 0, day);
	CHECK(f.saver == 60000 && f.dim == NEVER, "on the charger it ended at %u", f.dim);
	/* A charge that is over on a charger that cannot end it: dark, and the
	 * shelf's own rule turns the handheld off from there */
	s.full = (span){ 7200000, UINT_MAX };
	f = play(cable, s, 0, day);
	CHECK(f.dim == 7200000 && f.dark == f.dim + PUTDOWN_DIM_MS && f.off == NEVER, "full: dim %u dark %u", f.dim, f.dark);
	/* The cable comes out: the whole countdown from there, the screensaver
	 * going on */
	s = QUIET;
	s.cable = (span){ 0, 7200000 };
	f = play(cable, s, 0, day);
	CHECK(f.saver == 60000 && f.dim == 7200000 + 60000 + 60000, "unplugged: dim at %u", f.dim);
	/* 60 days on a desk: the counter goes round, and nothing blinks */
	for (unsigned long long t = 0; t < 60ull * day; t += 900) {
		const putdown_in in = { .input = t == 0, .cable = true };
		const putdown_stage at = putdown_step(&p, &cable, &in, (unsigned)(UINT_MAX - 5000u + t), &woke);

		if (t > 61000 && at != PUTDOWN_SAVER) { CHECK(false, "left the screen after %llu ms", t); break; }
	}
}

/* A low battery, a hot chip and a card with nothing to show end it at once.
 * The home has the next pass, lit, as that is where a hot chip is said, and
 * the screensaver stays away until somebody is back. */
static void ended(void)
{
	static const int plays[] = { 60, 600, PUTDOWN_UNTIL_PRESS };

	printf("putdown: a low battery or a hot chip ends the screensaver\n");
	for (int o = 0; o < RUNGS; o++)
		for (unsigned k = 0; k < sizeof plays / sizeof plays[0]; k++)
			for (int cable = 0; cable < 2; cable++)
				for (unsigned hot = 60000; hot <= 110000; hot += 25000) {
					const putdown_set set = { 60, plays[k], AUTO_OFF[o], true };
					const unsigned end = AUTO_OFF[o] > 60 ? (unsigned)AUTO_OFF[o] * 1000u : 60000u;
					putdown p = { 0 };
					bool spent = false, said = false, again = false, woke;
					unsigned t = 0, dim = NEVER;

					/* The shelf's loop: the screensaver has the pass, or
					 * the shelf has it and says what is due */
					for (; t < 900000u; t += PASS_MS) {
						const putdown_in in = { .input = t == 0, .cable = cable, .low = spent };
						const putdown_stage at = putdown_step(&p, &set, &in, t, &woke);

						if (at == PUTDOWN_SAVER) {
							if (spent) again = true;
							if (t >= hot) spent = true;
							continue;
						}
						if (!spent) continue;
						if (!said) CHECK(at == PUTDOWN_LIT && t <= hot + 2 * PASS_MS, "play %d off %d cable %d: said at %u, stage %d, hot at %u",
						                 plays[k], AUTO_OFF[o], cable, t, at, hot);
						said = true;
						if (at == PUTDOWN_DIM && dim == NEVER) dim = t;
					}
					CHECK(said && !again, "play %d off %d cable %d, hot at %u: said %d, came again %d", plays[k], AUTO_OFF[o], cable, hot, said, again);
					/* Auto Off's time, no sooner; at Never the light goes too */
					CHECK(dim != NEVER && dim >= end, "play %d off %d cable %d: dim at %u", plays[k], AUTO_OFF[o], cable, dim);
				}
	/* The cable comes out of a handheld with a low battery: the end and the
	 * cable are one pass, and Auto Off's whole time starts there */
	for (int o = 1; o < RUNGS; o++) {
		const putdown_set set = { 60, 600, AUTO_OFF[o], true };
		const unsigned from = 7200000u, s = AUTO_OFF[o] > 60 ? (unsigned)AUTO_OFF[o] : 60u;
		scene sc = QUIET;
		film f;

		sc.cable = (span){ 0, from };
		sc.low = (span){ from, UINT_MAX };
		f = play(set, sc, 0, from + 900000u);
		CHECK(f.order && f.dim == from + s * 1000u, "off %d, unplugged at a low battery: dim at %u", AUTO_OFF[o], f.dim);
	}
	/* A gauge that goes 19, 20, 19: it does not come and go with it */
	{
		const putdown_set set = { 60, 600, 600, false };
		putdown p = { 0 };
		bool woke, came = false;

		for (unsigned t = 0; t < 500000u; t += PASS_MS) {
			const putdown_in in = { .input = t == 0, .low = t >= 90000u && (t / 5000u) % 2 == 0 };
			const putdown_stage at = putdown_step(&p, &set, &in, t, &woke);

			if (t >= 90000u && at == PUTDOWN_SAVER) came = true;
		}
		CHECK(!came, "it came again with the gauge");
		/* The cable, or a button, is somebody back: the whole of it again */
		putdown_step(&p, &set, &(putdown_in){ .input = true }, 500000u, &woke);
		for (unsigned t = 500000u; t <= 560000u; t += PASS_MS) putdown_step(&p, &set, &(putdown_in){ 0 }, t, &woke);
		CHECK(p.stage == PUTDOWN_SAVER, "not after a press either: stage %d", p.stage);
	}
}

static void presses(void)
{
	const putdown_set set = { 60, 60, 120, false };
	const putdown_in press = { .input = true }, none = { 0 };
	const struct { unsigned at; putdown_stage is; bool woke; } T[] = {
		{ 30000, PUTDOWN_LIT, false }, { 90000, PUTDOWN_SAVER, false }, { 130000, PUTDOWN_DIM, true },
	};

	printf("putdown: a press, and time away\n");
	for (unsigned k = 0; k < 3; k++) {
		putdown p = { 0 };
		bool woke;
		unsigned t;

		putdown_step(&p, &set, &press, 1000, &woke);
		CHECK(!woke, "the first press woke a lit screen");
		for (t = PASS_MS; t <= T[k].at; t += PASS_MS) putdown_step(&p, &set, &none, 1000 + t, &woke);
		CHECK(p.stage == T[k].is, "at %u: stage %d", T[k].at, p.stage);
		CHECK(putdown_step(&p, &set, &press, 1000 + t, &woke) == PUTDOWN_LIT, "a press did not light it");
		CHECK(woke == T[k].woke, "at %u: woke %d", T[k].at, woke);
		/* and from there the whole of it again */
		for (unsigned e = PASS_MS; e < 60000; e += PASS_MS)
			if (putdown_step(&p, &set, &none, 1000 + t + e, &woke) != PUTDOWN_LIT) { CHECK(false, "early"); break; }
		/* A game in between: longer than a pass, so nobody was asking */
		CHECK(putdown_step(&p, &set, &none, 1000 + t + 60000 + 9000, &woke) == PUTDOWN_LIT, "a gap did not start it over");
	}
	/* Dark on the cable: a press wakes it, and so does the cable coming out */
	for (int by = 0; by < 2; by++) {
		const putdown_in cable = { .cable = true }, wake = { .cable = by == 0, .input = by == 0 };
		putdown p = { 0 };
		bool woke;
		unsigned t = 0;

		for (; t < 200000; t += PASS_MS) putdown_step(&p, &set, &cable, t, &woke);
		CHECK(p.stage == PUTDOWN_DARK, "not dark on the cable: %d", p.stage);
		t += 9000;
		CHECK(putdown_step(&p, &set, &cable, t, &woke) == PUTDOWN_DARK && !woke, "a long pass lit a dark screen");
		CHECK(putdown_step(&p, &set, &wake, t, &woke) == PUTDOWN_LIT && woke, "by %d: not lit", by);
	}
}

static void nobody_sooner(void)
{
	/* Every pair of 1.1.2's times, alone and with each thing that can come
	 * between, at moments on both sides of every time */
	static const unsigned at[] = { 0, 20000, 45000, 90000, 200000, 450000 };
	static const unsigned lasts[] = { 5000, 100000, 900000 };
	const unsigned ms = 4000000u;
	int pairs = 0;

	printf("putdown: beside 1.1.2, nobody powers off or goes dark sooner\n");
	for (int s = 0; s < RUNGS; s++)
		for (int o = 0; o < RUNGS; o++) {
			const putdown_set set = kept(AUTO_OFF[s], AUTO_OFF[o]);
			const film was = old_rule(AUTO_OFF[o], QUIET, 777, ms), is = play(set, QUIET, 777, ms);

			pairs++;
			if (AUTO_OFF[o]) {
				CHECK(is.off >= was.off - PASS_MS && is.off <= was.off + PUTDOWN_DIM_MS + PASS_MS,
				      "saver %d off %d: off at %u, was %u", AUTO_OFF[s], AUTO_OFF[o], is.off, was.off);
				CHECK((is.saver != NEVER) == (AUTO_OFF[s] && AUTO_OFF[s] < AUTO_OFF[o]),
				      "saver %d off %d: a screensaver never seen came", AUTO_OFF[s], AUTO_OFF[o]);
			} else {
				CHECK(is.off == NEVER, "saver %d, Never: off at %u", AUTO_OFF[s], is.off);
			}
			for (int what = 0; what < 5; what++)
				for (unsigned a = 0; a < sizeof at / sizeof at[0]; a++)
					for (unsigned l = 0; l < sizeof lasts / sizeof lasts[0]; l++) {
						const span w = { at[a], at[a] + lasts[l] };
						scene sc = QUIET;
						film n, old;

						*(what == 0 ? &sc.cable : what == 1 ? &sc.work : what == 2 ? &sc.low :
						  what == 3 ? &sc.video : &sc.hold) = w;
						n = play(set, sc, 777, ms);
						old = old_rule(AUTO_OFF[o], sc, 777, ms);
						CHECK(n.order, "out of order");
						if (old.off == NEVER) CHECK(n.off == NEVER, "saver %d Never, %d at %u: off at %u", AUTO_OFF[s], what, at[a], n.off);
						else CHECK(n.off != NEVER && n.off + PASS_MS >= old.off, "saver %d off %d, %d at %u for %u: off at %u, was %u",
						           AUTO_OFF[s], AUTO_OFF[o], what, at[a], lasts[l], n.off, old.off);
						/* On the cable the screen goes dark no sooner either */
						if (what == 0 && old.dark != NEVER)
							CHECK(n.dark == NEVER || n.dark + PASS_MS >= old.dark, "saver %d off %d, cable at %u for %u: dark at %u, was %u",
							      AUTO_OFF[s], AUTO_OFF[o], at[a], lasts[l], n.dark, old.dark);
					}
		}
	CHECK(pairs == 36, "%d pairs", pairs);
}

static void work(void)
{
	const putdown_set set = { 60, 300, 120, false }, never = { 60, 300, 0, false };
	scene s = QUIET;
	film f;

	printf("putdown: a download goes on in the dark\n");
	s.work = (span){ 0, 3600000 };
	f = play(set, s, 0, 7200000);
	CHECK(f.saver == NEVER, "a screensaver over work");
	CHECK(f.dim == 120000 && f.dark == 140000, "dim %u dark %u", f.dim, f.dark);
	CHECK(f.off >= 3600000 + 119000 && f.off <= 3600000 + 121000, "off at %u", f.off);
	f = play(never, s, 0, 3500000);
	CHECK(f.dim == NEVER, "at Never the light went at %u", f.dim);
	/* A watched share keeps the screen, on the cable too */
	s = QUIET;
	s.hold = s.cable = ALWAYS;
	f = play(set, s, 0, 7200000);
	CHECK(f.saver == NEVER && f.dim == NEVER, "a watched share: dim at %u", f.dim);
}

static void rungs(void)
{
	static const int up[] = { 60, 120, 300, 600, 1800, 3600, PUTDOWN_UNTIL_PRESS };
	const int n = (int)(sizeof up / sizeof up[0]);

	printf("putdown: Plays For's rungs, and an older card's time between them\n");
	for (int k = 0; k + 1 < n; k++) {
		CHECK(putdown_play_step(up[k], 1) == up[k + 1], "up from %d", up[k]);
		CHECK(putdown_play_step(up[k + 1], -1) == up[k], "down from %d", up[k + 1]);
	}
	CHECK(putdown_play_step(60, -1) == 60 && putdown_play_step(PUTDOWN_UNTIL_PRESS, 1) == PUTDOWN_UNTIL_PRESS, "the ends");
	CHECK(putdown_play_step(240, 1) == 300 && putdown_play_step(240, -1) == 120, "from 4 minutes");
	CHECK(putdown_play_step(30, 1) == 60 && putdown_play_step(30, -1) == 60, "from 30 seconds");
	CHECK(putdown_play_kept(-1, 60, 120, true) == PUTDOWN_PLAY_NEW_S, "a new card");
	CHECK(putdown_play_kept(-1, 60, 120, false) == 60, "1.1.2 as it ships");
	CHECK(putdown_play_kept(1800, 60, 120, false) == 1800 && putdown_play_kept(0, 60, 120, true) == PUTDOWN_UNTIL_PRESS, "its own setting");
	CHECK(putdown_saver_kept(-1, 120, 120) == 0 && putdown_saver_kept(60, 120, 120) == 120, "one that was never seen");
}

/* The three cards there are, on battery with nobody near, each at its whole
 * length: said here in seconds, so a change to any of them is seen */
static void cards(void)
{
	const putdown_set fresh = { .saver_s = 60, .play_s = putdown_play_kept(-1, 60, 120, true), .off_s = 120 };
	film f = play(kept(60, 120), QUIET, 5000, 700000u);

	printf("putdown: a card nobody changed, one with its own times, and a new one\n");
	CHECK(f.saver == 60000u && f.dim == 120000u && f.off == 140000u,
	      "1.1.2 untouched: %u, %u, %u: 2 min as before, then the dim", f.saver, f.dim, f.off);
	f = play(kept(30, 600), QUIET, 5000, 1200000u);
	CHECK(f.saver == 30000u && f.dim == 600000u && f.off == 620000u, "30 s and 10 min: %u, %u, %u", f.saver, f.dim, f.off);
	f = play((putdown_set){ .saver_s = 15, .play_s = 60, .off_s = 120 }, QUIET, 5000, 700000u);
	CHECK(f.saver == 15000u && f.dim == 75000u && f.off == 95000u, "15 s, for a minute: %u, %u, %u", f.saver, f.dim, f.off);
	f = play(fresh, QUIET, 5000, 700000u);
	CHECK(f.saver == 60000u && f.dim == 360000u && f.off == 380000u, "a new card: %u, %u, %u", f.saver, f.dim, f.off);
}

int main(void)
{
	cards();
	order();
	saver_off();
	until_press();
	ended();
	presses();
	nobody_sooner();
	work();
	rungs();
	if (failures) { printf("putdown: %d of %d FAILED\n", failures, checks); return 1; }
	printf("putdown: ok (%d checks)\n", checks);
	return 0;
}
