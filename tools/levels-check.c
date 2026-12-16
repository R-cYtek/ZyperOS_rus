/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's level keys (src/levels.c) as the screens call them, the
 * device, the database, MP4 and the port's file stubbed: what the volume
 * keys do to the boost past the top on each kind of screen, what the bar
 * shows of it, and the gain MP4 is told.
 *
 * The case it holds: music or a video's sound from MP4 heard behind the home
 * (or a shelf, a menu, the in-game menu: every launcher screen but MP4's own
 * says BOOST_HIDE). There the boost is MP4's, as on its own screens - the
 * bar shows the cells, a hold or three presses on the top open them, VOL-
 * empties one before the level moves, and each cell reaches MP4 - where the
 * home showed the bar with no cells and a press down closed the whole boost
 * and took a step too (2026-11-20, on 1.1.0-rc.3: something playing with the
 * software boost keeps that boost in reach from the home). With nothing heard, the menus' own: the bar as it
 * was, nothing opens, a press under the top folds a kept boost. MP4's lock
 * screen never opens one, heard or not.
 *
 * And the two beside it (the same day): the in-game menu over a paused game
 * is the game's place, so VOL- there empties one cell, as in the game, where
 * it threw the game's whole boost away in one press; and MP4 behind a
 * running game hears each step of the game's boost at once
 * (levels_game_boost, from Diatom's LEVEL lines: tools/resident-check.c),
 * not when the game pauses or ends.
 *
 * And what a step is felt and heard as on the launcher's screens (src/boost.h,
 * 2026-12-15): the motor's tap as a step lands on the top and as the boost
 * opens, at Rumble's level and none at Off, and never for a press while
 * already at the top; each volume step's pop (uisound_pop) at the level
 * it reached, after the device has it, with the boost's gain where what
 * plays takes it and none in the menus with nothing heard, none at 0 and
 * none for the brightness.
 *
 *   levels-check     checks
 *
 * SDL's headers for platform.h's types; nothing of SDL is called. */
#include "../src/levels.h"

#include "../src/db.h"
#include "../src/eq.h"
#include "../src/keyrepeat.h"
#include "../src/mp4c.h"
#include "../src/rumble.h"
#include "../src/uisound.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void ck(int cond, const char *what)
{
	printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond) fails++;
}

/* ---- the neighbours, stubbed ------------------------------------------- */

static unsigned clock_ms = 1000;
static int vol = PLAT_VOL_MAX, bri = PLAT_BRIGHT_MAX;
static int kept_boost[2];          /* volume_boost, brightness_boost */
static int mp4_gain = -1, port_gain = -1, lift = -1, buzzes;
static int buzz_ms;                /* the last buzz's length */
static float buzz_scale;           /* and its strength */
/* The pops (uisound_pop): how many, and each one's gain and the volume
 * the device had as it was asked for */
static int pops, pop_db[64], pop_vol[64];
static bool heard;                 /* MP4 playing, or asked to */

unsigned plat_now_ms(void) { return clock_ms; }

