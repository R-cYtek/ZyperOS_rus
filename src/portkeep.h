/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTKEEP_H
#define ZYPEROS_PORTKEEP_H

/* What becomes of a port's states that the player did not make by hand: the
 * one place where such a state is moved or deleted. The launcher, its menu
 * over a port and portkeys only say what happened.
 *
 * The rules:
 *   - What the player saved in a slot is never touched here.
 *   - Nothing is ever saved over: the game as it is goes to a name of its own
 *     (NOW), and only when the helper has said that it is whole, and after a
 *     load that the port goes on, does anything get its name.
 *   - What a state was made from stays until that state itself has been read
 *     back whole and the game has drawn from it.
 *   - When there is one too many, the newest stays, and so do the two with
 *     the most play in them: two, as nobody knows of the last one that it can
 *     be read. Of the others the oldest goes (keep_spare).
 *   - A card that is full gives up no more than that either: then nothing is
 *     saved, and the player is told (keep_clean).
 *   - A state whose play is not known, from the note or from itself, is never
 *     deleted.
 *   - A state gets only a name that is free. A step that fails ends the turn:
 *     the rest stays where it is, and the next start tries again.
 *   - A rename that the power cut off can leave both names on one data, on FAT
 *     and exFAT, and what deletes or writes over one of them takes it from the
 *     other. Each start looks for two such names before it moves anything, and
 *     so does each delete: one of them goes aside, and is not deleted
 *     (src/leftover.h).
 *
 *   auto    where the next start goes on. auto.state.used beside it: a start
 *           has taken it, and it is there to be picked by hand alone
 *   undo    the game before the last load: Undo Load
 *   now     the game as it is, saved for a load or as it ends, not yet put
 *           in its place
 *   base    what auto was made from, until auto itself has been gone on from
 *   kept, kept2, kept3
 *           play that nobody went on from: an Auto state left behind by a
 *           start from the beginning, by a resume that failed, or by a load.
 *           Undo Load brings the one with the most play back when no load was
 *           made in this start
 *
 * Those are all the names there are. How much play is in each, and which was
 * made after which, is noted in STEM.played.states by the state's signature,
 * so a state is known by what it is, wherever a power cut left it and
 * whatever copied the card. The handheld's clock is not asked which is newer:
 * many have none that runs while they are off. What is about to be saved is
 * in there before it is, by the name NOW.
 *
 * Each step is one rename or one delete, on the card before the next. After
 * a cut between any two, keep_begin puts it right at the next start
 * (tools/portkeep-check.c cuts at every one). */

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "leftover.h"
#include "picname.h"
#include "safemove.h"

#ifndef KEEP_STEP
#define KEEP_STEP() ((void)0)     /* after each step on the card: a check cuts here */
#endif
#ifndef KEEP_DROPS
#define KEEP_DROPS(path) ((void)0)    /* before a delete or a write over: a check looks at what goes */
#endif
#ifndef KEEP_RENAME
#define KEEP_RENAME(from, to) safe_rename(from, to)    /* a check lets it fail */
#endif
#ifndef KEEP_CLOCK
#define KEEP_CLOCK() keep_mono()
#endif

#define KEEP_PATH 1200

/* What there is beside the slots, for Delete Game (a port is never renamed) */
#define KEEP_ENDS { "auto.state.used", "now.state", "base.state", "kept.state", "kept2.state", "kept3.state", \
                    "played.states", "played.states.tmp", "now.state.tmp", \
                    "left.states", "left.states.tmp" }      /* the helper's: how the port left its own files */
/* keep_loading's name for a load nobody knows the end of */
#define KEEP_WHAT "?"

static inline long keep_mono(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec + 1;
}

static inline char *keep_path(const char *stem, const char *name, char out[KEEP_PATH])
{
	snprintf(out, KEEP_PATH, "%s.%s.state", stem, name);
	return out;
}

static inline bool keep_there(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && st.st_size > 0;
}

/* The names of the folder `path` is in, on the card: true after it is a
 * power cut cannot take it back */
static inline bool keep_dir_sync(const char *path)
{
	char dir[KEEP_PATH], *s;
	int  fd;
	bool ok;

	snprintf(dir, sizeof dir, "%s", path);
	if (!(s = strrchr(dir, '/'))) return false;
	*s = '\0';
	if ((fd = open(dir, O_RDONLY | O_CLOEXEC)) < 0) return false;
	/* EINVAL: a filesystem with no sync of folders */
	ok = fsync(fd) == 0 || errno == EINVAL;
	close(fd);
	return ok;
}

