/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's half of the lid (src/lidrun.c) over src/lid.c, with the
 * handheld stood in for: a lid, a battery and a sleep of numbers, and a game
 * that pauses when it is told to here. No display.
 *
 * What a closed handheld got wrong and must not again: a game that paused
 * late slept with nothing of it saved, and so did every later close; a
 * handheld off on its charger went to sleep as the charger was taken out; File
 * Transfer left on with nobody connected kept it awake in a bag; the shut
 * time counted as play over the game's menu; and a switch that fails shut left
 * every key dead for good. */
#include "../src/lid.h"
static unsigned check_boot_ms(void);
#define lid_boot_ms check_boot_ms     /* the clock below, not the machine's */
#include "mixbus.h"
#define mix_wake mix_told
static void mix_told(void);
#include "../src/lidrun.c"

#include <stdarg.h>
#include <unistd.h>

static int checks, failures;
#define CK(cond, ...) do { \
	checks++; \
	if (!(cond)) { failures++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } \
} while (0)

/* ---- the handheld --------------------------------------------------------------- */

static struct {
	int      lid, pct;
	unsigned now, slept_ms, away;
	int      sleeps, saves, paused_asks, stops, locks, shares, sounds;
	int      wakes_open;         /* the lid open as this sleep ends */
	unsigned power_after;        /* POWER wakes the next one after this long, ms */
	bool     charging, busy, music, click, started, lit, off, says_yes, refuses;
	link_state link;
} H;

static unsigned check_boot_ms(void) { return H.now; }
link_state link_state_now(void) { return H.link; }

int  plat_lid_event(void) { return H.lid; }
void plat_lid_suspend(unsigned s, lid_slept *r)
{
	memset(r, 0, sizeof *r);
	H.sleeps++;
	r->slept = true;
	r->ms = s * 1000u;
	if (H.power_after) { r->power = true; r->ms = H.power_after; H.power_after = 0; }
	H.now += r->ms;
	if (H.wakes_open && H.sleeps >= H.wakes_open) H.lid = LID_OPEN;
	if (H.sleeps > 200) H.lid = LID_OPEN;   /* a sleep nobody asked for ends, and is seen */
}
unsigned plat_now_ms(void) { return H.now; }
bool plat_battery(int *pct, bool *charging) { if (pct) *pct = H.pct; *charging = H.charging; return true; }
int  charge_limit_now(void) { return 0; }
bool battery_now(int *pct, bool *charging) { return plat_battery(pct, charging); }
bool plat_music_plays(void) { return H.music; }
bool plat_power_clicked(void) { bool c = H.click; H.click = false; return c; }
void plat_power_turn_off(in_state *st) { st->pressed[IN_POWER] = true; H.off = true; }
void plat_note_power_pressed(void) { }
void plat_backlight(bool on, const char *why) { (void)why; H.lit = on; }
void plat_input_flush(void) { }
static bool lid_is_shut;
void plat_lid_set(bool shut, bool dark) { (void)dark; lid_is_shut = shut; }
void plat_on_lid(void (*frame)(in_state *st)) { (void)frame; }
bool plat_resident_started(void) { return H.started; }
bool plat_resident_pause_for(const char *why) { (void)why; H.paused_asks++; return true; }
bool plat_resident_line(const char *fmt, ...) { if (!strcmp(fmt, "STOP")) H.stops++; return true; }
void bgm_hold(unsigned who, bool on) { (void)who; (void)on; }
void mk_lock_by_lid(in_state *st) { (void)st; H.locks++; }
void screenshare_leave(screenshare_way way) { if (way == SCREENSHARE_WAY_LID && !H.lit) H.shares++; }
void wdog_feed(void) { }
static void mix_told(void) { H.sounds++; }
void stats_away(unsigned ms) { H.away += ms; }
bool long_task_busy(void) { return H.busy; }
bool link_desk_holds_idle(void) { return false; }
bool usblink_dev_image(void) { return false; }
bool usblink_developer(db *dev) { (void)dev; return false; }
db  *db_dev(void) { return NULL; }
unsigned g_moved_at, g_redraw_at;
static device_profile clam = { .lid = DEV_LID_SLEEPS, .lid_off_s = 300 };
const device_profile *plat_profile(void) { return &clam; }

/* What the next launcher will read */
static const char *marked(void)
{
	static char v[16];
	FILE *f = fopen(LID_MARK, "r");

	v[0] = '\0';
	if (f && !fgets(v, sizeof v, f)) v[0] = '\0';
	if (f) fclose(f);
	return v;
}

static bool save(void *ctx) { (void)ctx; H.saves++; return !H.refuses; }

