/* SPDX-License-Identifier: GPL-3.0-only */
/* The hotkeys' rules (src/hotkeys.h) and what is kept for them
 * (src/hkstore.h): ZyperOS's own four and the Microphone, a key set, the
 * swap that loses no hotkey, what is stored and read back, Diatom's RUN
 * form, and the three scopes a game falls back through.
 *
 *     make check-hotkeys
 *
 * No SDL; a temporary library database. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/db.h"
#include "../src/hkstore.h"
#include "../src/hotkeys.h"
#include "../src/menukeys.h"

static int fails;

static void ck(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok) fails++;
}

static void merge(void);

static void rules(void)
{
	hk_table t, u;
	char s[200];

	printf("the rules\n");
	hk_default(&t);
	ck(t.key[HK_SAVE] == HK_R1 && t.key[HK_LOAD] == HK_L1 && t.key[HK_FFWD] == HK_R2 &&
	   t.key[HK_REWIND] == HK_L2 && t.key[HK_MIC] == HK_Y && t.key[HK_RESET] == HK_NONE &&
	   t.key[HK_QUIT] == HK_NONE && t.key[HK_FASTER] == HK_NONE && t.key[HK_SLOWER] == HK_NONE,
	   "ZyperOS's own: the shoulders' four, the Microphone on Y, the rest None");
	hk_store(&t, s, sizeof s);
	ck(s[0] == '\0', "ZyperOS's own is stored as nothing");
	hk_run(&t, s, sizeof s);
	ck(!strcmp(s, "save:r1,load:l1,ffwd:r2,mic:y,rewind:l2"), "Diatom's form of ZyperOS's own");
	hk_set(&t, HK_RESET, HK_X);
	ck(t.key[HK_RESET] == HK_X && hk_act_on(&t, HK_X, -1) == HK_RESET, "Reset Game on X");
	hk_chord(&t, HK_RESET, s, sizeof s);
	ck(!strcmp(s, "SELECT+X"), "said SELECT+X");
	hk_chord(&t, HK_QUIT, s, sizeof s);
	ck(s[0] == '\0', "Quit None says nothing");
	/* a clash is a swap: Reset Game on R2 hands Fast Forward X */
	hk_swap(&t, HK_RESET, HK_R2);
	ck(t.key[HK_RESET] == HK_R2 && t.key[HK_FFWD] == HK_X, "the swap: Fast Forward takes Reset Game's X");
	/* from None: the other goes None */
	hk_swap(&t, HK_QUIT, HK_L2);
	ck(t.key[HK_QUIT] == HK_L2 && t.key[HK_REWIND] == HK_NONE, "from None: Rewind goes None");
	hk_store(&t, s, sizeof s);
	ck(!strcmp(s, "2;reset:r2,quit:l2,ffwd:x,rewind:none"), "stored as the pairs that differ");
	ck(hk_load(s, &u) && hk_equal(&t, &u), "and read back as it was");
	hk_run(&t, s, sizeof s);
	ck(!strcmp(s, "save:r1,load:l1,reset:r2,quit:l2,ffwd:x,mic:y"), "Diatom's form, None left out");
	ck(!hk_load("3;reset:y", &u) && !hk_load("1;reset:select", &u) && !hk_load("1;zoom:y", &u) &&
	   !hk_load("1;shot", &u), "another version, SELECT, an act or a pair it does not know: refused");
	hk_default(&t);
	ck(hk_equal(&u, &t), "and read as ZyperOS's own");
	/* a default's key given to another, its own pair unchanged: one chord */
	ck(hk_load("1;quit:r1", &u) && u.key[HK_QUIT] == HK_R1 && u.key[HK_SAVE] == HK_NONE,
	   "quit:r1 stored: Quick Save, whose R1 it is from the start, goes None");
	/* The game's own Screenshot of before 1.1.1, now MENU's chord alone:
	 * passed over, and found for the merge */
	hk_default(&t);
	ck(hk_load("1;shot:y,quit:x", &u) && u.key[HK_QUIT] == HK_X && hk_act_on(&u, HK_Y, -1) == HK_MIC,
	   "a stored Screenshot is passed over, the rest read, Y the Microphone's as from the start");
	ck(hk_load("1;shot:r1", &u) && hk_equal(&u, &t), "and takes no key from another");
	ck(hk_stored_shot("1;quit:x,shot:y") == HK_Y && hk_stored_shot("1;shot:none") == HK_NONE &&
	   hk_stored_shot("1;quit:x") == HK_NONE && hk_stored_shot("") == HK_NONE &&
	   hk_stored_shot(NULL) == HK_NONE && hk_stored_shot("2;shot:y") == HK_NONE,
	   "the stored Screenshot's key, found");
	for (int i = 0; i < HK_ACTS; i++) t.key[i] = HK_NONE;
	hk_run(&t, s, sizeof s);
	ck(!strcmp(s, "none"), "no hotkey at all: none");
}

