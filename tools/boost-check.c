/* The boost past the top of the volume and the brightness (src/boost.h):
 * what presses, held keys and the clock do to it, held without a handheld.
 *
 * The rules are my picks in the volume boost lab (2026-11-19): at the top, a
 * key held one more second, or three more presses each within a second of
 * the last, opens it; the charge drains back at the speed it filled; the key
 * still held stops at the first cell; going down empties the cells, waits
 * at the top, then folds them; an empty boost closes with the bar; nothing
 * opens on MP4's lock screen, and the menus show the bar as it was.
 *
 * And what a step is felt and heard as (2026-12-15, my ask: no tap at the
 * top before the boost, and a sound on the volume like macOS's): the motor
 * taps as a step lands on the top and as the boost opens, never for a press
 * while already at the top or for the charge; each volume step pops at the
 * level it reached, every boost cell 3 dB louder than the last, none at 0,
 * none for the brightness.
 *
 *   boost-check     checks
 *
 * Pure C: links nothing but libm (src/osdbar.h's types, no drawing). */
#include "../src/boost.h"

#include <math.h>
#include <stdio.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static bool near(float a, float b) { return fabsf(a - b) < 0.02f; }

/* A key held from `t` for `ms`, repeating as src/keyrepeat.h does (300 ms,
 * then every 90 ms), the clock ticking every 16 ms; returns the time after */
static uint32_t hold(boost_bar *b, int dir, uint32_t t, uint32_t ms, int where, int *did)
{
	uint32_t next = t + 300, end = t + ms;

	*did |= boost_key(b, dir, false, where, t);
	for (; t < end; t += 16) {
		if (t >= next) { *did |= boost_key(b, dir, true, where, t); next += 90; }
		*did |= boost_tick(b, dir > 0, where, t);
	}
	boost_release(b, t);
	*did |= boost_tick(b, false, where, t);
	return t;
}

static int tap(boost_bar *b, int dir, uint32_t t, int where)
{
	int did = boost_key(b, dir, false, where, t);

	boost_release(b, t + 40);
	return did | boost_tick(b, false, where, t + 40);
}