#define KEEP_POOL 3
#define KEEP_OWN  7
static const char *const keep_own[KEEP_OWN] = { "kept", "kept2", "kept3", "undo", "auto", "base", "now" };

/* A state's own number: a sum of its signature, the 32 bytes before the 24
 * that end the file (diatom/src/procfile.h). 0: it cannot be read */
static inline unsigned long long keep_id(const char *path)
{
	unsigned long long h = 0xcbf29ce484222325ULL;
	unsigned char b[56];
	size_t n, i;
	FILE  *f = fopen(path, "rb");

	if (!f) return 0;
	if (fseek(f, -(long)sizeof b, SEEK_END) != 0) rewind(f);
	n = fread(b, 1, sizeof b, f);
	if (ferror(f)) n = 0;
	fclose(f);
	for (i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ULL;
	return n ? h : 0;
}

/* Two states of one size and one time that are not one data: their ends
 * differ. Read only when the rest is the same; false when it cannot be told */
static inline bool keep_two(const char *a, const char *b)
{
	const char *ea = strstr(strrchr(a, '/'), ".state"), *eb = strstr(strrchr(b, '/'), ".state");
	unsigned long long ia, ib;
	struct stat sa, sb;

	if (!ea || !eb || ea[6] == 's' || eb[6] == 's') return false;        /* a note, a picture */
	if (stat(a, &sa) || stat(b, &sb) || sa.st_size != sb.st_size || sa.st_mtime != sb.st_mtime) return false;
	return (ia = keep_id(a)) && (ib = keep_id(b)) && ia != ib;
}

/* `left` may be `name`'s own data, both in one folder: it is aside then, and
 * is not to be deleted. 1 it was, 0 it is not, -1 not known */
static inline int keep_twin(const char *left, const char *name)
{
	const char *l, *n;
	int dir = safemove_folder(left, &l), r;

	if (dir < 0) return -1;
	if (keep_two(left, name)) { close(dir); return 0; }
	n = strrchr(name, '/');
	n = n ? n + 1 : name;
	r = leftover_spare_at(dir, l, dir, n);
	if (r) fprintf(stderr, "port states: %s %s\n", left, r > 0 ? "was on another state's data, and is aside"
	                                                     : "may be on another state's data, and stays");
	close(dir);
	return r;
}

/* The same against all of a port's own states, `path` one of its files. An
 * empty one has no data to share: keep_twins has seen to it */
static inline int keep_twin_any(const char *stem, const char *path)
{
	char p[KEEP_PATH];
	int  i, r;

	for (i = 0; i < KEEP_OWN; i++)
		if (strcmp(keep_path(stem, keep_own[i], p), path) && keep_there(p) && (r = keep_twin(path, p))) return r;
	return 0;
}

/* `path` before it is written beside `name`, or before `name` goes: what a
 * cut left there is removed, or aside when it is `name`'s own data */
static inline bool keep_clear(const char *path, const char *name)
{
	const char *l, *n;
	int  dir = safemove_folder(path, &l);
	bool ok;

	if (dir < 0) return false;
	n = strrchr(name, '/');
	n = n ? n + 1 : name;
	ok = leftover_drop_at(dir, l, dir, n) == 0;
	close(dir);
	return ok;
}

/* Before `path` is replaced or deleted: it is set aside where a kept file of
 * its own may be on its data. 1 it was, 0 there is none, -1 not known */
static inline int keep_apart(const char *path)
{
	const char *l;
	int dir = safemove_folder(path, &l), r;

	if (dir < 0) return errno == ENOENT ? 0 : -1;
	r = leftover_apart_at(dir, l);
	close(dir);
	return r;
}

/* `path` goes: deleted, or aside where a kept file of its own may be on its
 * data. 1 aside, 0 deleted or not there, -1 it stays */
static inline int keep_gone(const char *path)
{
	const int r = keep_apart(path);

	return r || unlink(path) == 0 || errno == ENOENT ? r : -1;
}

/* A picture goes: `png`, and the .bmp of before (picname.h) */
static inline void keep_drop_picture(const char *png)
{
	char is[KEEP_PATH], tmp[KEEP_PATH + 8];
	int  i;

	for (i = 0; i < 2; i++) {
		if (!i) snprintf(is, sizeof is, "%s", png);
		else if (!pic_end(png, ".bmp", is, sizeof is)) break;
		snprintf(tmp, sizeof tmp, "%s.tmp", is);
		if (keep_clear(tmp, is)) keep_gone(is);
	}
}

/* Never over a state. An empty file is none */
static inline bool keep_move(const char *from, const char *to)
{
	struct stat st;
	const int  got = stat(to, &st);
	const bool busy = got ? errno != ENOENT : st.st_size > 0;
	bool ok = !busy && (got || unlink(to) == 0);

	/* Renamed and not known to be on the card is renamed: a cut may take it
	 * back, and then all is as before it */
	ok = ok && KEEP_RENAME(from, to) != SAFEMOVE_NOT;
	if (!ok) fprintf(stderr, "port states: %s stays (%s)\n", from, busy ? "its place is taken" : strerror(errno));
	KEEP_STEP();
	return ok;
}

static inline bool keep_drop(const char *stem, const char *path)
{
	const int twin = keep_twin_any(stem, path);
	bool ok = twin > 0;

	if (!twin) {
		KEEP_DROPS(path);
		ok = keep_gone(path) >= 0;
	}
	if (ok) keep_dir_sync(path);
	KEEP_STEP();
	return ok;
}

/* ---- how much play is in a state, and which is newer ---- */

/* Seconds of play, and its number: a newer state has a higher one. LONG_MAX,
 * both: the note says nothing of it */
typedef struct { long sec, nr; } keep_info;

static inline bool keep_known(keep_info is) { return is.nr != LONG_MAX; }

/* The same in the state itself, which the helper was given with the save and
 * signed with the rest: the 24 bytes that end every state (statefile.h's save
 * mark) are free in a port's, "DSRM", four bytes of 0, then the two, eight
 * bytes each, low first. For a note that is lost. */
#define KEEP_SAYS 24
static inline keep_info keep_says(const char *path)
{
	keep_info is = { LONG_MAX, LONG_MAX };
	unsigned long long v[2] = { 0, 0 };
	unsigned char b[KEEP_SAYS];
	FILE *f = fopen(path, "rb");
	bool  ok;
	int   i;

	if (!f) return is;
	ok = fseek(f, -(long)sizeof b, SEEK_END) == 0 && fread(b, sizeof b, 1, f) == 1 && !memcmp(b, "DSRM\0\0\0", 8);
	fclose(f);
	for (i = 7; ok && i >= 0; i--) {
		v[0] = v[0] << 8 | b[8 + i];
		v[1] = v[1] << 8 | b[16 + i];
	}
	/* A place of 0: none was given */
	if (ok && v[1] > 0 && v[0] < LONG_MAX && v[1] < LONG_MAX) is = (keep_info){ (long)v[0], (long)v[1] };
	return is;
}

/* A line is a state's number, its play and its place in the row. "now" for
 * the first: the save under way, NOW's until its own line is there */
static inline keep_info keep_of(const char *stem, const char *path)
{
	char  p[KEEP_PATH], line[128], who[32], id[32];
	const bool now = !strcmp(path, keep_path(stem, "now", p));
	const unsigned long long own = keep_id(path);
	keep_info one, found = { LONG_MAX, LONG_MAX }, coming = found;
	bool  is = false;
	FILE *f;

	snprintf(id, sizeof id, "%016llx", own);
	snprintf(p, sizeof p, "%s.played.states", stem);
	if (!own) return found;
	if (!(f = fopen(p, "r"))) return keep_says(path);
	while (!is && fgets(line, sizeof line, f))
		if (sscanf(line, "%31s %ld %ld", who, &one.sec, &one.nr) == 3 && one.sec >= 0 && one.nr > 0) {
			if (!strcmp(who, "now")) coming = one;
			else if ((is = !strcmp(who, id))) found = one;
		}
	fclose(f);
	if (is) return found;
	if (now && keep_known(coming)) return coming;
	return keep_says(path);
}

/* What keep_now has noted for the save under way; not known, it has none */
static inline keep_info keep_coming(const char *stem)
{
	keep_info is = { LONG_MAX, LONG_MAX }, one;
	char  p[KEEP_PATH], line[128];
	FILE *f;

	snprintf(p, sizeof p, "%s.played.states", stem);
	if (!(f = fopen(p, "r"))) return is;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "now %ld %ld", &one.sec, &one.nr) == 2 && one.sec >= 0 && one.nr > 0) is = one;
	fclose(f);
	return is;
}

