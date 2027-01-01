/* SPDX-License-Identifier: GPL-3.0-only */
#include "place.h"
#include "appshelf.h"

#include "atomic.h"
#include "config.h"
#include "db.h"
#include "homesys.h"
#include "platform.h"
#include "playrec.h"
#include "card2_shelf.h"
#include "port_saves.h"
#include "shelfbuild.h"
#include "startwrites.h"
#include "statetake.h"


#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---------- where you were ------------------------------------------------ */

/* Coming back to the shelf you left is worth four lines of file handling: the
 * launcher restarts after every game, and starting at the beginning of the
 * list every time would undo the point of it being quick. */
void remember_place(app *a)
{
	home_saved_write(a);
	char p[CFG_STR * 2];
	sysview *v = &a->view[a->sys_cursor];
	FILE *f;
	snprintf(p, sizeof p, "%s/.last", P_ROOT);
	f = atomic_open(p, 0644);
	if (!f) return;
	/* And the folder of its games the shelf showed (src/shelfdir.h), a
	 * third line a launcher before 1.0.5 never read */
	fprintf(f, "%s\n%s\n%s\n", a->sys.systems[a->sys_cursor].tag,
	        v->list.count ? sv_game(v, v->cursor)->file : "", v->dir);
	atomic_commit(f, p);
}

/* Whether a game was running when this process last stopped.
 *
 * `.last` says what you were LOOKING at, which is not the same question - it
 * is written when the shelf moves as well as when a game starts, and it says
 * nothing about whether that game was still up. This is written at launch and
 * cleared only on a clean return to the shelf, so a power-off mid-game and a
 * quit are distinguishable, which is the whole point.
 *
 * Beside `.last` and in the same shape, because it is the same two facts. */
static void playing_path(char *out, size_t n)
{
	snprintf(out, n, "%s/.playing", P_ROOT);
}

/* The record's file is written and removed under one lock, with the removal
 * that a start asks for after its first frame (src/playrec.h) */
static bool g_starting;   /* inside the start's look at the record (playing_restore) */
static bool g_no_word;    /* the record's game ended without a word (playing_ended) */

const char *playing_record(void)
{
	static char p[CFG_STR * 2];

	playing_path(p, sizeof p);
	return p;
}

bool playing_set(app *a)
{
	char p[CFG_STR * 2];
	sysview *v = &a->view[a->sys_cursor];
	int o = shelf_owner(a, a->sys_cursor, v->cursor);

	if (v->list.count == 0) return false;
	playing_ended(true);              /* nothing is known against a new game */
	playing_path(p, sizeof p);
	/* The GAME's system, not the shelf's - launching from Favorites otherwise
	 * records a system that does not own the ROM, exactly as the launch path
	 * itself had to learn. */
	return playrec_write(p, a->sys.systems[o].tag, sv_game(v, v->cursor)->file);
}

/* The third line, "off": the power-off was asked for. Only then does the next
 * start go back into the game (2026-11-09: after a crash that turns it off,
 * the next start goes to the home, not back into the last game).
 *
 * It is written as POWER is pressed, with "asked" under it, before the game
 * writes its state, and "off" once more at the end of the way out. A handheld
 * whose POWER is held goes dark when its chip says so, maybe before that end:
 * "asked" with no "off" under it is such a one, and the state decides
 * (restore_record). One written since the press goes on; a game that stood
 * still wrote none, and is not gone back into. */
static void playing_add(const char *lines)
{
	char p[CFG_STR * 2];

	playing_path(p, sizeof p);
	playrec_mark(p, lines);
}

/* The record's lines after the tag and the file: how its power-off went */
typedef struct { bool off, asked, done; } playing_mark;

/* Whether a state is the one that the power-off wrote whose record is from
 * `asked`: two seconds before it, FAT's step of a file's time, to a minute
 * after, twice what the launcher waits for a state (src/resident.c). A clock
 * that starts anew with each start (no battery, no network yet) gives a
 * record older than states from long before, and none of those is it. */