/* Fast Forward (2026-11-23): SELECT+R2 from the start since Rewind
 * (2026-12-29), listed after it; its speed 2x from the start, kept per scope */
static void fastforward(void)
{
	hk_table t, u, back;
	char s[200];

	printf("fast forward\n");
	hk_default(&t);
	ck(t.key[HK_FFWD] == HK_R2 && t.ff == HK_FF_2 && !strcmp(hk_ff_word(t.ff), "2") &&
	   hk_ff_quarters(t.ff) == 8, "SELECT+R2 from the start, its speed 2x");
	ck(hk_order[2] == HK_REWIND && hk_order[3] == HK_FFWD && hk_order[4] == HK_FASTER &&
	   hk_order[5] == HK_SLOWER, "listed after Rewind, before the speed's steps");
	ck(hk_ff_quarters(HK_FF_15) == 6 && hk_ff_quarters(HK_FF_3) == 12 && hk_ff_quarters(HK_FF_MAX) == 0 &&
	   !strcmp(hk_ff_word(HK_FF_MAX), "max"), "1.5x, 3x and Max as SPEED says them");
	hk_set(&t, HK_FFWD, HK_X);
	t.ff = HK_FF_MAX;
	hk_store(&t, s, sizeof s);
	ck(!strcmp(s, "2;ffwd:x,ffspeed:max"), "stored: its key and its speed where they differ");
	ck(hk_load(s, &u) && hk_equal(&t, &u), "and read back as it was");
	hk_run(&t, s, sizeof s);
	ck(!strcmp(s, "save:r1,load:l1,ffwd:x,mic:y,rewind:l2"), "Diatom's keys: ffwd:x");
	hk_default(&t);
	t.ff = HK_FF_15;
	ck(!hk_equal(&t, &u) && (hk_default(&u), !hk_equal(&t, &u)), "its speed alone makes a table differ");
	hk_store(&t, s, sizeof s);
	ck(!strcmp(s, "2;ffspeed:1.5"), "its speed alone is stored alone");
	ck(!hk_load("1;ffspeed:4", &u) && !hk_load("1;ffspeed:", &u), "a speed it does not know: refused");
	ck(!t.ff_mute, "fast sound follows speed by default");
	t.ff_mute = true;
	hk_store(&t, s, sizeof s);
	ck(!strcmp(s, "2;ffspeed:1.5,ffmute:1") && hk_load(s, &u) && hk_equal(&t, &u),
	   "mute and speed survive together");
	ck(hk_load("1;ffspeed:1.5", &u) && !u.ff_mute && !hk_equal(&t, &u),
	   "an old speed entry still plays sound");
	ck(!hk_load("1;ffmute:2", &u), "a bad mute is refused");
	/* kept per scope, as the keys: Every Game's Max, a system falls back */
	hk_default(&t);
	t.ff = HK_FF_MAX;
	hks_put(HKS_EVERY, NULL, NULL, &t);
	ck(!hks_get(HKS_GAME, "GB", "p.gb", &u) && u.ff == HK_FF_MAX, "a game plays with Every Game's speed");
	u.ff = HK_FF_3;
	hks_put(HKS_SYSTEM, "GB", NULL, &u);
	ck(hks_get(HKS_GAME, "GB", "p.gb", &u) == false && u.ff == HK_FF_3, "and with its system's over it");
	hks_fallback(HKS_SYSTEM, "GB", NULL, &back);
	hks_put(HKS_SYSTEM, "GB", NULL, &back);
	ck(!db_has(db_lib(), "hotkeys.GB"), "set back to Every Game's: no key");
	hks_reset(HKS_EVERY, NULL, NULL);
}