static inline long keep_play(const char *stem, const char *path)
{
	return keep_of(stem, path).sec;
}

/* `path` is as `is` says; NULL, what is saved next, and no line for it when
 * its play is not known (below 0). A place of 0 is the one after all that are
 * there. Only the states that are there stay in the note. False: it is not on
 * the card, and the note is as it was */
static inline bool keep_play_note(const char *stem, const char *path, keep_info is)
{
	char  p[KEEP_PATH], tmp[KEEP_PATH + 8], one[KEEP_PATH];
	unsigned long long id = 0;
	long  last = 0;
	bool  ok = true;
	size_t i;
	FILE *f;

	if (path && !(id = keep_id(path))) return false;
	snprintf(p, sizeof p, "%s.played.states", stem);
	snprintf(tmp, sizeof tmp, "%s.tmp", p);
	if (!keep_clear(tmp, p)) return false;
	KEEP_DROPS(tmp);
	if (!(f = fopen(tmp, "we"))) return false;
	for (i = 0; ok && i < KEEP_OWN; i++) {
		keep_info was;

		keep_path(stem, keep_own[i], one);
		if (path && !strcmp(one, path)) continue;
		was = keep_of(stem, one);
		if (!keep_known(was)) continue;
		if (was.nr > last) last = was.nr;
		ok = fprintf(f, "%016llx %ld %ld\n", keep_id(one), was.sec, was.nr) > 0;
	}
	if (!is.nr) is.nr = last + 1;
	if (ok && path) ok = fprintf(f, "%016llx %ld %ld\n", id, is.sec, is.nr) > 0;
	else if (ok && is.sec >= 0) ok = fprintf(f, "now %ld %ld\n", is.sec, is.nr) > 0;
	ok = ok && fflush(f) == 0 && fsync(fileno(f)) == 0;
	if (fclose(f) != 0) ok = false;
	/* A failed one is removed: that it is not the note's data the write was
	 * asked above */
	if (!ok || keep_apart(p) < 0 || KEEP_RENAME(tmp, p) == SAFEMOVE_NOT) { unlink(tmp); return false; }
	KEEP_STEP();
	return true;
}