static bool of_this_off(time_t state, time_t asked)
{
	return state + 2 >= asked && state <= asked + 60;
}

static playing_mark mark_read(FILE *f)
{
	char l[3][8] = { { 0 } };
	playing_mark m;

	for (int i = 0; i < 3 && fgets(l[i], sizeof l[i], f); i++) l[i][strcspn(l[i], "\r\n")] = 0;
	m.off = !strcmp(l[0], "off");
	m.asked = m.off && !strcmp(l[1], "asked");
	m.done = m.off && (!m.asked || !strcmp(l[2], "off"));
	return m;
}

void playing_mark_asked(void)
{
	char p[CFG_STR * 2], tag[64], file[LIB_PATH];
	unsigned t0 = plat_now_ms();
	playing_mark m;
	FILE *f;

	playing_path(p, sizeof p);
	if (!(f = fopen(p, "r"))) return;
	if (!fgets(tag, sizeof tag, f) || !fgets(file, sizeof file, f)) {
		fclose(f);
		return;
	}
	tag[strcspn(tag, "\r\n")] = file[strcspn(file, "\r\n")] = 0;
	m = mark_read(f);
	fclose(f);
	if (m.off) return;                               /* POWER twice is one power-off */
	playing_add("off\nasked\n");
	fprintf(stderr, "playing: %s %s marked as turned off, in %u ms\n", tag, file, plat_now_ms() - t0);
}

void playing_ended(bool told) { g_no_word = !told; }

/* The way out is done, and with it the game's state is on the card - but for a
 * game that ended without a word, which stood still until the launcher ended
 * its emulator, or died with it: nobody knows that it wrote one. Its record
 * stays at "asked", and the next start looks at the state's own time
 * (restore_record). Marked as done, such a game was gone back into at each
 * start, on the state it stood still on: six starts one after another stood
 * at the start's animation or at the game's start picture (a TrimUI Brick, a
 * DS game, Board #543, 2026-12-29). */
void playing_mark_clean(void)
{
	if (g_no_word) playing_mark_asked();
	else playing_add("off\n");
}

void playing_clear(void)
{
	char p[CFG_STR * 2];

	playing_path(p, sizeof p);
	playrec_clear(p);
}

void playing_clear_later(void)
{
	char p[CFG_STR * 2];

	playing_path(p, sizeof p);
	playrec_stale(p);
	if (playrec_stale_waits()) startwrites_add("the stale playing record", playrec_stale_go);
}

/* A record the look found stale: in the start it goes after the first frame,
 * later (the second card's games are in) at once */
static void record_stale(void)
{
	if (g_starting) playing_clear_later();
	else playing_clear();
}

/* A game of a system off the home (app.parked) has no shelf of its own to
 * resume on: the group it is on, the one the shelf stood on first
 * (restore_place), then Recents, where the game played last is, then
 * Favorites. False with it on none. */
static bool group_take(app *a, int s, int owner, const char *file)
{
	sysview *v = &a->view[s];

	for (int k = 0; v->owner && k < v->list.count; k++)
		if (v->owner[k] == owner && !strcmp(sv_game(v, k)->file, file)) {
			a->sys_cursor = s;
			v->cursor = k;
			return true;
		}
	return false;
}

static bool resume_on_group(app *a, int owner, const char *file)
{
	/* Recents, then Favorites, then All Games (DESIGN.md 11.88), which has
	 * every game */
	static const char *const groups[] = { HOMESYS_RECENT, HOMESYS_FAV, HOMESYS_ALL };

	if (a->sys_cursor >= 0 && a->sys_cursor < a->sys.count &&
	    group_take(a, a->sys_cursor, owner, file))
		return true;
	for (int g = 0; g < 3; g++)
		for (int s = 0; s < a->sys.count; s++)
			if (a->view[s].owner && !strcmp(a->sys.systems[s].tag, groups[g]) &&
			    group_take(a, s, owner, file))
				return true;
	return false;
}