/* One poll of a screen, `ms` after the last, with `k` pressed */
static in_state look(unsigned ms, int k)
{
	in_state st;

	memset(&st, 0, sizeof st);
	H.now += ms;
	if (k >= 0) st.pressed[k] = st.down[k] = true;
	lid_run(&st);
	return st;
}

static void fresh(void)
{
	memset(&H, 0, sizeof H);
	H.now = 1000;
	H.pct = 80;
	H.lit = true;
	memset(&g_lid, 0, sizeof g_lid);
	g_held = g_asked = g_loose = g_unsaved = g_stay_up = g_unproven = g_kept = g_resting = false;
	lid_is_shut = false;
	lid_on_save(NULL, NULL);
	/* Open once since the start, as a handheld in a hand is */
	g_seen = g_opened = true;
	g_doubt_said = false;
}

/* The launcher starts (again), and with `boot` the handheld did */
static void starts(int lid, bool boot)
{
	fresh();
	if (boot) unlink(LID_MARK);
	g_seen = g_opened = false;
	H.lid = lid;
	lid_init(NULL);
}

/* The game's own slices, for `ms` */
static void ticks(unsigned ms)
{
	unsigned end = H.now + ms;

	while ((int)(H.now - end) < 0) { H.now += 100; lid_game_tick(); }
}

/* ---- the game ---------------------------------------------------------------------- */

static void check_game(void)
{
	printf("  a game under it\n");
	fresh();
	lid_woke(NULL, &(lid_slept){ .opened = true });
	CK(!H.sounds, "a lid opened before sleep triggered an audio restart");
	/* Paused in time: saved once, asleep, and on */
	fresh();
	H.started = true;
	H.lid = LID_CLOSED;
	lid_on_save(save, NULL);
	lid_game_tick();
	CK(H.paused_asks == 1 && !H.saves && !H.sleeps, "shut: %d pauses asked", H.paused_asks);
	lid_game_held(true);
	look(30, -1);
	CK(H.saves == 1 && !H.sleeps && !H.lit, "paused: %d saves, %d sleeps", H.saves, H.sleeps);
	H.wakes_open = 1;
	look(30, -1);
	look(30, -1);
	CK(H.sleeps == 1 && H.lit && !lid_is_shut && H.saves == 1, "opened: %d sleeps, lit %d", H.sleeps, H.lit);
	CK(H.sounds >= 1, "awake: the sound's output is asked for again (%d)", H.sounds);
	lid_game_held(false);

	/* Paused late: asleep as it is, then saved as it does pause */
	H.sleeps = H.wakes_open = H.saves = 0;
	H.lid = LID_CLOSED;
	H.busy = true;                       /* awake, so that the pause can come */
	ticks(LID_PAUSE_MS + 500);
	CK(lid_is_shut && !H.saves && g_unsaved, "no answer: shut %d, %d saves", lid_is_shut, H.saves);
	lid_game_held(true);
	look(30, -1);
	CK(H.saves == 1 && !g_unsaved, "paused late: %d saves", H.saves);
	look(30, -1);
	CK(H.saves == 1, "saved again at each frame: %d", H.saves);
	H.lid = LID_OPEN;
	look(30, -1);
	lid_game_held(false);
	/* ...and the next close saves as the first did */
	H.busy = false;
	H.lid = LID_CLOSED;
	lid_game_tick();
	lid_game_held(true);
	look(30, -1);
	CK(H.saves == 2, "the close after a late pause: %d saves", H.saves);

	/* Never paused, and the battery goes: asked once more, then off */
	fresh();
	H.started = true;
	H.lid = LID_CLOSED;
	lid_on_save(save, NULL);
	H.busy = true;
	ticks(LID_PAUSE_MS + 500);
	CK(!H.saves && !H.stops, "no answer: %d saves, %d stops", H.saves, H.stops);
	H.busy = false;
	H.pct = LID_LOW_PCT;
	ticks(200);
	CK(H.saves == 1 && H.off && H.stops, "the battery low: %d saves, off %d, %d stops", H.saves, H.off, H.stops);
	/* A game that was saved is not asked again */
	fresh();
	H.started = true;
	H.lid = LID_CLOSED;
	lid_on_save(save, NULL);
	lid_game_held(true);
	look(30, -1);
	H.pct = LID_LOW_PCT;
	look(30, -1);
	CK(H.saves == 1 && H.off, "low, saved already: %d saves, off %d", H.saves, H.off);
}

/* The shut time is told whole to the play time, whoever holds the game */
static void check_away(void)
{
	unsigned t0;

	printf("  the time away\n");
	fresh();
	H.lid = LID_CLOSED;
	H.busy = true;
	look(30, -1);
	t0 = H.now;
	look(5000, -1);
	look(7000, -1);
	H.busy = false;
	H.wakes_open = 1;
	look(30, -1);                        /* a look's sleep */
	look(30, -1);
	CK(H.sleeps == 1 && H.away == H.now - t0, "%u ms told of %u", H.away, H.now - t0);
	look(9000, -1);
	CK(H.away < H.now - t0, "told with the lid open too");
}