/* ---- the start that runs ----
 *
 * In `game`, a file in /tmp that goes with the start: the launcher makes it,
 * the menu and portkeys go on with it. One that cannot be read says the
 * least, and with that every state is kept. */
typedef struct {
	int  drawn;          /* it has drawn a frame */
	int  follows;        /* what is played came from auto */
	int  undo_follows;   /* what is in undo did */
	int  loaded;         /* a load was made in this start: undo is its */
	long sec, since;     /* its play: `sec` at `since` */
	char load[16];       /* the state a load asked for, until the port goes on; "-" none */
} keep_game;

static inline void keep_game_read(const char *game, keep_game *g)
{
	FILE *f = fopen(game, "r");

	memset(g, 0, sizeof *g);
	if (!f || fscanf(f, "%d %d %d %d %ld %ld %15s", &g->drawn, &g->follows, &g->undo_follows, &g->loaded,
	                 &g->sec, &g->since, g->load) != 7) {
		memset(g, 0, sizeof *g);
		strcpy(g->load, "-");
	}
	if (f) fclose(f);
}

static inline void keep_game_write(const char *game, const keep_game *g)
{
	char  tmp[KEEP_PATH];
	FILE *f;
	bool  ok;

	snprintf(tmp, sizeof tmp, "%s.tmp", game);
	if (!(f = fopen(tmp, "w"))) { unlink(game); return; }
	ok = fprintf(f, "%d %d %d %d %ld %ld %s\n", g->drawn, g->follows, g->undo_follows, g->loaded, g->sec, g->since,
	             g->load) > 0;
	if (fclose(f) != 0) ok = false;
	if (!ok || rename(tmp, game) != 0) { unlink(tmp); unlink(game); }
}

/* ---- a state too many ---- */

/* More play, and of two alike the newer */
static inline bool keep_more(keep_info a, keep_info b)
{
	return a.sec != b.sec ? a.sec > b.sec : a.nr > b.nr;
}