/* A record whose game no shelf has at the start, on a handheld with a
 * second card slot: the second card's games join seconds after the home
 * (src/card2_shelf.h), so the record is kept for playing_restore_joined,
 * with the shelf the start stood on; and kept for the next start when that
 * card's games never join this time (no card in, its games not used). */
static struct {
	bool on;
	char stood[64];
} g_wait;

/* Whether the player has moved since the start stood on shelf `stood`, or
 * is off the home. "" is a home with no shelf, the empty home: there was
 * nowhere to move to, and the shelves the second card's games then make are
 * no move of the player's (its cursor is on the first of them). */
static bool moved_since(const app *a, const char *stood)
{
	return a->screen != SCREEN_SYSTEMS ||
	       (stood[0] && (a->sys.count <= 0 || strcmp(a->sys.systems[a->sys_cursor].tag, stood) != 0));
}

/* Point the cursor at whatever was being played, if anything was, and say so.
 * Only when there is a state to come back to: without one, "resume" would
 * mean starting the game from its title screen, which is not what anyone
 * powering off mid-game is asking for. `may_wait`: a game on no shelf keeps
 * its record (g_wait) instead of clearing it. */
static bool restore_record(app *a, bool may_wait)
{
	char p[CFG_STR * 2], tag[64] = { 0 }, file[LIB_PATH] = { 0 }, st[LIB_PATH * 2];
	playing_mark mark;
	struct stat rec, ss;
	FILE *f;
	int i, k;

	playing_path(p, sizeof p);
	f = fopen(p, "r");
	if (!f) return false;
	if (fgets(tag, sizeof tag, f)) tag[strcspn(tag, "\r\n")] = 0;
	if (fgets(file, sizeof file, f)) file[strcspn(file, "\r\n")] = 0;
	mark = mark_read(f);
	if (fstat(fileno(f), &rec) != 0) mark.off = false;
	fclose(f);
	if (!tag[0] || !file[0]) { record_stale(); return false; }
	/* Not powered off on purpose: a crash or a power cut. The home, then */
	if (!mark.off) { record_stale(); return false; }

	/* The systems off the home too, whose games resume on a group */
	for (i = 0; i < sys_kept(a); i++) {
		const game_list *gl = sys_games(&a->view[i]);

		if (strcmp(a->sys.systems[i].tag, tag) != 0) continue;
		/* Every game of the system: it may be in a folder of them */
		for (k = 0; k < gl->count; k++) {
			if (strcmp(gl->items[k].file, file) != 0) continue;

			if (is_port(&a->sys.systems[i])) {
				/* A port (src/portstates.h): its Auto state, still
				 * there for a start to take, on a handheld that has
				 * states for it. Its "off" comes after the save, so a
				 * record with "asked" alone has none */
				if (!mark.done || !port_saves_resume(&a->sys.systems[i],
				                                     game_folder(&a->sys.systems[i], &gl->items[k]), file)) {
					fprintf(stderr, "playing: %s %s was turned off, and has no state to go on from: the home\n",
					        tag, file);
					record_stale();
					return false;
				}
				goto shelf;
			}
			state_path(a, i, &gl->items[k], st, sizeof st);
			/* One written whole that did not get its name in time */
			state_take(st);
			/* Dark before the way out was done: the game's state is from
			 * this power-off, or the game wrote none and may not run on */
			if (!mark.done && (stat(st, &ss) != 0 || !of_this_off(ss.st_mtime, rec.st_mtime))) {
				fprintf(stderr, "playing: %s %s was turned off, and wrote no state: the home\n", tag, file);
				record_stale();
				return false;
			}
			if (access(st, R_OK) != 0) {
				/* The game is gone from under the state, or the autosave
				 * never landed. Clear the marker rather than trying every
				 * boot from here on. */
				record_stale();
				return false;
			}
shelf:
			if (i >= a->sys.count) {
				if (resume_on_group(a, i, file)) return true;
				record_stale();      /* on no shelf of the home */
				return false;
			}
			a->sys_cursor = i;
			if (a->view[i].all) shelf_reveal(a, i, file);
			else a->view[i].cursor = k;
			return true;
		}
	}
	if (may_wait) {
		/* On no shelf yet: its card's games may join after the home */
		g_wait.on = true;
		snprintf(g_wait.stood, sizeof g_wait.stood, "%s",
		         a->sys.count > 0 ? a->sys.systems[a->sys_cursor].tag : "");
		fprintf(stderr, "playing: %s %s is on no shelf at the start: kept for the second card's games\n",
		        tag, file);
		return false;
	}
	record_stale();                  /* the ROM or its system is no longer here */
	return false;
}