/* ---- what keeps it awake -------------------------------------------------------------- */

static void check_stay(void)
{
	printf("  awake or asleep\n");
	fresh();
	H.lid = LID_CLOSED;
	H.charging = true;
	lid_stay_up(true);
	look(30, -1);
	look(30, -1);
	H.charging = false;                  /* the charger out */
	look(30, -1);
	CK(!H.sleeps, "off on its charger: asleep, and never turned off");
	lid_stay_up(false);
	H.wakes_open = 1;
	look(30, -1);
	CK(H.sleeps == 1, "the charging screen gone: still awake");

	fresh();
	H.lid = LID_CLOSED;
	H.music = true;
	look(30, -1);
	look(30, -1);
	CK(H.locks == 1 && !H.sleeps, "music: %d locks, %d sleeps", H.locks, H.sleeps);
	CK(H.shares == 1, "a shut lid ends a share once, with the panel dark: %d", H.shares);
	H.music = false;
	H.wakes_open = 1;
	look(30, -1);
	CK(H.sleeps == 1, "the music over: awake");
}

/* ---- off after a short sleep --------------------------------------------------------------- */

static void check_off(void)
{
	unsigned t0;
	int i;

	printf("  off after a short sleep\n");
	/* On the shelf, and over a game that was saved */
	fresh();
	H.lid = LID_CLOSED;
	look(30, -1);
	t0 = H.now;
	look(30, -1);
	CK(H.off && H.now - t0 >= 300000 && H.now - t0 < 302000, "the shelf: off %d after %u ms", H.off, H.now - t0);
	fresh();
	H.started = true;
	H.lid = LID_CLOSED;
	lid_on_save(save, NULL);
	lid_game_held(true);
	look(30, -1);
	t0 = H.now;
	look(30, -1);
	CK(H.off && H.saves == 1 && H.now - t0 < 302000, "a saved game: off %d, %d saves", H.off, H.saves);

	/* A download: awake, and the time from its end */
	fresh();
	H.lid = LID_CLOSED;
	H.busy = true;
	for (i = 0; i < 400; i++) look(1500, -1);
	CK(!H.off && !H.sleeps, "ten minutes of a download: off %d, %d sleeps", H.off, H.sleeps);
	H.busy = false;
	t0 = H.now;
	look(30, -1);
	CK(H.off && H.now - t0 >= 300000, "the download over: off after %u ms", H.now - t0);
	/* ...one that starts after a while asleep: the time anew from its end */
	fresh();
	H.lid = LID_CLOSED;
	H.power_after = 200000;
	look(30, -1);
	look(30, -1);
	H.busy = true;
	look(30, -1);
	look(30, -1);
	H.busy = false;
	look(LID_LIT_MS + 100, -1);          /* the light over */
	t0 = H.now;
	for (i = 0; i < 5 && !H.off; i++) look(30, -1);
	CK(H.off && H.now - t0 >= 290000, "a download after 200 s asleep: off after %u ms more", H.now - t0);
	/* A game linked to another handheld's */
	fresh();
	H.link = LINK_LINKED;
	H.lid = LID_CLOSED;
	for (i = 0; i < 400; i++) look(1500, -1);
	CK(!H.off && !H.sleeps, "a linked game: off %d, %d sleeps", H.off, H.sleeps);

	/* A game with no state, or a card that takes none: asked once more, kept
	 * asleep, and never off for the time; the battery's last ends it */
	fresh();
	H.started = H.refuses = true;
	H.lid = LID_CLOSED;
	lid_on_save(save, NULL);
	lid_game_held(true);
	look(30, -1);
	t0 = H.now;
	look(30, -1);
	CK(!H.off && H.saves == 2 && g_kept, "not saved: off %d, %d asks", H.off, H.saves);
	for (i = 0; i < 4; i++) { H.sleeps = 0; H.wakes_open = 0; H.power_after = LID_LOOK_S * 1000u * 100u; look(30, -1); look(LID_LIT_MS + 1, -1); }
	CK(!H.off && lid_is_shut, "not saved: off %d after %u s", H.off, (H.now - t0) / 1000u);
	H.sleeps = 0;
	H.pct = LID_LOW_PCT;
	look(30, -1);
	CK(H.off && H.saves >= 3, "not saved, the battery low: off %d, %d asks", H.off, H.saves);
	/* ...and saved at the second asking: off at the short one */
	fresh();
	H.started = H.refuses = true;
	H.lid = LID_CLOSED;
	lid_on_save(save, NULL);
	lid_game_held(true);
	look(30, -1);
	H.refuses = false;
	t0 = H.now;
	look(30, -1);
	CK(H.off && H.saves == 2 && H.now - t0 < 302000, "saved at the second asking: off %d, %d asks", H.off, H.saves);

	/* On the charger it sleeps on */
	fresh();
	H.lid = LID_CLOSED;
	H.charging = true;
	H.wakes_open = 100;
	look(30, -1);
	t0 = H.now;
	look(30, -1);
	look(30, -1);
	CK(!H.off && H.sleeps == 100 && H.now - t0 >= 8u * 3600u * 1000u, "on the charger: off %d after %u s", H.off,
	   (H.now - t0) / 1000u);
}