/* One that this start has tried and could not load (keep_damaged), or whose
 * end cannot be read. Kept beside `game`, not in the note alone: a card that
 * is full takes no note */
static inline bool keep_passed(const char *game, const char *path)
{
	const unsigned long long id = keep_id(path);
	unsigned long long one;
	char  p[KEEP_PATH];
	bool  is = !id;
	FILE *f;

	if (is || !game) return is;
	snprintf(p, sizeof p, "%s.passed", game);
	if (!(f = fopen(p, "r"))) return is;
	while (!is && fscanf(f, "%llx", &one) == 1) is = one == id;
	fclose(f);
	return is;
}

/* The one that may go: of the pool and `x`, never the newest state there is
 * and never one of the two with the most play, nor `held` (a name, or NULL),
 * the oldest. One the note says nothing of is not counted, and never goes.
 * Empty: none may.
 * NOW counts only when it is `x`: otherwise it is being made */
static inline void keep_spare(const char *stem, const char *game, const char *x, const char *held, char out[KEEP_PATH])
{
	char  at[KEEP_OWN][KEEP_PATH];
	keep_info is[KEEP_OWN];
	bool  here[KEEP_OWN], safe[KEEP_OWN] = { false };
	int   i, j, k, newest = -1, spare = -1;

	for (i = 0; i < KEEP_OWN; i++) {
		keep_path(stem, keep_own[i], at[i]);
		here[i] = keep_there(at[i]) && (i < KEEP_OWN - 1 || !strcmp(at[i], x)) &&
		          keep_known(is[i] = keep_of(stem, at[i]));
		if (!here[i]) continue;
		/* Whatever it says of itself: it could not be loaded */
		if (keep_passed(game, at[i])) is[i].sec = 0;
		if (newest < 0 || is[i].nr > is[newest].nr) newest = i;
	}
	for (k = 0; k < 2; k++) {
		for (i = 0, j = -1; i < KEEP_OWN; i++)
			if (here[i] && !safe[i] && (j < 0 || keep_more(is[i], is[j]))) j = i;
		if (j >= 0) safe[j] = true;
	}
	if (newest >= 0) safe[newest] = true;
	for (i = 0; held && i < KEEP_OWN; i++)
		if (!strcmp(keep_own[i], held)) safe[i] = true;
	for (i = 0; i < KEEP_OWN; i++)
		if (here[i] && !safe[i] && (i < KEEP_POOL || !strcmp(at[i], x)) && (spare < 0 || is[i].nr < is[spare].nr))
			spare = i;
	snprintf(out, KEEP_PATH, "%s", spare < 0 ? "" : at[spare]);
}

/* A state nobody goes on from, into the pool. True: `x` is free */
static inline bool keep_aside(const char *stem, const char *game, const char *x)
{
	char p[KEEP_PATH];
	int  i;

	if (!keep_there(x)) return true;
	for (i = 0; i < KEEP_POOL; i++)
		if (!keep_there(keep_path(stem, keep_own[i], p))) return keep_move(x, p);
	keep_spare(stem, game, x, NULL, p);
	if (!p[0] || !keep_drop(stem, p)) return false;
	return !strcmp(p, x) || keep_move(x, p);
}

/* The card is full: the one that may go goes. False: none may, and then
 * nothing is saved. What the player saved is the player's to delete. `held`:
 * the one about to be loaded */
static inline bool keep_clean(const char *stem, const char *game, const char *held)
{
	char u[KEEP_PATH], p[KEEP_PATH];

	keep_spare(stem, game, keep_path(stem, "undo", u), held, p);
	return p[0] && keep_drop(stem, p);
}

/* ---- the resume point ----
 *
 * A port ends in ways a save cannot see: from its own menu, with SELECT and
 * START, by a crash. What was played then is in the port's own save files,
 * and the Auto state, from an earlier end, is older than they are. Resumed,
 * it would put the older files back over them. So an Auto state is good for
 * one start: the start takes it (auto.state.used, on the card before the
 * port runs), and only a save as the port ends gives a new one. */
static inline void keep_used(const char *stem, char out[KEEP_PATH])
{
	snprintf(out, KEEP_PATH, "%s.auto.state.used", stem);
}