/* The Microphone (1.1.2): held, a DS game hears a blow; SELECT+Y from the
 * start, a key no other hotkey and no MENU chord has from the start (the
 * defaults are the same on every handheld, and every handheld has Y),
 * listed last */
static void microphone(void)
{
	hk_table t, u;
	mk_table m;
	char s[200];
	int i;

	printf("the microphone\n");
	hk_default(&t);
	ck(t.key[HK_MIC] == HK_Y && !strcmp(hk_act_name(HK_MIC), "mic"), "SELECT+Y from the start, Diatom's mic");
	for (i = 0; i < HK_ACTS; i++)
		if (i != HK_MIC && t.key[i] == HK_Y) break;
	ck(i == HK_ACTS, "and Y no other hotkey's from the start");
	mk_default(&m);
	ck(mk_act_on(&m, HK_Y) < 0, "nor a MENU chord's");
	ck(hk_order[HK_ACTS - 1] == HK_MIC, "listed last");
	hk_chord(&t, HK_MIC, s, sizeof s);
	ck(!strcmp(s, "SELECT+Y"), "said SELECT+Y");
	/* A player's table from before, Y given to another: that one keeps it,
	 * and the Microphone goes None, as a default's key given to another
	 * leaves its first action */
	ck(hk_load("1;quit:y", &u) && u.key[HK_QUIT] == HK_Y && u.key[HK_MIC] == HK_NONE,
	   "a table from before with Quit on Y: Quit keeps it, the Microphone None");
	hk_store(&u, s, sizeof s);
	ck(!strcmp(s, "2;quit:y,mic:none"), "and kept so from then on");
	hk_run(&u, s, sizeof s);
	ck(!strcmp(s, "save:r1,load:l1,quit:y,ffwd:r2,rewind:l2"), "Diatom's keys: no mic");
	/* the swap, as any hotkey's */
	hk_default(&t);
	hk_swap(&t, HK_MIC, HK_R1);
	ck(t.key[HK_MIC] == HK_R1 && t.key[HK_SAVE] == HK_Y, "the swap: the Microphone on R1, Quick Save takes Y");
	hk_store(&t, s, sizeof s);
	ck(!strcmp(s, "2;save:y,mic:r1") && hk_load(s, &u) && hk_equal(&t, &u), "stored and read back");
	hk_default(&t);
	hk_set(&t, HK_MIC, HK_NONE);
	hk_store(&t, s, sizeof s);
	ck(!strcmp(s, "2;mic:none"), "None stored as mic:none");
	hk_run(&t, s, sizeof s);
	ck(!strcmp(s, "save:r1,load:l1,ffwd:r2,rewind:l2"), "and sent with no mic");
}

/* A table kept from before Rewind took L2 and R2 (2026-12-29): one that left
 * the speed's three alone takes today's keys with the rest as it was; one
 * that changed any keeps them all, and Rewind is None */