bool playing_left(void)
{
	char p[CFG_STR * 2];

	playing_path(p, sizeof p);
	return access(p, F_OK) == 0;
}

bool playing_restore(app *a)
{
	bool r;

	g_wait.on = false;
	g_starting = true;
	r = restore_record(a, plat_card_slots() > 1);
	g_starting = false;
	return r;
}

bool playing_waits(char *tag, size_t tn, char *file, size_t fn)
{
	char p[CFG_STR * 2];
	FILE *f;

	tag[0] = file[0] = 0;
	if (!g_wait.on) return false;
	playing_path(p, sizeof p);
	if (!(f = fopen(p, "r"))) return false;
	if (fgets(tag, (int)tn, f)) tag[strcspn(tag, "\r\n")] = 0;
	if (fgets(file, (int)fn, f)) file[strcspn(file, "\r\n")] = 0;
	fclose(f);
	return tag[0] && file[0];
}

bool playing_restore_joined(app *a)
{
	char p[CFG_STR * 2];

	if (!g_wait.on) return false;
	g_wait.on = false;
	playing_path(p, sizeof p);
	if (access(p, F_OK) != 0) return false;      /* cleared since (MENU+START's home) */
	/* Only on the home, on the shelf the start stood on: the player has not
	 * moved since. Otherwise it is kept for the next start */
	if (moved_since(a, g_wait.stood)) {
		fprintf(stderr, "playing: the second card's games are in, the player moved since: kept for the next start\n");
		return false;
	}
	/* Its card read: the game there now, or the record cleared */
	if (!restore_record(a, false)) {
		fprintf(stderr, "playing: the second card's games are in, the game not among them\n");
		return false;
	}
	fprintf(stderr, "playing: back into the game, its card's games in\n");
	return true;
}

/* A place whose shelf was not on the home at the start: one the second
 * card's games alone make (src/card2_shelf.h), read a few seconds after the
 * home is up. Kept for place_restore_pending, with the shelf the start stood
 * on instead, so a player who has moved since is left where they are. */
static struct {
	bool on;
	char tag[64], file[LIB_PATH], dir[LIB_PATH];
	char stood[64];
} g_pending;

static bool place_apply(app *a, const char *tag, const char *file, const char *dir);

/* Where the shelf was left: false with no `.last`, or with one written on a
 * home with no shelf, which names no place */
static bool place_read(char tag[64], char file[LIB_PATH], char dir[LIB_PATH])
{
	char p[CFG_STR * 2];
	FILE *f;

	tag[0] = file[0] = dir[0] = 0;
	snprintf(p, sizeof p, "%s/.last", P_ROOT);
	if (!(f = fopen(p, "r"))) return false;
	if (fgets(tag, 64, f)) tag[strcspn(tag, "\r\n")] = 0;
	if (fgets(file, LIB_PATH, f)) file[strcspn(file, "\r\n")] = 0;
	if (fgets(dir, LIB_PATH, f)) dir[strcspn(dir, "\r\n")] = 0;
	fclose(f);
	return tag[0] != 0;
}

/* The value every library is seeded with, which nobody chose */
static bool startup_seeded(const char *startup)
{
	size_t n;
	const db_default *d = db_defaults(DB_LIBRARY, &n);

	for (size_t i = 0; i < n; i++)
		if (!strcmp(d[i].key, "startup_system")) return !strcmp(d[i].value, startup);
	return false;
}