static inline bool keep_ready(const char *stem)
{
	char state[KEEP_PATH], used[KEEP_PATH];

	keep_used(stem, used);
	return keep_there(keep_path(stem, "auto", state)) && access(used, F_OK) != 0;
}

/* The start takes the Auto state. False: the mark is not on the card, and
 * then the port must not start with states at all */
static inline bool keep_take(const char *stem)
{
	char used[KEEP_PATH];
	int  fd;
	bool ok;

	keep_used(stem, used);
	if ((fd = open(used, O_WRONLY | O_CREAT | O_CLOEXEC, 0644)) < 0) return false;
	ok = fsync(fd) == 0;
	if (close(fd)) ok = false;
	ok = ok && keep_dir_sync(used);
	KEEP_STEP();
	return ok;
}

static inline void keep_give(const char *stem)
{
	char used[KEEP_PATH];

	keep_used(stem, used);
	keep_drop(stem, used);
}

/* `path`, emptied by a card check that gave the data of two names to the other
 * one, has it back. False: not known */
static inline bool keep_back(const char *stem, int dir, const char *path)
{
	const char *leaf = strrchr(path, '/');
	char   t[KEEP_PATH + 8], p[KEEP_PATH];
	struct stat st, o;
	int    i;

	if (stat(path, &st)) return errno == ENOENT;
	if (st.st_size) return true;
	/* Under the name it was written in */
	snprintf(t, sizeof t, "%s.tmp", path);
	if (keep_there(t)) return safe_rename(t, path) != SAFEMOVE_NOT;
	/* Under another of the port's own, which has the same time: it stays
	 * there. A kept file stays for good, and can be of any age */
	for (i = 0; i < KEEP_OWN; i++)
		if (strcmp(keep_path(stem, keep_own[i], p), path) && !stat(p, &o) && o.st_size && o.st_mtime == st.st_mtime)
			return true;
	return leftover_return_at(dir, leaf ? leaf + 1 : path) >= 0;
}

/* What a cut may have left on one data, before anything moves: two of the
 * port's own states, a state and the file it was written in, a picture and
 * the note and theirs. One of each two goes aside. Auto stays Auto. False:
 * it is not known, and nothing may be moved */
static inline bool keep_twins(const char *stem)
{
	static const char *const FILES[] = { "auto", "undo", "now", "base", "kept", "kept2", "kept3", "1", "2", "3", "4",
	                                     "5", "6" };
	static const char *const ENDS[] = { "state", "png", "bmp" };
	char   p[KEEP_PATH], q[KEEP_PATH], t[KEEP_PATH + 8];
	const char *leaf;
	struct stat st;
	size_t i, j, k, n = sizeof FILES / sizeof FILES[0];
	bool   ok = true;
	int    dir = safemove_folder(stem, &leaf);

	if (dir < 0) return errno == ENOENT;
	/* Each beside the file it was written in; the last is the note. One that
	 * a card check has emptied, its data under the other name, has it back */
	for (i = 0; ok && i <= 3 * n; i++) {
		if (i == 3 * n) snprintf(p, sizeof p, "%s.played.states", stem);
		else snprintf(p, sizeof p, "%s.%s.%s", stem, FILES[i / 3], ENDS[i % 3]);
		snprintf(t, sizeof t, "%s.tmp", p);
		ok = keep_back(stem, dir, p) && keep_twin(t, p) >= 0;
	}
	close(dir);
	for (i = 0; ok && i < KEEP_OWN; i++)
		if (!stat(keep_path(stem, keep_own[i], p), &st) && !st.st_size) ok = unlink(p) == 0;
	for (i = 0; i < KEEP_OWN; i++)
		for (j = i + 1; ok && j < KEEP_OWN; j++)
			if (keep_there(keep_path(stem, FILES[i], p)) && keep_there(keep_path(stem, FILES[j], q)))
				ok = keep_twin(q, p) >= 0;
	/* The helper's own file goes with its next save, whatever it is of */
	for (k = 0; ok && k < n; k++) {
		snprintf(t, sizeof t, "%s.%s.state.tmp", stem, FILES[k]);
		if (keep_there(t)) ok = keep_twin_any(stem, t) >= 0;
	}
	return ok;
}

/* A start: what a power cut left is put right, and the Auto state taken.
 * 1: this start can go on from it; 0: there is none to go on from; -1: it
 * cannot be marked, so no states this time */