/* ---- the switch that fails shut --------------------------------------------------------- */

static void check_switch(void)
{
	in_state st;
	int i;

	printf("  a switch that fails shut\n");
	fresh();
	H.lid = LID_CLOSED;
	H.busy = true;                       /* awake: the kernel's sleep is not this test's */
	look(30, -1);
	st = look(30, IN_ACCEPT);
	CK(!st.pressed[IN_ACCEPT], "a key under a shut lid reached the screen");
	for (i = 0; i < 30 && lid_is_shut; i++) look(4000, i & 1 ? IN_UP : IN_ACCEPT);
	CK(!strcmp(marked(), "wrong"), "found wrong: \"%s\" kept for the next launcher", marked());
	CK(!lid_is_shut && H.lit && i * 4 >= 60 && i * 4 < 70, "keys for %d s: shut %d, lit %d", i * 4, lid_is_shut, H.lit);
	st = look(30, IN_ACCEPT);
	CK(st.pressed[IN_ACCEPT] && H.lit, "found wrong: the key still dead");
	/* Over a game: it is not paused for it again */
	H.started = true;
	ticks(10000);
	CK(!H.paused_asks, "found wrong: the game paused for it");
	/* Whatever it reads after, it is left alone: by a launcher that starts
	 * again too, and until the handheld does */
	H.lid = LID_OPEN;
	lid_game_tick();
	H.lid = LID_CLOSED;
	lid_game_tick();
	CK(!H.paused_asks, "found wrong, then open and shut: listened to again");
	starts(LID_CLOSED, false);
	look(30, -1);
	CK(!lid_is_shut && H.lit, "found wrong, the launcher started again: dark");

	/* A handheld that starts with a switch stuck at shut comes up lit */
	starts(LID_CLOSED, true);
	for (i = 0; i < 100; i++) look(1000, -1);
	CK(!lid_is_shut && H.lit && !H.sleeps, "shut since the start: shut %d, lit %d", lid_is_shut, H.lit);
	H.lid = LID_OPEN;
	look(30, -1);
	H.lid = LID_CLOSED;
	look(30, -1);
	CK(lid_is_shut && !H.lit, "open once, then shut: not listened to");

	/* A launcher that starts again with the lid shut (a TV went): dark, and
	 * asleep only after the time in which the TV's signal can be back */
	starts(LID_CLOSED, false);
	look(30, -1);
	CK(lid_is_shut && !H.lit, "started again, the lid shut: lit");
	H.wakes_open = 1;
	look(LID_START_MS / 2, -1);
	CK(!H.sleeps, "started again: asleep at once");
	look(LID_START_MS, -1);
	CK(H.sleeps == 1, "started again: %d sleeps", H.sleeps);

	/* On a TV there is no lid: awake, lit, and the game goes on */
	fresh();
	H.started = true;
	H.lid = LID_NO_LID;
	ticks(20000);
	for (i = 0; i < 100; i++) look(1000, -1);
	CK(!H.paused_asks && !H.sleeps && H.lit && !H.off, "on a TV: %d pauses, %d sleeps", H.paused_asks, H.sleeps);

	/* The keys that a bag or a hand reaches say nothing */
	fresh();
	H.lid = LID_CLOSED;
	H.busy = true;
	look(30, -1);
	for (i = 0; i < 60; i++) look(2000, i % 3 == 0 ? IN_VOLUP : i % 3 == 1 ? IN_L1 : IN_R2);
	CK(lid_is_shut, "two minutes of volume and shoulders: the switch taken as wrong");
}

int main(void)
{
	printf("lidrun-check:\n");
	if (!freopen("/dev/null", "w", stderr)) return 1;
	lid_init(NULL);
	check_game();
	check_away();
	check_stay();
	check_off();
	check_switch();
	if (failures) printf("lidrun-check: %d of %d failed\n", failures, checks);
	else printf("lidrun-check: ok (%d checks)\n", checks);
	return failures != 0;
}