static void before(void)
{
	hk_table t, u;
	char s[200];

	printf("a table from before Rewind\n");
	hk_default(&t);
	ck(hk_load("1;", &u) && hk_equal(&t, &u), "nothing changed: today's keys");
	hk_set(&t, HK_QUIT, HK_X);
	t.ff = HK_FF_3;
	ck(hk_load("1;quit:x,ffspeed:3", &u) && hk_equal(&t, &u), "Quit on X, 3x: both kept, Rewind and Fast Forward today's");
	ck(hk_load("1;ffwd:x", &u) && u.key[HK_FFWD] == HK_X && u.key[HK_FASTER] == HK_R2 &&
	   u.key[HK_SLOWER] == HK_L2 && u.key[HK_REWIND] == HK_NONE,
	   "Fast Forward on X: the speed's three as the player had them, Rewind None");
	hk_store(&u, s, sizeof s);
	ck(!strcmp(s, "2;faster:r2,slower:l2,ffwd:x,rewind:none") && hk_load(s, &t) && hk_equal(&t, &u),
	   "kept so from then on, in today's form");
	ck(hk_load("1;faster:x,slower:none,reset:r2,quit:l2", &u) && u.key[HK_RESET] == HK_R2 &&
	   u.key[HK_QUIT] == HK_L2 && u.key[HK_FASTER] == HK_X && u.key[HK_REWIND] == HK_NONE,
	   "L2 and R2 given to others: theirs, no key taken from them");
	ck(hk_load("1;reset:r2", &u) && u.key[HK_RESET] == HK_R2 && u.key[HK_FASTER] == HK_NONE &&
	   u.key[HK_SLOWER] == HK_L2 && u.key[HK_REWIND] == HK_NONE, "R2 alone given: Slower keeps L2");
}

/* Rewind and Speed's half of the table: what is there from the start, what
 * is kept, and what Diatom is told */
static void speeds(void)
{
	static const char *const BAD[] = { "2;rwon:2", "2;rwsecs:20", "2;slow:2", "2;vhs:", "2;alone:yes" };
	hk_table t, u;
	char s[200];
	size_t i;

	printf("rewind and speed\n");
	hk_default(&t);
	ck(t.rewind == HK_RW_AUTO && hk_seconds(t.length) == 30 && hk_slow_quarters(t.slow) == 2 && t.vhs && t.alone == HK_RW_AUTO,
	   "from the start: Rewind by the system, 30 seconds, 1/2x, the tape's look, L2 and R2 alone by the system");
	ck(hk_rewinds(&t, true) && !hk_rewinds(&t, false), "Auto is the system's answer");
	hk_run_speed(&t, true, true, true, s, sizeof s);
	ck(!strcmp(s, "ffspeed=2\tslow=0.5\trewind=30\tvhs=1\trewsave=1\tlasttime=day\talone=l2r2"), "what an SNES game is told");
	hk_run_speed(&t, false, false, true, s, sizeof s);
	ck(!strcmp(s, "ffspeed=2\tslow=0.5\tvhs=1\talone=r2"), "a heavier system's: no rewind=, and only the button it has free");
	hk_run_speed(&t, false, false, false, s, sizeof s);
	ck(!strstr(s, "alone"), "and none for a game that plays with both");
	hk_default(&u);
	u.rewind = HK_RW_ON;
	u.length = HK_RL_60;
	u.slow = HK_SM_14;
	u.vhs = false;
	u.alone = HK_RW_OFF;
	u.ff_mute = true;
	ck(!hk_equal(&t, &u) && hk_keys_equal(&t, &u) && !hk_speed_equal(&t, &u), "each half told from the other");
	hk_store(&u, s, sizeof s);
	ck(!strcmp(s, "2;ffmute:1,rwon:1,rwsecs:60,slow:0.25,vhs:0,alone:0") && hk_load(s, &t) && hk_equal(&t, &u),
	   "all of it kept and read back");
	hk_run_speed(&u, false, true, true, s, sizeof s);
	ck(!strcmp(s, "ffspeed=2\tslow=0.25\tffmute=1\trewind=60"), "and told: On over the system's Off, no look, no L2 and R2 alone");
	u.alone = HK_RW_ON;
	hk_store(&u, s, sizeof s);
	ck(strstr(s, ",alone:1") && hk_load(s, &t) && t.alone == HK_RW_ON, "On kept beside Auto, and read back");
	u.alone = HK_RW_OFF;
	u.rewind = HK_RW_OFF;
	ck(!hk_rewinds(&u, true), "Off over the system's On");
	for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++) ck(!hk_load(BAD[i], &t), BAD[i]);
	/* The longest a table can be, held by what keeps it */
	for (i = 0; i < HK_ACTS; i++) u.key[i] = i < HK_KEYS ? (signed char)((i + 3) % HK_KEYS) : HK_NONE;
	u.ff = HK_FF_15;
	{
		char all[HK_STORE_MAX], more[HK_STORE_MAX * 2];

		hk_store(&u, all, sizeof all);
		hk_store(&u, more, sizeof more);
		ck(!strcmp(all, more), "a table with everything changed fits what keeps it");
	}
}