static inline int keep_begin(const char *stem, const char *game)
{
	char a[KEEP_PATH], n[KEEP_PATH], b[KEEP_PATH], pic[KEEP_PATH];
	keep_game g = { .load = "-" };
	keep_info is;
	bool ready;

	if (!keep_twins(stem)) return -1;
	ready = keep_ready(stem);
	keep_path(stem, "auto", a);
	keep_path(stem, "now", n);
	keep_path(stem, "base", b);
	if ((ready || keep_there(n) || keep_there(b)) && !keep_take(stem)) return -1;
	if (keep_there(n)) {
		/* By its own number from here on: it gets another name */
		if (keep_known(is = keep_of(stem, n))) keep_play_note(stem, n, is);
		/* Saved for a load or an end that was cut off: the newest play
		 * there is. To be picked by hand, as Auto: whether the port
		 * played on after it nobody knows */
		if (ready) keep_aside(stem, game, n);
		else if (keep_aside(stem, game, a) && keep_move(n, a)) {
			snprintf(pic, sizeof pic, "%s.auto.png", stem);
			keep_drop_picture(pic);
		}
	}
	/* What the game that was cut off came from; with a good Auto state it is
	 * what that one was made from, and waits for it to be gone on from */
	if (!ready && keep_there(b)) {
		if (keep_there(a)) keep_aside(stem, game, b);
		else keep_move(b, a);
	}
	if (game) {
		snprintf(pic, sizeof pic, "%s.passed", game);
		unlink(pic);
		keep_game_write(game, &g);
	}
	return ready;
}

/* The play to count on from. From a state the note says nothing of only what
 * is played now counts: that state itself stays, with what is in it */
static inline long keep_sec(const char *stem, const char *path)
{
	const keep_info is = keep_of(stem, path);

	return keep_known(is) ? is.sec : 0;
}

/* Its first frame. `resumed`: the helper went on from the Auto state, so it
 * was read whole, and what it was made from may go. Not resumed: nobody knows
 * that it can be read, so the state it was made from is kept, and offered */
static inline void keep_drawn(const char *stem, const char *game, bool resumed)
{
	char a[KEEP_PATH], b[KEEP_PATH];
	keep_game g;

	keep_game_read(game, &g);
	/* A load made before anybody could say so is the newer word */
	if (g.drawn || strcmp(g.load, "-")) return;
	keep_path(stem, "auto", a);
	keep_path(stem, "base", b);
	g.drawn = 1;
	g.follows = resumed;
	g.sec = resumed ? keep_sec(stem, a) : 0;
	g.since = KEEP_CLOCK();
	keep_game_write(game, &g);
	if (!keep_there(b)) return;
	if (resumed && keep_known(keep_of(stem, b))) keep_drop(stem, b);
	else keep_aside(stem, game, b);
}

/* ---- saves and loads ---- */

/* Where the game as it is goes, before a load and as it ends. What is there
 * already nobody could place (no answer from the helper): it is kept. NULL:
 * there is no room for it, or none to note what it will be: no save */
static inline char *keep_now(const char *stem, const char *game, char out[KEEP_PATH])
{
	keep_game g;

	keep_game_read(game, &g);
	if (!keep_aside(stem, game, keep_path(stem, "now", out))) return NULL;
	return keep_play_note(stem, NULL, (keep_info){ g.since ? g.sec + KEEP_CLOCK() - g.since : -1, 0 }) ? out : NULL;
}

/* The helper's ask for the save that keep_now made room for at `now`, with
 * its play for the state to say itself (keep_says) */
static inline const char *keep_ask(const char *stem, const char *now, char line[KEEP_PATH + 64])
{
	const keep_info is = keep_coming(stem);

	if (keep_known(is)) snprintf(line, KEEP_PATH + 64, "save %s\t%ld %ld", now, is.sec, is.nr);
	else snprintf(line, KEEP_PATH + 64, "save %s", now);
	return line;
}

/* The helper has said it is whole */
static inline void keep_saved(const char *stem)
{
	char n[KEEP_PATH];
	keep_info is;

	KEEP_STEP();
	if (keep_known(is = keep_of(stem, keep_path(stem, "now", n)))) keep_play_note(stem, n, is);
}