int main(void)
{
	boost_bar b;
	osdbar_look l;
	int did = 0;
	uint32_t t;

	/* A hold from 15: the top at 0.57 s, open a second later */
	boost_init(&b, 15, 20, BOOST_VOL_CELLS, 0);
	t = hold(&b, +1, 1000, 1500, BOOST_OPEN, &did);
	ck(b.level == 20 && !b.open, "a hold of 1.5 s from 15 reaches the top and has not opened yet");
	did = 0;
	boost_init(&b, 15, 20, BOOST_VOL_CELLS, 0);
	t = hold(&b, +1, 1000, 1650, BOOST_OPEN, &did);
	ck(b.open && b.cells == 1, "held 1 s on the top (0.57 s to get there), it opens with one cell filled");
	ck(did & BOOST_OPENED, "and says it opened, for the rumble");
	ck(boost_db(&b) == BOOST_DB_CELL && BOOST_DB_CELL == 3, "one cell is 3 dB");

	/* the key still held stops at the first cell */
	did = 0;
	boost_init(&b, 15, 20, BOOST_VOL_CELLS, 0);
	t = hold(&b, +1, 1000, 4000, BOOST_OPEN, &did);
	ck(b.open && b.cells == 1, "held on past the opening, it stays at one cell");
	tap(&b, +1, t + 100, BOOST_OPEN);
	tap(&b, +1, t + 200, BOOST_OPEN);
	ck(b.cells == 3, "each press after that fills one more");
	for (int i = 0; i < 6; i++) tap(&b, +1, t + 300 + i * 100, BOOST_OPEN);
	ck(b.cells == BOOST_VOL_CELLS && boost_db(&b) == 18, "it stops at six cells, +18 dB");
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, t + 900, &l);
	ck(l.push > 0, "and a press on the full boost pushes the end");

	/* three presses on the top, each within the gap */
	boost_init(&b, 19, 20, BOOST_VOL_CELLS, 0);
	tap(&b, +1, 1000, BOOST_OPEN);
	ck(b.level == 20 && b.taps == 0, "the press that reaches the top is not one on it");
	tap(&b, +1, 1500, BOOST_OPEN);
	ck(b.taps == 1 && near(boost_charge(&b, 1500 + 200), 1.0f / 3), "a press on the top charges a third");
	tap(&b, +1, 2300, BOOST_OPEN);
	ck(b.taps == 2 && !b.open, "a second within 1 s, two thirds");
	did = tap(&b, +1, 3200, BOOST_OPEN);
	ck(b.open && b.cells == 1 && (did & BOOST_OPENED), "the third within 1 s opens it");

	/* presses too far apart start again */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
	tap(&b, +1, 1000, BOOST_OPEN);
	tap(&b, +1, 2100, BOOST_OPEN);
	tap(&b, +1, 3200, BOOST_OPEN);
	tap(&b, +1, 4300, BOOST_OPEN);
	ck(!b.open && b.taps == 1, "presses 1.1 s apart never open it");

	/* the presses' charge drains after the gap, linearly, as a hold fills */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
	tap(&b, +1, 1000, BOOST_OPEN);
	tap(&b, +1, 1500, BOOST_OPEN);
	ck(near(boost_charge(&b, 2400), 2.0f / 3), "two presses hold two thirds until the gap");
	boost_tick(&b, false, BOOST_OPEN, 2501);
	ck(near(boost_charge(&b, 2501 + 333), 1.0f / 3), "then it drains a third in a third of a second");
	ck(near(boost_charge(&b, 2501 + 667), 0), "and is empty after two thirds of one");

	/* a hold let go early drains at the speed it filled */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
	boost_key(&b, +1, false, BOOST_OPEN, 1000);
	boost_tick(&b, true, BOOST_OPEN, 1000);
	ck(near(boost_charge(&b, 1000 + DS_MS_QUICK), 1.0f / 3), "a held press on the top is a press first");
	boost_tick(&b, true, BOOST_OPEN, 1600);
	ck(near(boost_charge(&b, 1600), 1.0f / 3 + 2.0f / 3 * 0.6f), "then the hold fills the rest over a second");
	boost_release(&b, 1600);
	ck(near(boost_charge(&b, 1900), 1.0f / 3 + 2.0f / 3 * 0.3f), "let go, it drains as fast as it filled");
	ck(near(boost_charge(&b, 2200), 1.0f / 3), "back to the press's third");
	ck(!b.open, "and nothing opened");

	/* going down: the cells empty, wait at the top, then fold */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 3);
	ck(b.open && b.cells == 3, "a boost kept from before opens at once");
	tap(&b, -1, 1000, BOOST_OPEN);
	tap(&b, -1, 1100, BOOST_OPEN);
	tap(&b, -1, 1200, BOOST_OPEN);
	ck(b.open && b.cells == 0 && b.level == 20, "three presses down empty it; it waits at the top");
	did = tap(&b, -1, 1300, BOOST_OPEN);
	ck(!b.open && b.level == 19 && (did & BOOST_LEVEL), "the next goes under the top and folds it");
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 1300 + 40, &l);
	ck(l.grow > 0 && l.morph == 1, "folding, the cells go back in at a cell's size");
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 1300 + 400, &l);
	ck(l.grow == 0 && l.ncells == BOOST_VOL_CELLS, "folded, the pill is back to its own width");

	/* an empty boost closes with the bar, a filled one stays */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 1);
	tap(&b, -1, 1000, BOOST_OPEN);
	boost_bar_gone(&b);
	ck(!b.open, "an empty boost closes with the bar");
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 2);
	boost_bar_gone(&b);
	ck(b.open && b.cells == 2, "a filled one stays");

	/* MP4's lock screen: never opens, but an open one fills and empties */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
	did = 0;
	hold(&b, +1, 1000, 3000, BOOST_FILL, &did);
	for (int i = 0; i < 3; i++) tap(&b, +1, 5000 + i * 200, BOOST_FILL);
	ck(!b.open, "on the lock screen neither a hold nor presses open it");
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 2);
	tap(&b, +1, 1000, BOOST_FILL);
	ck(b.cells == 3, "an open one still fills there");

	/* the menus: the bar as it was; a press under the top folds a kept boost */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 2);
	tap(&b, +1, 1000, BOOST_HIDE);
	ck(b.cells == 2, "in the menus a press at the top changes nothing");
	boost_look(&b, OSDBAR_VOLUME, BOOST_HIDE, 1100, &l);
	ck(l.ncells == 0 && l.level == 20, "and the bar shows no boost cells");
	did = tap(&b, -1, 1200, BOOST_HIDE);
	ck(!b.open && b.level == 19 && (did & BOOST_GAIN), "a press down goes under the top and closes the kept boost");
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
	hold(&b, +1, 1000, 3000, BOOST_HIDE, &did);
	ck(!b.open, "and nothing opens there");

	/* no boost for this bar: the top is the top */
	boost_init(&b, 20, 20, 0, 0);
	hold(&b, +1, 1000, 3000, BOOST_OPEN, &did);
	ck(!b.open, "a bar with no boost cells never opens");

	/* a level from elsewhere under the top closes it */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 4);
	boost_set_level(&b, 12);
	ck(!b.open && b.level == 12, "a level set under the top closes the boost");

	/* the look while it charges and opens */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
	boost_key(&b, +1, false, BOOST_OPEN, 1000);
	boost_tick(&b, true, BOOST_OPEN, 1300);
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 1300, &l);
	ck(l.morph == 0 && l.charge > 0.5f && l.grow == 0, "charging: the big cell fills, nothing grown yet");
	boost_tick(&b, true, BOOST_OPEN, 2000);
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 2000 + DS_MS_BOOST_OPEN / 2, &l);
	ck(l.morph > 0 && l.morph < 1 && l.grow > 0 && l.flash > 0 && l.charge == 0,
	   "opening: it settles, the pill grows, the rim flashes");
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 2000 + 1000, &l);
	ck(l.morph == 1 && l.grow == 1 && l.flash == 0 && l.fill[0] == 1, "open: one cell, at rest");
	ck(!boost_moving(&b, 2000 + 1000) || b.holding, "and nothing moves");

	/* the mark follows the level in quick */
	boost_init(&b, 10, 20, BOOST_VOL_CELLS, 0);
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 1000, &l);
	tap(&b, +1, 1000, BOOST_OPEN);
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 1000, &l);
	ck(near(l.mark, 0.5f), "the mark starts where it was");
	boost_look(&b, OSDBAR_VOLUME, BOOST_OPEN, 1000 + DS_MS_QUICK, &l);
	ck(near(l.mark, 11.0f / 20), "and is at the new level after quick");

	/* brightness: three lift steps */
	boost_init(&b, 11, 11, BOOST_BRIGHT_CELLS, 0);
	for (int i = 0; i < 3; i++) tap(&b, +1, 1000 + i * 300, BOOST_OPEN);
	for (int i = 0; i < 5; i++) tap(&b, +1, 2000 + i * 300, BOOST_OPEN);
	ck(b.open && boost_lift(&b) == BOOST_BRIGHT_CELLS, "brightness opens the same way and stops at three steps");

	/* ---- the motor's tap (boost_tap) ---- */

	/* step by step to the top: a tap on the step that lands there, none before */
	{
		int taps = 0, steps_tapped = -1;

		boost_init(&b, 15, 20, BOOST_VOL_CELLS, 0);
		for (int i = 0; i < 5; i++) {
			did = tap(&b, +1, 1000 + i * 1500, BOOST_OPEN);
			if (boost_tap(did)) { taps++; steps_tapped = b.level; }
		}
		ck(taps == 1 && steps_tapped == 20 && (did & BOOST_TOP), "a tap the moment a step lands on the top, none under it");
		for (int i = 0; i < 2; i++) {
			did = tap(&b, +1, 9000 + i * 1500, BOOST_OPEN);
			ck(!boost_tap(did) && !(did & BOOST_TOP), "no tap for a press while already at the top");
		}
		ck(!b.open, "  ...(presses 1.5 s apart open nothing)");
	}

	/* three presses from under the top: the landing one taps, the charge
	 * does not, the opening taps again */
	{
		int seen[4];

		boost_init(&b, 19, 20, BOOST_VOL_CELLS, 0);
		for (int i = 0; i < 4; i++) seen[i] = tap(&b, +1, 1000 + i * 400, BOOST_OPEN);
		ck(boost_tap(seen[0]) && (seen[0] & BOOST_TOP), "presses: the one that reaches the top taps");
		ck(!boost_tap(seen[1]) && !boost_tap(seen[2]), "  ...the first two on the top charge with no tap");
		ck(boost_tap(seen[3]) && (seen[3] & BOOST_OPENED) && !(seen[3] & BOOST_TOP),
		   "  ...the third on the top opens it with its tap");
		did = tap(&b, +1, 3000, BOOST_OPEN);
		ck(!boost_tap(did) && (did & BOOST_GAIN), "a cell filled after it: no tap");
		did = tap(&b, -1, 3200, BOOST_OPEN);
		ck(!boost_tap(did), "a cell emptied: no tap");
	}

	/* a hold from under the top: a tap on reaching it, none while it
	 * charges, one as it opens, the key still held nothing more */
	{
		uint32_t t2, next = 1000 + 300;
		int taps = 0, top_at = -1, open_at = -1;

		boost_init(&b, 18, 20, BOOST_VOL_CELLS, 0);
		did = boost_key(&b, +1, false, BOOST_OPEN, 1000);
		if (boost_tap(did)) taps++;
		for (t2 = 1000; t2 < 1000 + 4000; t2 += 16) {
			int d = 0;

			if (t2 >= next) { d |= boost_key(&b, +1, true, BOOST_OPEN, t2); next += 90; }
			d |= boost_tick(&b, true, BOOST_OPEN, t2);
			if (boost_tap(d)) {
				taps++;
				if (d & BOOST_TOP) top_at = (int)t2;
				if (d & BOOST_OPENED) open_at = (int)t2;
			}
		}
		ck(taps == 2 && top_at > 0 && open_at > top_at, "a hold: one tap on reaching the top, one as it opens, two in all");
		ck(open_at - top_at >= BOOST_HOLD_MS - 16 && open_at - top_at <= BOOST_HOLD_MS + 16,
		   "  ...the second a hold-boost (1 s) after the first, none while it charges");
	}

	/* where nothing opens, the top still taps; a bar with no boost too; the
	 * brightness the same */
	boost_init(&b, 19, 20, BOOST_VOL_CELLS, 0);
	did = tap(&b, +1, 1000, BOOST_HIDE);
	ck(boost_tap(did), "in the menus (BOOST_HIDE) the top taps too");
	did = 0;
	hold(&b, +1, 2000, 3000, BOOST_HIDE, &did);
	ck(!boost_tap(did), "  ...and a hold there, where nothing opens, taps no more");
	boost_init(&b, 19, 20, BOOST_VOL_CELLS, 0);
	did = tap(&b, +1, 1000, BOOST_FILL);
	ck(boost_tap(did), "on MP4's lock screen (BOOST_FILL) the top taps too");
	boost_init(&b, 19, 20, 0, 0);
	ck(boost_tap(tap(&b, +1, 1000, BOOST_OPEN)), "a bar with no boost cells taps at its top");
	boost_init(&b, 10, 11, BOOST_BRIGHT_CELLS, 0);
	ck(boost_tap(tap(&b, +1, 1000, BOOST_OPEN)), "the brightness taps at its top as the volume does");
	ck(!boost_tap(tap(&b, +1, 2500, BOOST_OPEN)), "  ...and not again for a press while it is there");
	for (int i = 0; i < 3; i++) did = tap(&b, +1, 4000 + i * 300, BOOST_OPEN);
	ck(b.open && boost_tap(did) && (did & BOOST_OPENED), "  ...and as its boost opens");
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
	did = tap(&b, -1, 1000, BOOST_OPEN);
	did |= tap(&b, +1, 2500, BOOST_OPEN);
	ck(boost_tap(did) && b.level == 20, "down from the top and back up: it lands on the top again, a tap");

	/* ---- the pop (boost_pops, boost_pop_db, boost_pop_scale) ---- */

	/* every step of the volume pops, at the level it reached */
	{
		int pops = 0, at[24], n = 0;

		boost_init(&b, 0, 20, BOOST_VOL_CELLS, 0);
		did = tap(&b, -1, 1000, BOOST_OPEN);
		ck(!boost_pops(OSDBAR_VOLUME, &b, did), "a press down at 0 moves nothing: no pop");
		for (int i = 0; i < 20; i++) {
			did = tap(&b, +1, 2000 + i * 1500, BOOST_OPEN);
			if (boost_pops(OSDBAR_VOLUME, &b, did)) { pops++; at[n++] = b.level; }
		}
		ck(pops == 20 && at[0] == 1 && at[19] == 20, "each step up pops once, at the level it reached (1 to 20)");
		ck(boost_pop_db(&b, BOOST_OPEN) == 0, "  ...under the boost, with no gain");
		did = tap(&b, +1, 40000, BOOST_OPEN);
		ck(!boost_pops(OSDBAR_VOLUME, &b, did), "a press on the top that only charges: no pop");
		pops = 0;
		for (int i = 0; i < 20; i++) {
			did = tap(&b, -1, 50000 + i * 1500, BOOST_OPEN);
			pops += boost_pops(OSDBAR_VOLUME, &b, did);
		}
		ck(b.level == 0 && pops == 19 && !boost_pops(OSDBAR_VOLUME, &b, did),
		   "each step down pops at its level, but the one to 0: silence, no pop");
	}

	/* into the boost: each cell pops 3 dB louder than the last */
	{
		int dbs[BOOST_VOL_CELLS + 1], n = 0;

		boost_init(&b, 20, 20, BOOST_VOL_CELLS, 0);
		for (int i = 0; i < BOOST_TAPS; i++) did = tap(&b, +1, 1000 + i * 300, BOOST_OPEN);
		ck(boost_pops(OSDBAR_VOLUME, &b, did), "the press that opens the boost pops");
		dbs[n++] = boost_pop_db(&b, BOOST_OPEN);
		for (int i = 1; i < BOOST_VOL_CELLS; i++) {
			did = tap(&b, +1, 3000 + i * 300, BOOST_OPEN);
			if (boost_pops(OSDBAR_VOLUME, &b, did)) dbs[n++] = boost_pop_db(&b, BOOST_OPEN);
		}
		ck(n == BOOST_VOL_CELLS && dbs[0] == 3 && dbs[1] == 6 && dbs[5] == 18, "each cell filled pops, +3, +6 ... +18 dB");
		did = tap(&b, +1, 6000, BOOST_OPEN);
		ck(!boost_pops(OSDBAR_VOLUME, &b, did), "a press on the full boost: no pop");
		did = tap(&b, -1, 6500, BOOST_OPEN);
		ck(boost_pops(OSDBAR_VOLUME, &b, did) && boost_pop_db(&b, BOOST_OPEN) == 15, "a cell emptied pops at +15 dB");
	}

	/* a hold: a pop each step on the way, one at the opening, none while it charges */
	{
		uint32_t t2, next = 1300;
		int d0, pops, at_open = -1;

		boost_init(&b, 18, 20, BOOST_VOL_CELLS, 0);
		d0 = boost_key(&b, +1, false, BOOST_OPEN, 1000);
		pops = boost_pops(OSDBAR_VOLUME, &b, d0);
		for (t2 = 1000; t2 < 4000; t2 += 16) {
			int d = 0;

			if (t2 >= next) { d |= boost_key(&b, +1, true, BOOST_OPEN, t2); next += 90; }
			d |= boost_tick(&b, true, BOOST_OPEN, t2) & ~BOOST_LEVEL;
			if (boost_pops(OSDBAR_VOLUME, &b, d)) {
				pops++;
				if (d & BOOST_OPENED) at_open = boost_pop_db(&b, BOOST_OPEN);
			}
		}
		ck(pops == 3 && at_open == 3, "a hold from 18: a pop at 19, at 20, and at the opening at +3 dB; none while it charges");
	}

	/* the menus' (BOOST_HIDE): the pop never takes a boost there */
	boost_init(&b, 20, 20, BOOST_VOL_CELLS, 2);
	did = tap(&b, +1, 1000, BOOST_HIDE);
	ck(!boost_pops(OSDBAR_VOLUME, &b, did), "in the menus a press at the top moves nothing: no pop");
	ck(boost_pop_db(&b, BOOST_HIDE) == 0 && boost_pop_db(&b, BOOST_OPEN) == 6,
	   "a kept boost is heard in what plays (+6 dB) but not in the menus' pop (0 dB)");
	did = tap(&b, -1, 1200, BOOST_HIDE);
	ck(boost_pops(OSDBAR_VOLUME, &b, did) && b.level == 19 && boost_pop_db(&b, BOOST_HIDE) == 0,
	   "  ...a press down there folds it and pops at 19, no gain");

	/* never the brightness */
	boost_init(&b, 5, 11, BOOST_BRIGHT_CELLS, 0);
	did = tap(&b, +1, 1000, BOOST_OPEN);
	ck((did & BOOST_LEVEL) && !boost_pops(OSDBAR_BRIGHT, &b, did), "a brightness step never pops");
	boost_init(&b, 11, 11, BOOST_BRIGHT_CELLS, 0);
	for (int i = 0; i < BOOST_TAPS; i++) did = tap(&b, +1, 1000 + i * 300, BOOST_OPEN);
	ck(b.open && !boost_pops(OSDBAR_BRIGHT, &b, did), "  ...nor its boost opening");

	/* the gain: 3 dB a cell on the sound's own level, held under the
	 * limiter's ceiling for a loud sound */
	ck(near(boost_pop_scale(0, 1776), 1.0f), "the pop's gain: none at 0 dB");
	ck(fabsf(boost_pop_scale(3, 1776) - 1.4125f) < 0.001f && fabsf(boost_pop_scale(18, 1776) - 7.943f) < 0.01f,
	   "  ...x1.41 at +3 dB, x7.94 at +18 dB for Wood's move (its peak 1776)");
	ck(boost_pop_scale(-4, 1776) == 1.0f, "  ...and none below 0");
	ck(fabsf(boost_pop_scale(18, 16000) * 16000 - BOOST_POP_CEIL) < 1.0f,
	   "  ...a sound too loud for the gain stops at the ceiling (-1 dB of full scale)");
	ck(fabsf(BOOST_POP_CEIL - 0.8913f * 32768.0f) < 0.5f, "  ...the ceiling the boost's limiter holds (eqdsp.h's EQ_LIM_T)");

	if (fails) { printf("boost: %d FAILED\n", fails); return 1; }
	printf("boost: ok\n");
	return 0;
}