static void scopes(void)
{
	hk_table t, back, def;
	char v[200];

	printf("the scopes\n");
	hk_default(&def);
	ck(!hks_get(HKS_GAME, "NES", "a.nes", &t) && hk_equal(&t, &def), "nothing kept: ZyperOS's own");
	hk_set(&t, HK_RESET, HK_Y);
	hks_put(HKS_EVERY, NULL, NULL, &t);
	ck(db_get_str(db_lib(), "hotkeys2", v, sizeof v, NULL) && !strcmp(v, "2;reset:y"), "Every Game kept");
	ck(db_get_str(db_lib(), "hotkeys", v, sizeof v, NULL) && !strcmp(v, "1;reset:y"), "and as an older release reads it");
	ck(!hks_get(HKS_GAME, "NES", "a.nes", &t) && t.key[HK_RESET] == HK_Y, "a game falls back to it");
	hk_set(&t, HK_SHADER, HK_X);
	hks_put(HKS_SYSTEM, "NES", NULL, &t);
	ck(db_get_str(db_lib(), "hotkeys.NES", v, sizeof v, NULL), "the system's kept");
	ck(hks_get(HKS_SYSTEM, "NES", NULL, &t) && t.key[HK_SHADER] == HK_X && t.key[HK_RESET] == HK_Y,
	   "the system's: its own");
	ck(!hks_get(HKS_GAME, "NES", "a.nes", &t) && t.key[HK_SHADER] == HK_X, "a game of it: the system's");
	ck(!hks_get(HKS_GAME, "SNES", "b.sfc", &t) && t.key[HK_SHADER] == HK_NONE && t.key[HK_RESET] == HK_Y,
	   "another system's game: Every Game's");
	/* This Game: copied at its first change, deleted when back to the system's */
	hks_get(HKS_GAME, "NES", "a.nes", &t);
	hk_set(&t, HK_QUIT, HK_START);
	hks_put(HKS_GAME, "NES", "a.nes", &t);
	ck(hks_get(HKS_GAME, "NES", "a.nes", &t) && t.key[HK_QUIT] == HK_START && t.key[HK_SHADER] == HK_X,
	   "This Game: its own, the system's under it");
	hks_fallback(HKS_GAME, "NES", "a.nes", &back);
	ck(back.key[HK_QUIT] == HK_NONE, "its fallback is the system's");
	hks_put(HKS_GAME, "NES", "a.nes", &back);
	ck(!db_has(db_lib(), "hotkeys.NES.a.nes") && !db_has(db_lib(), "hotkeys2.NES.a.nes"), "set back to the system's: no key");
	hks_reset(HKS_SYSTEM, "NES", NULL);
	hks_reset(HKS_EVERY, NULL, NULL);
	ck(!db_has(db_lib(), "hotkeys.NES") && !db_has(db_lib(), "hotkeys") && !db_has(db_lib(), "hotkeys2") &&
	   !hks_get(HKS_GAME, "NES", "a.nes", &t) && hk_equal(&t, &def), "Reset Hotkeys: ZyperOS's own again");
	/* a system set to Every Game's own keeps no key */
	hks_put(HKS_SYSTEM, "NES", NULL, &def);
	ck(!db_has(db_lib(), "hotkeys.NES"), "a scope equal to its fallback keeps no key");
	fastforward();
}

/* The way back to a release from before Rewind, and forward again: it reads
 * "1;" and refuses a whole table for one pair that it does not know */