/* The state Undo Load loads, by its name; NULL for none */
static inline const char *keep_undo(const char *stem, const char *game)
{
	const char *best = NULL;
	keep_info is, most = { 0, 0 };
	char p[KEEP_PATH];
	keep_game g;
	int  i;

	keep_game_read(game, &g);
	if (g.loaded && keep_there(keep_path(stem, "undo", p)) && !keep_passed(game, p)) return "undo";
	for (i = 0; i <= KEEP_POOL; i++) {
		if (!keep_there(keep_path(stem, keep_own[i], p)) || keep_passed(game, p)) continue;
		is = keep_of(stem, p);
		if (!best || keep_more(is, most)) {
			best = keep_own[i];
			most = is;
		}
	}
	return best;
}

/* `name` was asked for and cannot be read: it counts as no play, so the next
 * one is offered, and it is the first to go. The file stays until then */
static inline void keep_damaged(const char *stem, const char *game, const char *name)
{
	char p[KEEP_PATH], bad[KEEP_PATH];
	keep_info is;
	FILE *f;
	size_t i;

	for (i = 0; i < KEEP_OWN; i++)
		if (!strcmp(keep_own[i], name)) break;
	if (i == KEEP_OWN || !keep_there(keep_path(stem, name, p))) return;       /* a slot */
	snprintf(bad, sizeof bad, "%s.passed", game);
	if ((f = fopen(bad, "a"))) {
		fprintf(f, "%016llx\n", keep_id(p));
		fclose(f);
	}
	is = keep_of(stem, p);
	is.sec = 0;
	if (!keep_known(keep_of(stem, p))) is.nr = 1;
	keep_play_note(stem, p, is);
}

/* A load of `name` was done, or may have been: what came of it is known only
 * once the port was told to go on (keep_went) */
static inline void keep_loading(const char *game, const char *name)
{
	keep_game g;

	keep_game_read(game, &g);
	snprintf(g.load, sizeof g.load, "%s", name);
	keep_game_write(game, &g);
}

static inline bool keep_waits(const char *game)
{
	keep_game g;

	keep_game_read(game, &g);
	return strcmp(g.load, "-") != 0;
}

/* The port goes on: 1 from the state, 0 from where it was before the load,
 * -1 nobody knows, and then every state stays where it is */
static inline void keep_went(const char *stem, const char *game, int how)
{
	char n[KEEP_PATH], u[KEEP_PATH], x[KEEP_PATH];
	keep_game g;
	int  follows;

	keep_path(stem, "now", n);
	keep_path(stem, "undo", u);
	keep_game_read(game, &g);
	/* The helper gave no answer to the load: the port that goes on may be
	 * either, so what it came from is not known */
	if (!strcmp(g.load, KEEP_WHAT)) how = -1;
	if (how < 0) g.follows = 0;
	if (how == 0) keep_drop(stem, n);          /* the game that plays on */
	if (how == 1 && strcmp(g.load, "-")) {
		const bool undone = !strcmp(g.load, "undo"), was = !strcmp(g.load, "auto");

		keep_path(stem, g.load, x);
		follows = was || (undone && g.loaded && g.undo_follows);
		/* A slot is there to go back to, so only the play since counts */
		g.sec = undone || was || !strncmp(g.load, "kept", 4) ? keep_sec(stem, x) : 0;
		g.since = KEEP_CLOCK();
		/* With no place for it, NOW waits for the next start, and Undo Load
		 * offers what it did */
		g.loaded = keep_aside(stem, game, u) && keep_move(n, u);
		g.undo_follows = g.follows;
		g.follows = follows;
		g.drawn = 1;
	}
	strcpy(g.load, "-");
	keep_game_write(game, &g);
}

/* The port ends, and keep_saved was said: the next start goes on from it.
 * False: it could not get its place. It waits as NOW for the next start */
static inline bool keep_ended(const char *stem, const char *game)
{
	char a[KEEP_PATH], n[KEEP_PATH], b[KEEP_PATH];
	keep_game g;

	keep_game_read(game, &g);
	keep_path(stem, "auto", a);
	keep_path(stem, "now", n);
	/* There only when nobody saw this start's first frame */
	if (!keep_aside(stem, game, keep_path(stem, "base", b))) return false;
	if (keep_there(a) && !(g.follows ? keep_move(a, b) : keep_aside(stem, game, a))) return false;
	if (!keep_move(n, a)) return false;
	keep_give(stem);
	return true;
}

#endif