/* platform.c's, on this clock */
bool in_repeat(in_state *st, in_button b)
{
	if (st->pressed[b]) return true;
	if (!st->down[b]) return false;
	if (clock_ms - st->down_since[b] < REPEAT_DELAY_MS) return false;
	if (clock_ms - st->last_repeat[b] < REPEAT_RATE_MS) return false;
	st->last_repeat[b] = clock_ms;
	return true;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int  plat_volume_get(void) { return vol; }
int  plat_brightness_get(void) { return bri; }
void plat_volume_nudge(int delta) { vol = clampi(vol + delta, 0, PLAT_VOL_MAX); }
void plat_brightness_nudge(int delta) { bri = clampi(bri + delta, 0, PLAT_BRIGHT_MAX); }
void plat_osd_show(int kind, int val, int max) { (void)kind; (void)val; (void)max; }
void plat_brightness_lift(int l) { lift = l; }
static int vol_cells;              /* the profile's boost_vol_cells, 0 every handheld's */
int  plat_boost_vol_cells(void) { return vol_cells; }
bool plat_rumble_buzz(float scale, int ms) { buzz_scale = scale; buzz_ms = ms; buzzes++; return true; }
void uisound_pop(int db)
{
	if (pops < 64) { pop_db[pops] = db; pop_vol[pops] = vol; }
	pops++;
}

static int db_one;
db  *db_dev(void) { return (db *)&db_one; }
int  db_get_int(db *d, const char *key, int fallback)
{
	(void)d;
	return !strcmp(key, "volume_boost") ? kept_boost[0] : !strcmp(key, "brightness_boost") ? kept_boost[1]
	     : fallback;
}
bool db_set_int(db *d, const char *key, int val)
{
	(void)d;
	if (!strcmp(key, "volume_boost")) kept_boost[0] = val;
	else if (!strcmp(key, "brightness_boost")) kept_boost[1] = val;
	return true;
}

bool eq_share_gain(int db) { port_gain = db; return true; }
void mp4c_gain(int db) { mp4_gain = db; }
bool mp4c_heard(void) { return heard; }
static rumble_level rumble_now = RUMBLE_MEDIUM;
rumble_level rumble_menu(void) { return rumble_now; }
int rumble_level_pct(rumble_level l) { return l == RUMBLE_OFF ? 0 : 60; }

/* ---- a screen's frames -------------------------------------------------- */

static in_state in;

/* One pass of a screen's loop at `where`: the keys as they are now, then
 * 16 ms on, this frame's presses gone */
static void frame(int where)
{
	levels_keys(&in, where);
	memset(in.pressed, 0, sizeof in.pressed);
	clock_ms += 16;
}

static void idle(int where, unsigned ms)
{
	for (unsigned t = 0; t < ms; t += 16) frame(where);
}

static void down(in_button b)
{
	in.down[b] = in.pressed[b] = true;
	in.down_since[b] = clock_ms;
	in.last_repeat[b] = 0;
}

/* A press and its let-go, then 200 ms at that screen */
static void press(in_button b, int where)
{
	down(b);
	frame(where);
	in.down[b] = false;
	idle(where, 200);
}

/* Held `ms`, repeating as the launcher's keys do, then let go */
static void hold(in_button b, unsigned ms, int where)
{
	down(b);
	idle(where, ms);
	in.down[b] = false;
	idle(where, 200);
}

static osdbar_look look(void)
{
	osdbar_look l;

	levels_look(OSDBAR_VOLUME, &l);
	return l;
}

static int cells_shown(const osdbar_look *l)
{
	int n = 0;

	for (int i = 0; i < l->ncells; i++) n += l->fill[i] > 0.99f;
	return n;
}

/* A fresh start: the volume at `level`, `kept` cells kept from before */
static void start(int level, int kept)
{
	memset(&in, 0, sizeof in);
	clock_ms += 5000;
	vol = level;
	kept_boost[0] = kept;
	mp4_gain = port_gain = -1;
	buzzes = pops = 0;
	levels_game_paused(false);
	levels_init();
	idle(BOOST_HIDE, 100);
}

int main(void)
{
	osdbar_look l;

	/* MP4 heard behind the home, a boost of three cells set in the player */
	heard = true;
	start(PLAT_VOL_MAX, 3);
	ck(mp4_gain == 3 * BOOST_DB_CELL && port_gain == 3 * BOOST_DB_CELL, "MP4 heard on the home: the boost set while playing stays, 3 cells told");
	l = look();
	ck(l.ncells == BOOST_VOL_CELLS && cells_shown(&l) == 3,
	   "the home's bar shows the boost cells, three filled");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX && levels_boost(OSDBAR_VOLUME) == 2,
	   "VOL- on the home empties one cell, the level stays at the top");
	ck(mp4_gain == 2 * BOOST_DB_CELL && port_gain == 2 * BOOST_DB_CELL && kept_boost[0] == 2, "and MP4 is told 2 cells, the two kept");
	press(IN_VOLUP, BOOST_HIDE);
	press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 4 && mp4_gain == 4 * BOOST_DB_CELL, "VOL+ on the home fills the next cells, 4 cells to MP4");
	for (int i = 0; i < 4; i++) press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX && levels_boost(OSDBAR_VOLUME) == 0 && mp4_gain == 0,
	   "four presses down empty it; it waits at the top, MP4 back to 0 dB");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX - 1, "the next press goes under the top");

	/* opened on the home, the player's way */
	start(PLAT_VOL_MAX, 0);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && mp4_gain == 1 * BOOST_DB_CELL && buzzes == 1,
	   "three presses on the top of the home open it, 1 cell to MP4, the rumble felt");
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, BOOST_HOLD_MS + 100, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && mp4_gain == 1 * BOOST_DB_CELL, "VOL+ held a second on the top of the home opens it");
	press(IN_VOLUP, BOOST_HIDE);
	ck(kept_boost[0] == 2, "a cell filled on the home is kept like the level");

	/* from the player to the home with the bar still up: the same cells */
	start(PLAT_VOL_MAX, 2);
	press(IN_VOLUP, BOOST_OPEN);
	l = look();
	ck(cells_shown(&l) == 3, "Now Playing's press fills a third cell");
	frame(BOOST_HIDE);
	l = look();
	ck(cells_shown(&l) == 3, "back on the home, the bar keeps them");

	/* MP4's lock screen never opens one, heard or not */
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, 3000, BOOST_FILL);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_FILL);
	ck(levels_boost(OSDBAR_VOLUME) == 0 && mp4_gain == 0, "MP4's lock screen still never opens one");

	/* nothing heard (MP4 paused or stopped: the menu music's again): the
	 * menus' own, as before */
	heard = false;
	start(PLAT_VOL_MAX, 3);
	l = look();
	ck(l.ncells == 0, "nothing heard: the home's bar is the bar as it was");
	press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 3, "a press at the top changes nothing");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX - 1 && levels_boost(OSDBAR_VOLUME) == 0 && mp4_gain == 0 && kept_boost[0] == 0,
	   "a press down goes under the top and folds the kept boost");
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, 3000, BOOST_HIDE);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 0, "and nothing opens there");

	/* MP4's own screens open it heard or not, as before */
	start(PLAT_VOL_MAX, 0);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_OPEN);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && mp4_gain == 1 * BOOST_DB_CELL, "MP4's own screens open it with nothing heard");

	/* the in-game menu over a paused game, nothing heard: the game's place */
	heard = false;
	start(PLAT_VOL_MAX, 0);
	levels_from_game(OSDBAR_VOLUME, PLAT_VOL_MAX, 3);   /* PAUSED: the game's three cells */
	levels_game_paused(true);
	idle(BOOST_HIDE, 100);
	l = look();
	ck(cells_shown(&l) == 3, "the in-game menu's bar shows the game's three cells");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX && levels_boost(OSDBAR_VOLUME) == 2,
	   "VOL- in the in-game menu empties one cell, as in the game; the level stays at the top");
	ck(kept_boost[0] == 2 && mp4_gain == 2 * BOOST_DB_CELL, "  ...two kept, the two RESUME hands the game (levels_boost)");
	press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 3, "VOL+ there fills one again");
	start(PLAT_VOL_MAX, 0);
	levels_game_paused(true);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1, "three presses on the top of the in-game menu open it");
	levels_game_paused(false);
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX - 1 && levels_boost(OSDBAR_VOLUME) == 0,
	   "the game over, the home with nothing heard is the menus' own again");

	/* MP4 behind a running game: each step of its boost said to MP4 at once */
	heard = true;
	start(PLAT_VOL_MAX, 0);
	levels_game_boost(OSDBAR_VOLUME, 1);
	ck(mp4_gain == 1 * BOOST_DB_CELL, "a game's hold opens its boost: MP4 at 1 cell at once");
	levels_game_boost(OSDBAR_VOLUME, 2);
	levels_game_boost(OSDBAR_VOLUME, 3);
	ck(mp4_gain == 3 * BOOST_DB_CELL, "each press in the game: 2 cells, then 3");
	levels_game_boost(OSDBAR_VOLUME, 2);
	ck(mp4_gain == 2 * BOOST_DB_CELL, "VOL- in the game: 2 cells");
	ck(kept_boost[0] == 0 && levels_boost(OSDBAR_VOLUME) == 0 && port_gain == 0,
	   "  ...nothing kept and the ports' file left until the game pauses or ends");
	levels_game_boost(OSDBAR_BRIGHT, 2);
	ck(mp4_gain == 2 * BOOST_DB_CELL, "the brightness's is Diatom's own: MP4 not told");
	levels_from_game(OSDBAR_VOLUME, PLAT_VOL_MAX, 2);
	ck(kept_boost[0] == 2 && mp4_gain == 2 * BOOST_DB_CELL && port_gain == 2 * BOOST_DB_CELL, "the end hands the two back: kept, the same gain");

	/* A profile with four volume cells (the R36S's): four open and no more,
	 * six kept from before come back as four, a game's six reach MP4 as
	 * four, and the brightness keeps its three */
	vol_cells = 4;
	heard = true;
	start(PLAT_VOL_MAX, 6);
	ck(levels_boost(OSDBAR_VOLUME) == 4 && mp4_gain == 4 * BOOST_DB_CELL,
	   "four cells: six kept come back as four, MP4 at 12 dB");
	for (int i = 0; i < 4; i++) press(IN_VOLUP, BOOST_OPEN);
	ck(levels_boost(OSDBAR_VOLUME) == 4 && mp4_gain == 4 * BOOST_DB_CELL, "four cells: VOL+ on four fills no fifth");
	levels_look(OSDBAR_VOLUME, &l);
	ck(l.ncells == 4, "four cells: the bar draws four");
	levels_game_boost(OSDBAR_VOLUME, 6);
	ck(mp4_gain == 4 * BOOST_DB_CELL, "four cells: a game's six reach MP4 as four");
	levels_look(OSDBAR_BRIGHT, &l);
	ck(l.ncells == BOOST_BRIGHT_CELLS || l.ncells == 0, "four cells: the brightness's own three");
	vol_cells = 0;

	/* ---- the tap and the pop (src/boost.h's boost_tap, boost_pops) ---- */

	/* on the home with nothing heard: a pop each step at the level the
	 * device has by then, a tap on the step that lands on the top */
	heard = false;
	start(PLAT_VOL_MAX - 3, 0);
	for (int i = 0; i < 3; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(pops == 3 && pop_vol[0] == PLAT_VOL_MAX - 2 && pop_vol[2] == PLAT_VOL_MAX,
	   "three steps up on the home: three pops, each at the level the device has by then");
	ck(pop_db[0] == 0 && pop_db[2] == 0, "  ...with no gain: nothing heard, the menus' sounds are never boosted");
	ck(buzzes == 1 && buzz_ms == DS_MS_ARM_TAP && buzz_scale > 0.59f && buzz_scale < 0.61f,
	   "  ...and one tap, on the step that lands on the top: the arm-tap at Rumble's level");
	for (int i = 0; i < 3; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(pops == 3 && buzzes == 1, "presses while already at the top: no pop, no tap");
	hold(IN_VOLUP, 2000, BOOST_HIDE);
	ck(pops == 3 && buzzes == 1, "  ...nor a key held there");
	press(IN_VOLDN, BOOST_HIDE);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 2 && pops == 5, "down and up again: it lands on the top again, a tap; a pop each step");

	/* to 0: a pop on the way, none at 0 */
	start(2, 0);
	press(IN_VOLDN, BOOST_HIDE);
	press(IN_VOLDN, BOOST_HIDE);
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == 0 && pops == 1 && pop_vol[0] == 1, "down to 0: a pop at 1, none at 0 (silence) or for a press there");

	/* MP4 heard: the top taps, the opening taps, each cell pops 3 dB louder */
	heard = true;
	start(PLAT_VOL_MAX - 1, 0);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 1 && pops == 1 && pop_db[0] == 0, "MP4 heard: the step to the top taps and pops with no gain");
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && buzzes == 2 && pops == 2 && pop_db[1] == BOOST_DB_CELL,
	   "  ...two presses on the top charge with neither; the third opens it: a tap and a pop at +3 dB");
	press(IN_VOLUP, BOOST_HIDE);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 2 && pops == 4 && pop_db[3] == 3 * BOOST_DB_CELL, "  ...each cell after it pops, +9 dB at the third, with no tap");
	press(IN_VOLDN, BOOST_HIDE);
	ck(pops == 5 && pop_db[4] == 2 * BOOST_DB_CELL, "  ...a cell emptied pops at +6 dB");
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, BOOST_HOLD_MS + 100, BOOST_OPEN);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && buzzes == 1 && pops == 1 && pop_db[0] == BOOST_DB_CELL,
	   "VOL+ held a second on the top opens it: one tap, one pop at +3 dB");

	/* a kept boost in the menus with nothing heard: no gain in the pop */
	heard = false;
	start(PLAT_VOL_MAX, 3);
	press(IN_VOLDN, BOOST_HIDE);
	ck(pops == 1 && pop_db[0] == 0 && pop_vol[0] == PLAT_VOL_MAX - 1,
	   "a kept boost folded in the menus: the pop at the step below, no gain");

	/* Rumble Off: no tap; the pop is not the motor's */
	rumble_now = RUMBLE_OFF;
	start(PLAT_VOL_MAX - 1, 0);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 0 && pops == 1, "Rumble Off: no tap at the top, the pop still");
	rumble_now = RUMBLE_MEDIUM;

	/* never the brightness's pop; its top taps */
	start(PLAT_VOL_MAX, 0);
	bri = PLAT_BRIGHT_MAX - 1;
	levels_init();
	press(IN_BRIGHTUP, BOOST_HIDE);
	ck(bri == PLAT_BRIGHT_MAX && pops == 0 && buzzes == 1, "the brightness's step to its top: a tap, no pop");
	press(IN_BRIGHTDN, BOOST_HIDE);
	ck(pops == 0, "  ...its steps never pop");

	if (fails) { printf("levels: %d FAILED\n", fails); return 1; }
	printf("levels: ok\n");
	return 0;
}