static void way_back(void)
{
	static const struct { const char *now, *before; } KEPT[] = {
		{ "2;reset:y,mic:none", "1;reset:y,mic:none" },
		{ "2;vhs:0,rwsecs:60,lasttime:off,ffmute:1", "1;" },
		{ "2;ffspeed:max", "1;ffspeed:max" },
		{ "2;faster:r2,slower:l2,ffwd:x,rewind:none", "1;ffwd:x" },
		{ "2;ffwd:x", "1;faster:none,slower:none,ffwd:x" },
		{ "2;quit:l2,rewind:none", "1;faster:none,slower:none,quit:l2,ffwd:r2" }
	};
	hk_table t, u, def;
	char v[HK_STORE_MAX];
	size_t i;

	printf("the way back\n");
	hk_default(&def);
	for (i = 0; i < sizeof KEPT / sizeof *KEPT; i++) {
		ck(hk_load(KEPT[i].now, &t), KEPT[i].now);
		hk_store_before(&t, v, sizeof v);
		ck(!strcmp(v, KEPT[i].before), v);
		hks_put(HKS_EVERY, NULL, NULL, &t);
		ck(hks_get(HKS_EVERY, NULL, NULL, &u) && hk_equal(&t, &u), "and all of it is still read here");
	}
	/* Changed there, and reset there */
	db_set_str(db_lib(), "hotkeys", "1;quit:x");
	ck(hks_get(HKS_EVERY, NULL, NULL, &u) && u.key[HK_QUIT] == HK_X && u.key[HK_REWIND] == HK_L2 && u.vhs,
	   "a table changed by the older release is the player's");
	db_del(db_lib(), "hotkeys");
	ck(!hks_get(HKS_EVERY, NULL, NULL, &u) && hk_equal(&u, &def), "and one reset there is none");
	hks_reset(HKS_EVERY, NULL, NULL);
}

/* MENU's chords (src/menukeys.h) */
static void menukeys(void)
{
	mk_table t, back;
	char s[96], c[24];

	mk_default(&t);
	ck(t.key[MK_SHOT] == HK_L1 && t.key[MK_LOCK] == HK_L2 && t.hold_ms == 2000,
	   "MENU's own: L1 a screenshot, L2 the lock, 2 s to unlock");
	mk_chord(&t, MK_LOCK, c, sizeof c);
	ck(!strcmp(c, "MENU+L2"), "the lock's chord as the page writes it");
	ck(mk_act_on(&t, HK_L1) == MK_SHOT && mk_act_on(&t, HK_R1) < 0, "the action a key is on");
	ck(!mk_key_ok(HK_START) && !mk_key_ok(HK_NONE) && mk_key_ok(HK_A) && mk_key_ok(HK_R2),
	   "never START (MENU+START is Home): the faces and the shoulders only");
	mk_store(&t, s, sizeof s);
	ck(!s[0], "MENU's own keeps nothing");
	mk_swap(&t, MK_SHOT, HK_L2);
	ck(t.key[MK_SHOT] == HK_L2 && t.key[MK_LOCK] == HK_L1, "a key the other has: the two swap");
	mk_swap(&t, MK_LOCK, HK_START);
	ck(t.key[MK_LOCK] == HK_L1, "START refused, nothing changed");
	ck(mk_hold_step(2000, 1) == 3000 && mk_hold_step(5000, 1) == 500 && mk_hold_step(500, -1) == 5000 &&
	   mk_hold_step(500, 1) == 1000 && mk_hold_step(1000, -1) == 500,
	   "Hold to Unlock steps 0.5, 1, 2, 3, 5 s and round (0.5 s: the Pixel 2 test of 1.1.1-test.3)");
	t.hold_ms = 500;
	mk_store(&t, s, sizeof s);
	ck(!strcmp(s, "1;shot:l2,lock:l1,hold:500") && mk_load(s, &back) && back.hold_ms == 500,
	   "half a second is kept and read back");
	{
		mk_table d;
		char r[48];

		mk_default(&d);
		mk_run(&d, r, sizeof r);
		ck(!strcmp(r, "shot:l1,lock:l2"), "RUN menukeys= for a game: MENU's own, shot:l1,lock:l2");
		mk_swap(&d, MK_SHOT, HK_R2);
		mk_run(&d, r, sizeof r);
		ck(!strcmp(r, "shot:r2,lock:l2"), "and the keys in force");
	}
	mk_secs(500, false, c, sizeof c);
	{
		char d[24], e[24];

		mk_secs(500, true, d, sizeof d);
		mk_secs(2000, true, e, sizeof e);
		ck(!strcmp(c, "0.5") && !strcmp(d, "0,5") && !strcmp(e, "2"),
		   "the seconds as the pages write them: 0.5, 0,5 with a decimal comma, 2");
	}
	t.hold_ms = 3000;
	mk_store(&t, s, sizeof s);
	ck(!strcmp(s, "1;shot:l2,lock:l1,hold:3000"), "what is kept");
	ck(mk_load(s, &back) && !memcmp(back.key, t.key, sizeof t.key) && back.hold_ms == 3000, "and read back");
	ck(!mk_load("1;shot:l1,lock:l1", &back) && back.key[MK_SHOT] == HK_L1 && back.key[MK_LOCK] == HK_L2,
	   "two on one key: not read, MENU's own");
	ck(!mk_load("1;shot:start", &back) && !mk_load("1;hold:2500", &back) && !mk_load("2;x", &back),
	   "START, a hold not offered, another version: not read");
	merge();
}