/* A new card's first home is on the SNES, where Fetch is (DESIGN.md 11.97) */
#define FIRST_TAG "SFC"

void restore_place(app *a, bool first)
{
	char tag[64], file[LIB_PATH], dir[LIB_PATH], startup[CFG_STR];
	const bool left = place_read(tag, file, dir), fresh = first && !left;

	g_pending.on = false;
	a->sys_cursor = 0;
	if (fresh) {
		/* The first visible console can follow several special shelves.
		 * With no console, keep the first card (or the empty Home). */
		bool console = false;
		for (int i = 0; i < a->sys.count; i++) {
			const system_cfg *s = &a->sys.systems[i];
			if (!strcmp(s->tag, FIRST_TAG)) { a->sys_cursor = i; break; }
			if (!console && s->folder[0] && strcmp(s->core, PORT_CORE)) {
				a->sys_cursor = i;
				console = true;
			}
		}
	}
	db_get_str(db_lib(), "startup_system", startup, sizeof startup, "");
	if (startup[0] && !(fresh && startup_seeded(startup)))
		for (int i = 0; i < a->sys.count; i++)
			if (!strcasecmp(a->sys.systems[i].name, startup)) { a->sys_cursor = i; break; }
	if (!left || place_apply(a, tag, file, dir)) return;
	/* Its shelf is not on the home yet: kept for the second card's games */
	g_pending.on = true;
	snprintf(g_pending.tag, sizeof g_pending.tag, "%s", tag);
	snprintf(g_pending.file, sizeof g_pending.file, "%s", file);
	snprintf(g_pending.dir, sizeof g_pending.dir, "%s", dir);
	snprintf(g_pending.stood, sizeof g_pending.stood, "%s",
	         a->sys.count > 0 ? a->sys.systems[a->sys_cursor].tag : "");
}

void keep_first_place(app *a)
{
	char tag[64], file[LIB_PATH], dir[LIB_PATH];

	if (!place_read(tag, file, dir)) remember_place(a);
}

static bool place_restore_waiting(app *a);

bool place_restore_pending(app *a)
{
	if (g_pending.on && !strcmp(g_pending.tag, APPS_TAG)) return false;
	return place_restore_waiting(a);
}

bool place_restore_apps(app *a)
{
	return g_pending.on && !strcmp(g_pending.tag, APPS_TAG) && place_restore_waiting(a);
}

static bool place_restore_waiting(app *a)
{
	if (!g_pending.on) return false;
	g_pending.on = false;
	/* Only on the home, on the shelf the start stood on: the player has not
	 * moved since */
	if (moved_since(a, g_pending.stood) || !place_apply(a, g_pending.tag, g_pending.file, g_pending.dir)) return false;
	fprintf(stderr, "place: back on %s, its shelf arrived\n", g_pending.tag);
	return true;
}

/* The cursor on shelf `tag`, in folder `dir`, on `file`: false when the
 * home has no such shelf */
static bool place_apply(app *a, const char *tag, const char *file, const char *dir)
{
	for (int i = 0; i < a->sys.count; i++) {
		if (strcmp(a->sys.systems[i].tag, tag) != 0) continue;
		a->sys_cursor = i;
		/* Into the folder the shelf was on (or the nearest one up still
		 * there), on the entry it was on: a game or a folder */
		if (a->view[i].all) {
			if (dir[0]) shelf_open_dir(a, i, dir, file);
			else shelf_reveal(a, i, file);
			return true;
		}
		/* Collections' folders are its collections (src/collect.h) */
		if (dir[0] && i == shelf_coll_at(a)) {
			shelf_open_dir(a, i, dir, file);
			return true;
		}
		for (int k = 0; k < a->view[i].list.count; k++)
			if (strcmp(sv_game(&a->view[i], k)->file, file) == 0) {
				a->view[i].cursor = k;
				break;
			}
		return true;
	}
	return false;
}