/* The one Screenshot (2026-11-28): the game's own of before, SELECT and a
 * key, merged once into MENU's, which works on every screen and in a game */
static void merge(void)
{
	mk_table t, def;
	char why[200];

	printf("the one Screenshot\n");
	mk_default(&def);
	t = def;
	ck(!mk_merge_shot(&t, HK_NONE, why, sizeof why) && !why[0] && t.key[MK_SHOT] == HK_L1,
	   "none set: MENU+L1 as it was, nothing said");
	ck(mk_merge_shot(&t, HK_Y, why, sizeof why) && t.key[MK_SHOT] == HK_Y && strstr(why, "MENU+Y"),
	   "the game's SELECT+Y: MENU+Y is the one");
	t = def;
	t.key[MK_SHOT] = HK_R1;
	ck(!mk_merge_shot(&t, HK_Y, why, sizeof why) && t.key[MK_SHOT] == HK_R1 && strstr(why, "SELECT+Y") &&
	   strstr(why, "MENU+R1"), "both set and different: every screen's MENU+R1 kept, and said");
	t = def;
	t.key[MK_SHOT] = HK_R1;
	ck(!mk_merge_shot(&t, HK_R1, why, sizeof why) && t.key[MK_SHOT] == HK_R1, "both on R1: MENU+R1");
	t = def;
	ck(!mk_merge_shot(&t, HK_START, why, sizeof why) && t.key[MK_SHOT] == HK_L1 && why[0],
	   "SELECT+START, which MENU cannot take (Home): MENU+L1, and said");
	t = def;
	ck(!mk_merge_shot(&t, HK_L2, why, sizeof why) && t.key[MK_SHOT] == HK_L1 && t.key[MK_LOCK] == HK_L2,
	   "SELECT+L2, the lock's key: MENU+L1, the lock untouched");
	t = def;
	ck(!mk_merge_shot(&t, HK_L1, why, sizeof why) && t.key[MK_SHOT] == HK_L1, "SELECT+L1: MENU+L1 already");
}

int main(void)
{
	char dev[] = "/tmp/hotkeys-check-dev-XXXXXX", lib[] = "/tmp/hotkeys-check-lib-XXXXXX";
	int fd = mkstemp(dev), fl = mkstemp(lib);

	printf("hotkeys: the player's hotkeys, pure\n");
	rules();
	microphone();
	before();
	speeds();
	if (fd >= 0) close(fd);
	if (fl >= 0) close(fl);
	if (fd < 0 || fl < 0 || !db_init(dev, lib, "/dev/null")) {
		printf("  (no temporary database)\n");
		return 1;
	}
	scopes();
	way_back();
	menukeys();
	unlink(dev);
	unlink(lib);
	if (fails) {
		printf("%d failed\n", fails);
		return 1;
	}
	printf("ok\n");
	return 0;
}
