/* Persistence.
 *
 * Host-side entirely. The port deals in pixels, samples, buttons and time, and
 * a file is none of those.
 *
 * Two different things live here and they are not variants of each other:
 *
 *   SRAM is the cartridge battery - the GAME's own save. Automatic and not
 *   optional, because losing it is a defect rather than a missing feature.
 *
 *   A save state is a whole-emulator snapshot the game knows nothing about. A
 *   frontend convenience, so it is opt-in and takes an explicit path.
 *
 * Everything here is written whole beside its name and then renamed onto it
 * (write_atomic, srm_write). Measured on the Brick's card:
 * an 8 KB write costs about 8 ms and a 528 KB write about 68 ms, against a
 * 16.6 ms frame budget of which present already takes 8.4 ms. So a save write
 * can NEVER happen on the frame thread; that is what the writer thread is for.
 */
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
#include <time.h>
#include <unistd.h>
#include "diatom_save.h"

#include "cheevos.h"
#include "diatom.h"
#include "gbclock.h"
#include "leftover.h"
#include "onesector.h"
#include "picname.h"
#include "picpng.h"
#include "safemove.h"
#include "procfile.h"
#include "procstate.h"
#include "statefile.h"

/* Long enough that a churning game is not writing constantly, short enough
 * that a hard power cut cannot cost much. Graceful shutdown is covered
 * separately: SIGTERM arrives about 810 ms before death (measured), which is
 * ~95x what an 8 KB flush needs. */
#define WRITE_INTERVAL_US 1000000
/* And at least this between two tries at a save the card did not take: a full
 * card stays full until something is deleted, and each try writes until there
 * is no room. The way out tries whatever the time. */
#define RETRY_INTERVAL_US 10000000

/* A state's file - its header, the core's bytes packed, the achievement
 * trailer - is statefile.c's: here are the core and the card. */

static char        g_sram_path[1024];
/* A cartridge's clock, apart from its battery RAM where the core keeps it
 * apart (RETRO_MEMORY_RTC: both Game Boy cores' MBC3, Snes9x's S-RTC), as
 * RetroArch keeps it: <rom>.rtc beside the .srm, read at the start and
 * written on the way out; none when the core keeps none. An MBC3's in one
 * layout whichever Game Boy core runs the game (src/gbclock.h), any other
 * in the core's own bytes. */
static char        g_rtc_path[1024];
static diatom_core *g_rtc_core;
static gbclock_kind g_rtc_kind;
static uint8_t    *g_sram;        /* the core's buffer; the core owns it */
static uint8_t    *g_shadow;      /* what we last handed to the writer */
static uint8_t    *g_staging;     /* the save asked for, copied under g_mx */
static uint8_t    *g_writing;     /* the one the card is being given, the writer's alone */
static size_t      g_sram_size;
/* What the file had past the core's battery RAM, written back after it at
 * every save. The core knows nothing of these bytes, another does: PicoDrive
 * with its Sega CD RAM cartridge keeps 72 KB, and without it 8, the first of
 * the same file. So the file is written whole, the RAM and then the rest as
 * it was. NULL, and the file is the RAM alone, when it is no longer. */
static uint8_t    *g_tail;
static size_t      g_tail_size;
/* The card could not give all of this game's file, or its length is all that
 * says it is whole (diatom_save_find): it is moved aside, whole, as the first save
 * takes its name (set_aside). The writer's, once its thread
 * runs. */
static bool        g_unread;
static uint64_t    g_last_write;
/* The longest a save of this game took in play, of those the log has. The
 * writer's */
static uint64_t    g_slowest;
/* g_sram_path is this game's: set as its save is read in, kept past its
 * shutdown for the state written after it (the save mark, state_build) */
static bool        g_sram_named;

/* Battery RAM a core sizes only after the game has started: dsperate-lr
 * gives a DS game its save chip at load when DSperate's save list names the
 * game, or when an .srm is there to size it from, and otherwise from the
 * game's first access to the chip - after Diatom asked, at load, and was told
 * there was none. Without a second look that game's progress was never
 * written. So a game with no battery at load is looked at again once a second
 * while it runs, and its chip adopted when one appears. */
static diatom_core    *g_late_core;
static unsigned        g_late_ticks;
#define LATE_EVERY 60
/* Such a game had a file under its save's name at load, one the core took no
 * chip from */
static bool            g_late_file;
/* The card could not say what there is of its save, not at the start either:
 * what is found there later was never seen by the game */
static bool            g_unknown;
/* One of two files of the save's name was not put aside (one_of_two): the
 * player hears of it */
static bool            g_older;
/* The log has had its line about a folder entry in two sectors (tmp_write) */
static bool            g_split_said;
/* What diatom_save_find found beside the save's name, for diatom_save_init.
 * TMP_ASK: the card could not say, and is asked again there */
static enum { TMP_NONE, TMP_NAMED, TMP_AS_IS, TMP_ODD, TMP_ASK } g_found;
/* Nothing is under the save's name, and its .tmp, whole, is all there is of
 * it: the card would not rename it. Not written over before it does. The
 * writer's, as g_unread is */
static bool            g_only;
/* The save's name and a hidden one may be on one data (asides_ask) */
static bool            g_paired;
/* The battery RAM as the game started, for one there was no memory to keep a
 * copy of: whether it has saved, asked as it ends */
static uint64_t        g_first_sum;

static pthread_t       g_writer;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cv = PTHREAD_COND_INITIALIZER;
static pthread_cond_t  g_written_cv = PTHREAD_COND_INITIALIZER;
static bool            g_pending, g_stop, g_running;
/* The last write in play failed, so the shadow is not what the card has: the
 * writer says it, and the save is written again though the game changed
 * nothing since. Atomic: the frame thread looks at it without the lock. */
static int             g_refused;
/* What the player is to hear (diatom_save_failed): once until the card takes
 * a save again (g_told, the writer's once its thread runs), and at the game's
 * end for one it never took. Atomic, as g_refused is. */
static bool            g_told;
static int             g_failed;
static bool            g_busy;   /* the writer has a copy between its hands and the card */
/* The last state asked for was built and the card did not take it
 * (diatom_state_failed) */
static bool            g_state_failed;

/* The game's own battery RAM and clock while its core runs another moment
 * (diatom_save_away): what the card is given meanwhile */
static struct {
	bool     on;
	uint8_t *ram, *rtc;
	size_t   rtc_n;
} g_away;

static uint64_t now_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000ull + t.tv_nsec / 1000;
}

static void logf_(diatom_log_level lvl, const char *fmt, ...)
{
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	diatom_port_log(lvl, buf);
}

/* The name a file has on the card. The card is exFAT: a game's save found
 * by "Sonic the Hedgehog.srm" may be "Sonic The Hedgehog.srm" there (another
 * handheld named the game so, and ZyperOS's Sync shares one name for both),
 * and a rename onto it takes the spelling the file was last looked up by
 * (Linux's exfat, measured 2026-12-12). So the rename is made to the name
 * the card has: `path` with its last name as the card spells it, one look at
 * its folder a path a game (the launcher's Sync renames nothing while a game
 * runs: its Syncthing is stopped). Where the file was looked up by the
 * game's spelling first (a core that opens its save itself) the kernel may
 * still give it that one; the launcher's Sync puts the shared name back as
 * the game ends, before Syncthing goes on (src/synccase.h). */
#define CARD_NAMES 8
static struct { char asked[1024], real[1024]; } g_card[CARD_NAMES];
static int g_ncard;
static pthread_mutex_t g_card_mx = PTHREAD_MUTEX_INITIALIZER;

static void card_path(const char *path, char *out, size_t n)
{
	const char *slash = strrchr(path, '/'), *base = slash ? slash + 1 : path;
	char dir[1024];
	struct stat st;
	struct dirent *e;
	DIR *d;
	bool exact = false, other = false;
	int i;

	pthread_mutex_lock(&g_card_mx);
	for (i = 0; i < g_ncard; i++)
		if (!strcmp(g_card[i].asked, path)) {
			snprintf(out, n, "%s", g_card[i].real);
			pthread_mutex_unlock(&g_card_mx);
			return;
		}
	pthread_mutex_unlock(&g_card_mx);
	snprintf(out, n, "%s", path);
	/* Nothing of the name there in any case: nothing to keep */
	if (stat(path, &st)) return;
	if (slash) snprintf(dir, sizeof dir, "%.*s", slash > path ? (int)(slash - path) : 1, path);
	else snprintf(dir, sizeof dir, ".");
	if ((d = opendir(dir))) {
		while (!exact && (e = readdir(d))) {
			if (!strcmp(e->d_name, base)) exact = true;
			else if (!other && !strcasecmp(e->d_name, base)) {
				snprintf(out, n, "%.*s%s", (int)(base - path), path, e->d_name);
				other = true;
			}
		}
		closedir(d);
	}
	if (exact) snprintf(out, n, "%s", path);
	pthread_mutex_lock(&g_card_mx);
	i = g_ncard < CARD_NAMES ? g_ncard++ : 0;
	snprintf(g_card[i].asked, sizeof g_card[i].asked, "%s", path);
	snprintf(g_card[i].real, sizeof g_card[i].real, "%s", out);
	pthread_mutex_unlock(&g_card_mx);
}

/* 1: `left` may be the data of the file `path` (leftover.h) and is renamed
 * aside. 0: it is not, or one of them is not there. -1: not known */
static int spare(const char *left, const char *path)
{
	const char *leaf, *name = strrchr(path, '/');
	int dir = safemove_folder(left, &leaf), r;

	if (dir < 0) return -1;
	r = leftover_spare_at(dir, leaf, dir, name ? name + 1 : path);
	safemove_close(dir);
	return r;
}

/* Before the name `path` is taken by another file, or removed. A file kept
 * beside it (spare) may be its own data under a second name. So
 * the name goes to a kept one too: 1, it is free. 0: no such one,
 * `path` is as it was. -1: not known, and `path` is to stay as it is */
static int apart(const char *path)
{
	const char *leaf;
	int dir = safemove_folder(path, &leaf), r;

	if (dir < 0) return -1;
	r = leftover_apart_at(dir, leaf);
	safemove_close(dir);
	if (r > 0) logf_(DIATOM_LOG_WARN, "save: %s and one kept beside it may be one: both kept", path);
	return r;
}

/* A numbered kept name that is free, for the file `leaf`: one whose entry has
 * no more pieces than `leaf`'s, so that it stays in its place */
static bool kept_place(int dir, const char *leaf, char *kept, size_t n)
{
	return leftover_free_name(dir, NULL, kept, n) && onesector_pieces(kept) <= onesector_pieces(leaf);
}

/* The name `path`, whose file has just been moved aside, free for a rename that
 * replaces: in a folder with the name twice (onesector_twice) the next one has
 * it now, and goes to a kept name of its own. False when one stays */
static bool freed(const char *path)
{
	const char *leaf;
	char kept[NAME_MAX + 1];
	struct stat st;
	int dir = safemove_folder(path, &leaf), i;
	bool ok = false;

	if (dir < 0) return false;
	for (i = 0; i <= LEFTOVER_ASKED; i++) {
		if (fstatat(dir, leaf, &st, AT_SYMLINK_NOFOLLOW)) {
			ok = errno == ENOENT;
			break;
		}
		if (!kept_place(dir, leaf, kept, sizeof kept) || safemove_new_at(dir, leaf, dir, kept) == SAFEMOVE_NOT) break;
		logf_(DIATOM_LOG_WARN, "save: one more file is named %s: it is now %s", path, kept);
	}
	safemove_close(dir);
	return ok;
}

static void tell(void);

/* `left` under the first free hidden name of no file's (leftover.h): nothing
 * gives that one back or removes it */
static bool hide(const char *left)
{
	const char *leaf;
	char kept[NAME_MAX + 1];
	int dir = safemove_folder(left, &leaf);
	bool ok = dir >= 0 && leftover_free_name(dir, NULL, kept, sizeof kept) &&
	          safemove_at(dir, leaf, dir, kept) != SAFEMOVE_NOT;

	safemove_close(dir);
	if (ok) logf_(DIATOM_LOG_WARN, "save: %s is now %s", left, kept);
	return ok;
}

/* `left`, a file beside `path` (its .tmp, or the newer one), free
 * to be written or replaced: what is there gone, or hidden with `keep`. Two
 * names can be on one data (leftover.h): `left` is asked against `path`
 * and all that is kept beside it, and is renamed aside when it may be one of
 * theirs. False when it stays */
static bool name_free(const char *path, const char *left, bool keep, bool say)
{
	char at[1088];
	struct stat st, was = { 0 };
	int i, r;

	if (lstat(left, &was) && errno == ENOENT) return true;
	r = spare(left, path);
	for (i = -1; !r && i < DIATOM_SAVE_ASIDE_MAX; i++) {
		if (i == -1 ? snprintf(at, sizeof at, "%s.tmp", path) >= (int)sizeof at :
		    i == 0 ? !diatom_save_newer(at, sizeof at, path) : !diatom_save_aside(at, sizeof at, path, i)) break;
		if (!stat(at, &st) && st.st_size && strcmp(at, left)) r = spare(left, at);
	}
	if (!r) r = apart(left);
	if (!r && (keep && was.st_size ? !hide(left) : unlink(left) && errno != ENOENT)) r = -1;
	if (r < 0 && say) logf_(DIATOM_LOG_ERROR, "save: %s stays: %s", left, strerror(errno));
	return r >= 0;
}

/* Whether `file`, in the folder at `dir`, is a hidden one of the save's (`leaf`,
 * `st`) with its length and time: the two may be on one data (leftover.h). A
 * name too long for a hidden one of its own has a numbered one, which names no
 * file */
static bool hidden_twin(int dir, const char *file, const char *leaf, const struct stat *st)
{
	char owner[NAME_MAX + 1], own[NAME_MAX + 1];
	struct stat k;

	return leftover_kept_of(file, owner, sizeof owner) &&
	       (leftover_kept_name(own, sizeof own, leaf, 1) ? !strcasecmp(owner, leaf)
	                                                    : !owner[strspn(owner, "0123456789")]) &&
	       !fstatat(dir, file, &k, AT_SYMLINK_NOFOLLOW) && S_ISREG(k.st_mode) &&
	       k.st_size == st->st_size && k.st_mtime == st->st_mtime;
}

/* The files moved aside before (set_aside), each asked against the save as the
 * game starts: the save and one of them may be on one data (leftover.h).
 * It is seen only while both are as they were found, so before the next save
 * takes the save's name. The save
 * is asked against the hidden ones too, of this start or one before
 * (g_paired) */
static void asides_ask(void)
{
	bool has[DIATOM_SAVE_ASIDE_MAX] = { false };
	char at[1088];
	const char *leaf = strrchr(g_sram_path, '/');
	struct dirent *e;
	struct stat st;
	DIR *d;
	int i, r;

	g_paired = false;
	if (!leaf || stat(g_sram_path, &st) || !st.st_size) return;
	snprintf(at, sizeof at, "%.*s", (int)(leaf - g_sram_path), g_sram_path);
	if (!(d = opendir(at))) {
		logf_(DIATOM_LOG_ERROR, "save: look into %s: %s", at, strerror(errno));
		return;
	}
	while ((e = readdir(d))) {
		if ((i = diatom_save_aside_of(e->d_name, g_sram_path))) has[i] = true;
		if (hidden_twin(dirfd(d), e->d_name, leaf + 1, &st)) g_paired = true;
	}
	closedir(d);
	for (i = 1; i < DIATOM_SAVE_ASIDE_MAX; i++) {
		if (!has[i] || !diatom_save_aside(at, sizeof at, g_sram_path, i) || !(r = spare(at, g_sram_path))) continue;
		if (r > 0) {
			g_paired = true;
			logf_(DIATOM_LOG_WARN, "save: %s may be the save's own data: kept under a hidden name", at);
		}
		else logf_(DIATOM_LOG_ERROR, "save: %s may be the save's own data, and stays: %s", at, strerror(errno));
	}
}

/* `data`, and `tail` after it when there is one, in <path>.tmp (its name in
 * `tmp`), on the card whole, or no such file. `at`, when not 0, is its time */
static bool tmp_write(const char *path, char *tmp, size_t tmp_n, const void *data, size_t n,
                      const void *tail, size_t tail_n, time_t at, bool say)
{
	const struct timespec t[2] = { { .tv_sec = at }, { .tv_sec = at } };
	const char *leaf;
	bool split = false;
	int fd, dir;

	snprintf(tmp, tmp_n, "%s.tmp", path);
	if (!name_free(path, tmp, false, say)) return false;
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	/* Before a byte is in it: on exFAT the entry's change of name is then one
	 * write */
	if (fd >= 0 && (dir = safemove_folder(tmp, &leaf)) >= 0) {
		fd = onesector_new(dir, leaf, fd, &split);
		if (fd >= 0 && split && say && !__atomic_exchange_n(&g_split_said, true, __ATOMIC_RELAXED))
			logf_(DIATOM_LOG_INFO, "save: %s: its folder entry is in two sectors", tmp);
		safemove_close(dir);
	}
	if (fd < 0) {
		if (say) logf_(DIATOM_LOG_ERROR, "save: open %s: %s", tmp, strerror(errno));
		return false;
	}
	if (write(fd, data, n) != (ssize_t)n ||
	    (tail_n && write(fd, tail, tail_n) != (ssize_t)tail_n)) {
		if (say) logf_(DIATOM_LOG_ERROR, "save: write %s: %s", tmp, strerror(errno));
		close(fd);
		unlink(tmp);
		return false;
	}
	/* A card can take the bytes and fail as they are written out: what it has
	 * of the file is then not known, and it takes no save's name */
	if ((at && futimens(fd, t)) || fsync(fd) != 0) {
		if (say) logf_(DIATOM_LOG_ERROR, "save: write out %s: %s", tmp, strerror(errno));
		close(fd);
		unlink(tmp);
		return false;
	}
	close(fd);
	return true;
}

/* A rename, on the card before it answers (safemove.h): until its folder is written
 * out it is in memory alone, and what the caller does next counts on the new
 * name. `written`: tmp_write has just written `from` out */
static int take(const char *from, const char *to, bool written, bool say)
{
	const char *lf, *lt;
	int df = safemove_folder(from, &lf), dt = safemove_folder(to, &lt), r = SAFEMOVE_NOT;

	if (df >= 0 && dt >= 0) r = written ? safemove_synced_at(df, lf, dt, lt) : safemove_at(df, lf, dt, lt);
	safemove_close(df);
	safemove_close(dt);
	if (r != SAFEMOVE_DONE && say)
		logf_(DIATOM_LOG_ERROR, "save: %s %s: %s",
		      r == SAFEMOVE_NOT ? "rename" : "write out the rename to", to, strerror(errno));
	return r;
}

static int name_take(const char *from, const char *to, bool say)
{
	return take(from, to, false, say);
}

/* write, fsync, rename, and the rename written out. The rename is what makes
 * it atomic: the name has the old file or the new one, whole.
 * Renamed onto the name the file has on the card (card_path). */
static bool write_atomic(const char *path, const void *data, size_t n)
{
	char tmp[1088], real[1024];
	int r;

	if (!tmp_write(path, tmp, sizeof tmp, data, n, NULL, 0, 0, true)) return false;
	card_path(path, real, sizeof real);
	if ((r = apart(real)) < 0) {
		logf_(DIATOM_LOG_ERROR, "save: %s stays, and is not written over", real);
		unlink(tmp);
		return false;
	}
	if (r && !freed(real)) {
		/* As a save's (srm_write): the next write clears it (name_free) */
		logf_(DIATOM_LOG_ERROR, "save: %s is another file, and stays; what was written is %s", real, tmp);
		return false;
	}
	r = take(tmp, real, true, true);
	if (r == SAFEMOVE_NOT && access(real, F_OK) == 0) unlink(tmp);
	return r == SAFEMOVE_DONE;
}

bool diatom_write_atomic(const char *path, const void *data, size_t n)
{
	return write_atomic(path, data, n);
}

size_t diatom_pic_write(const char *path, diatom_pic *pic)
{
	size_t   n = pic->n;
	uint8_t *file = n ? pic->px : pic_png(pic->px, pic->w, pic->h, (size_t)pic->w * (size_t)pic->bpp, pic->bpp, &n);

	if (!file || !write_atomic(path, file, n)) n = 0;
	else if (!pic_drop_old(path)) logf_(DIATOM_LOG_ERROR, "save: the picture from before %s stays: %s", path, strerror(errno));
	if (file != pic->px) free(file);
	free(pic->px);
	pic->px = NULL;
	return n;
}

/* A .tmp beside the save as the game starts. One as long as the core's battery
 * RAM may be the newer save, not renamed yet: kept under a
 * hidden name (diatom_save_newer), the last one alone. Its length is all there
 * is to go by, so the save is still the save. As long as the save is enough
 * too: another core's, with less of it. Where it can't have the hidden name it
 * stays as it is. A shorter one is a part; and one that may be the save's own
 * data is name_free's.
 *
 * Nothing is removed as a game starts: a part, and the newer one of a start
 * before, are hidden (hide). A removal reads a file's places in the card's own
 * table, and a game that never saves asks nothing of it. Their names are free all the same, for own_data */
static void tmp_newer(const char *tmp)
{
	char to[1088];
	struct stat t, st;

	if (stat(tmp, &t) == 0 && stat(g_sram_path, &st) == 0 && t.st_size > 0 &&
	    ((size_t)t.st_size >= g_sram_size || t.st_size >= st.st_size) &&
	    (t.st_size != st.st_size || t.st_mtime != st.st_mtime)) {
		if (diatom_save_newer(to, sizeof to, g_sram_path) &&
		    /* the one before it, which may have the same data */
		    name_free(g_sram_path, to, true, true) && name_take(tmp, to, true) != SAFEMOVE_NOT)
			logf_(DIATOM_LOG_WARN, "save: one written after %s had not got its name; kept as %s", g_sram_path, to);
		else
			logf_(DIATOM_LOG_ERROR, "save: one written after %s had not got its name, and stays: %s", g_sram_path, tmp);
		return;
	}
	name_free(g_sram_path, tmp, true, true);
}

/* `from`, a file this game's core did not get whole, whose name a new save
 * wants (`real`, or its .tmp): moved, not written over and not copied, to <rom>.srm.unread beside
 * it (.unread2 and on when one is there, diatom_save_aside). So every byte of it stays as the card has it, those it
 * can't read today too, and it takes no room. The new save is on the card
 * whole under its .tmp name by then (srm_write), so both are there between this
 * and its rename: the next start finds nothing under the save's
 * name and takes the .tmp (diatom_save_find). The new save has the game's name, not
 * the old file: Sync, File Transfer and the resume's save mark go by the
 * name, and would stay with the old file.
 *
 * False when the card will not move it, one that does not open among them:
 * the file stays where it is, and the save waits for a later try. */
static bool set_aside(const char *from, const char *real, bool say)
{
	char to[1088];
	int i;

	for (i = 1; i < DIATOM_SAVE_ASIDE_MAX; i++)
		if (!diatom_save_aside(to, sizeof to, real, i) || access(to, F_OK) != 0) break;
	if (i == DIATOM_SAVE_ASIDE_MAX || errno != ENOENT || name_take(from, to, say) == SAFEMOVE_NOT) {
		if (say) logf_(DIATOM_LOG_ERROR, "save: %s stays, and is not written over", from);
		return false;
	}
	logf_(DIATOM_LOG_WARN, "save: %s is not written over; kept as %s", from, to);
	return true;
}

/* The game's battery save, `data`, and the end its file had */
static bool srm_write(const void *data, bool say)
{
	char tmp[1088], real[1024];
	struct stat now;
	int r;

	card_path(g_sram_path, real, sizeof real);
	if (g_only) {
		struct stat st;

		snprintf(tmp, sizeof tmp, "%s.tmp", g_sram_path);
		r = diatom_save_look(tmp, &st);
		/* A part never has the save's name: until the new save has it
		 * the part would be taken for the save. 0: there is none after all,
		 * the card could not say so before (diatom_save_find) */
		if (r > 0 && (size_t)st.st_size < g_sram_size) {
			if (!set_aside(tmp, real, say)) return false;
			g_unread = false;
		} else if (r && name_take(tmp, real, say) == SAFEMOVE_NOT) return false;
		g_only = false;
	} else if (g_unread) {
		/* Beside a file the card can't read, a whole .tmp is the save that
		 * was to take its place: kept as well */
		struct stat st;

		snprintf(tmp, sizeof tmp, "%s.tmp", g_sram_path);
		if (stat(tmp, &st) == 0 && (size_t)st.st_size >= g_sram_size && !set_aside(tmp, real, say)) return false;
	}
	if (!tmp_write(g_sram_path, tmp, sizeof tmp, data, g_sram_size, g_tail, g_tail_size, 0, say)) return false;
	r = apart(real);
	/* A file the card could not say of at the start may be none, and there is
	 * nothing to move */
	if (!r && g_unread && diatom_save_look(real, &now)) r = set_aside(real, real, say) ? 1 : -1;
	if (r > 0 && !freed(real)) {
		/* The game's own file has another name now, and the .tmp is all there
		 * is of this save: it stays. The next try, or the next start, keeps
		 * it, and moves what has the name (set_aside) */
		if (say) logf_(DIATOM_LOG_ERROR, "save: %s is another file, and stays; the save is %s", real, tmp);
		g_unread = true;
		return false;
	}
	if (r < 0) {
		if (r < 0 && say) logf_(DIATOM_LOG_ERROR, "save: %s stays, and is not written over", real);
		unlink(tmp);
		return false;
	}
	g_unread = false;
	r = take(tmp, real, true, say);
	/* With no file under the save's name the .tmp is all there is of it: it
	 * stays, and the next try or the next start gives it its name */
	if (r == SAFEMOVE_NOT) {
		if (access(real, F_OK) == 0) unlink(tmp);
		else g_only = true;
	}
	return r == SAFEMOVE_DONE;
}

/* The save has data of its own on the card, so its hidden ones (hidden_twin)
 * are no pair of it any more: two seconds later, as FAT keeps even ones. The
 * save's own time stays. Cut off or refused, the next start finds a pair and
 * copies once more */
static void unpair(const struct stat *st)
{
	const struct timespec t[2] = { { .tv_sec = st->st_mtime + 2 }, { .tv_sec = st->st_mtime + 2 } };
	const char *leaf;
	int dir = safemove_folder(g_sram_path, &leaf), fd;
	struct dirent *e;
	DIR *d = dir < 0 ? NULL : fdopendir(dir);

	if (!d) {
		logf_(DIATOM_LOG_ERROR, "save: look beside %s: %s", g_sram_path, strerror(errno));
		safemove_close(dir);
		return;
	}
	while ((e = readdir(d))) {
		if (!hidden_twin(dir, e->d_name, leaf, st)) continue;
		fd = openat(dir, e->d_name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
		if (fd < 0 || futimens(fd, t) || fsync(fd))
			logf_(DIATOM_LOG_ERROR, "save: the time of %s: %s", e->d_name, strerror(errno));
		safemove_close(fd);
	}
	closedir(d);
}

/* A save that may be on one data with a hidden file gets data of its own as
 * the game starts: Sync, File Transfer and a computer replace or delete it by
 * its name alone, and the hidden one is to stay as it is. The
 * same bytes and the same time, which Sync and the resume's save mark go by;
 * then the hidden ones get another time (unpair). What can't be done now, the
 * next save does (srm_write), or the next start */
static void own_data(void)
{
	char tmp[1088], real[1024];
	struct stat st;
	uint8_t *d;
	FILE *f;
	size_t got = 0;
	int r;

	if (!g_paired) return;
	snprintf(tmp, sizeof tmp, "%s.tmp", g_sram_path);
	if (!lstat(tmp, &st) || errno != ENOENT) return;     /* one that stays: its name is not free */
	if (stat(g_sram_path, &st) || !(d = malloc((size_t)st.st_size))) return;
	if ((f = fopen(g_sram_path, "rb"))) {
		got = fread(d, 1, (size_t)st.st_size, f);
		fclose(f);
	}
	if (got != (size_t)st.st_size)
		logf_(DIATOM_LOG_ERROR, "save: only %zu of the %lld bytes of %s can be read",
		      got, (long long)st.st_size, g_sram_path);
	else if (tmp_write(g_sram_path, tmp, sizeof tmp, d, got, NULL, 0, st.st_mtime, true)) {
		card_path(g_sram_path, real, sizeof real);
		r = spare(real, real);
		if (r < 0) {
			logf_(DIATOM_LOG_ERROR, "save: %s stays, and is not written over", real);
			unlink(tmp);
		} else if (r && !freed(real)) {
			/* Its own file has a kept name, and another one the save's: the
			 * next save moves that one (srm_write) */
			logf_(DIATOM_LOG_ERROR, "save: %s is another file, and stays", real);
			g_unread = true;
			tell();
		} else if ((r = take(tmp, real, true, true)) != SAFEMOVE_NOT) {
			if (r == SAFEMOVE_DONE) unpair(&st);
			logf_(DIATOM_LOG_INFO, "save: %s has data of its own again", real);
		} else if (access(real, F_OK) == 0) unlink(tmp);
		else g_only = g_unread = true;
	}
	free(d);
}

static uint8_t *read_whole(const char *path, size_t *n);

static void tell(void)
{
	if (g_told) return;
	g_told = true;
	__atomic_store_n(&g_failed, 1, __ATOMIC_RELEASE);
}

const char *diatom_save_failed(void)
{
	return __atomic_exchange_n(&g_failed, 0, __ATOMIC_ACQ_REL) ? g_sram_path : NULL;
}

/* The same, and how long it took: the write, its fsyncs and the rename. In
 * play the log has a game's first and one that took twice the longest before
 * it, not each: a NES game saves every second, and the log is on the card
 * too. No name in the line, only how slow the card is */
static bool srm_write_play(const void *data, bool say)
{
	uint64_t took = now_us();

	if (!srm_write(data, say)) return false;
	took = now_us() - took;
	if (g_slowest && took < g_slowest * 2) return true;
	g_slowest = took ? took : 1;
	logf_(DIATOM_LOG_INFO, "save: %zu bytes written in %.1f ms", g_sram_size + g_tail_size, took / 1000.0);
	return true;
}

static void *writer(void *arg)
{
	pthread_mutex_lock(&g_mx);
	for (;;) {
		uint8_t *give;
		bool ok, say;

		while (!g_pending && !g_stop)
			pthread_cond_wait(&g_cv, &g_mx);
		if (g_stop && !g_pending) break;
		g_pending = false;
		/* The two copies change places, so a save made while the card is busy
		 * with this one - a card can stop for longer than the interval - goes
		 * into the other, and is written next */
		give = g_staging;
		g_staging = g_writing;
		g_writing = give;
		g_busy = true;
		pthread_mutex_unlock(&g_mx);

		/* A full card's refusal said once, not at every try after it */
		say = !__atomic_load_n(&g_refused, __ATOMIC_ACQUIRE);
		ok = srm_write_play(g_writing, say);
		if (ok && !say) logf_(DIATOM_LOG_INFO, "save: the card takes it again: %s", g_sram_path);
		__atomic_store_n(&g_refused, !ok, __ATOMIC_RELEASE);
		if (ok) g_told = false;
		else tell();

		pthread_mutex_lock(&g_mx);
		g_busy = false;
		pthread_cond_broadcast(&g_written_cv);
	}
	pthread_mutex_unlock(&g_mx);
	return arg;
}

/* This game's files in `dir`: its battery save and its clock, named as
 * ZyperOS's launcher finds them (include/diatom_save.h) */
static void name_files(const char *dir, const char *rom_path)
{
	diatom_save_file(g_sram_path, sizeof g_sram_path, dir, rom_path, ".srm");
	diatom_save_file(g_rtc_path, sizeof g_rtc_path, dir, rom_path, ".rtc");
	g_sram_named = true;
}

/* An MBC3's clock that came at the end of the battery save, where VBA-M,
 * BGB, SameBoy and mGBA's own builds keep it (the 48 or 44 bytes after the
 * battery RAM, src/gbclock.h): a .sav from one of them, when the card has
 * no .rtc. Its battery RAM is read as any longer file is, the part that
 * fits (diatom_save_init), and the footer stays in the file (g_tail): the
 * .rtc written on the way out is the clock from then on. */
static void rtc_from_save(diatom_core *c, uint8_t *d, size_t n)
{
	size_t ram = c->get_memory_size(RETRO_MEMORY_SAVE_RAM);
	uint8_t tail[GBCLOCK_FOOTER];
	struct stat st;
	size_t len;
	FILE *f;

	if (!ram || stat(g_sram_path, &st) || (size_t)st.st_size <= ram) return;
	len = (size_t)st.st_size - ram;
	if ((len != GBCLOCK_FOOTER && len != GBCLOCK_FOOTER - 4) || !(f = fopen(g_sram_path, "rb")))
		return;
	if (fseek(f, (long)ram, SEEK_SET) == 0 && fread(tail, 1, len, f) == len &&
	    diatom_gbclock_in(g_rtc_kind, d, n, tail, len, (int64_t)time(NULL)))
		logf_(DIATOM_LOG_INFO, "save: the cartridge's clock from the end of %s", g_sram_path);
	fclose(f);
}

/* A clock the card can't read is not written over either */
static void rtc_left(void)
{
	logf_(DIATOM_LOG_ERROR, "save: %s can't be read; left as it is", g_rtc_path);
	g_rtc_core = NULL;
}

/* A clock written whole that has not got its name, with none under it: as a
 * save's (diatom_save_find). As long as the card keeps one, `n` or a footer */
static void rtc_find(size_t n)
{
	char tmp[1088];
	struct stat st;

	snprintf(tmp, sizeof tmp, "%s.tmp", g_rtc_path);
	if (stat(g_rtc_path, &st) && errno == ENOENT && !stat(tmp, &st) && S_ISREG(st.st_mode) &&
	    st.st_size == (off_t)(g_rtc_kind == GBCLOCK_RAW ? n : GBCLOCK_FOOTER))
		name_take(tmp, g_rtc_path, true);
}

/* The cartridge's clock read in, when the core keeps one apart and the
 * card has it. An MBC3's in either Game Boy core's layout is turned into the
 * running core's (src/gbclock.h); any other clock is the core's own bytes,
 * and a size that differs is another layout, not read. */
static void rtc_load(diatom_core *c)
{
	size_t n = c->get_memory_size(RETRO_MEMORY_RTC);
	uint8_t *d = c->get_memory_data(RETRO_MEMORY_RTC);
	struct retro_system_info si;
	uint8_t buf[GBCLOCK_FOOTER];
	FILE *f;
	long len;
	bool taken;

	g_rtc_core = n && d ? c : NULL;
	g_rtc_kind = GBCLOCK_RAW;
	if (!g_rtc_core) return;
	memset(&si, 0, sizeof si);
	c->get_system_info(&si);
	g_rtc_kind = diatom_gbclock_kind(si.library_name, n);
	rtc_find(n);
	if (!(f = fopen(g_rtc_path, "rb"))) {
		if (errno != ENOENT) rtc_left();
		if (g_rtc_kind != GBCLOCK_RAW) rtc_from_save(c, d, n);
		return;
	}
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (g_rtc_kind == GBCLOCK_RAW)
		taken = len == (long)n && fread(d, 1, n, f) == n;
	else
		taken = len > 0 && len <= (long)sizeof buf && fread(buf, 1, (size_t)len, f) == (size_t)len &&
		       diatom_gbclock_in(g_rtc_kind, d, n, buf, (size_t)len, (int64_t)time(NULL));
	if (taken)
		logf_(DIATOM_LOG_INFO, "save: the cartridge's clock from %s", g_rtc_path);
	else
		logf_(DIATOM_LOG_WARN, "save: %s is %ld bytes, the core keeps %zu; not read",
		      g_rtc_path, len, n);
	/* The card could not give all of it; one of another layout is no such file */
	if (len < 0 || ferror(f)) rtc_left();
	fclose(f);
}

/* And written out, on every way out (diatom_save_shutdown): an MBC3's as the
 * card keeps it, any other as the core keeps it */
static void rtc_flush(void)
{
	uint8_t out[GBCLOCK_FOOTER];
	size_t n;
	uint8_t *d;

	if (!g_rtc_core) return;
	n = g_rtc_core->get_memory_size(RETRO_MEMORY_RTC);
	d = g_rtc_core->get_memory_data(RETRO_MEMORY_RTC);
	if (!n || !d) return;
	if (g_away.on) {
		if (n != g_away.rtc_n) return;
		d = g_away.rtc;
	}
	if (g_rtc_kind != GBCLOCK_RAW) {
		n = diatom_gbclock_out(g_rtc_kind, d, n, out, (int64_t)time(NULL));
		d = out;
	}
	if (n && write_atomic(g_rtc_path, d, n))
		logf_(DIATOM_LOG_INFO, "save: the cartridge's clock to %s", g_rtc_path);
}

/* The end of a file longer than the core's battery RAM, kept (g_tail): what
 * the card can read of it. False when there is no memory for it: the file is
 * then not to be written, as when there is none for the RAM's copies. */
static bool tail_load(FILE *f, long len)
{
	size_t n;

	if (len <= 0 || (size_t)len <= g_sram_size) return true;
	n = (size_t)len - g_sram_size;
	if (!(g_tail = malloc(n))) return false;
	g_tail_size = fseek(f, (long)g_sram_size, SEEK_SET) ? 0 : fread(g_tail, 1, n, f);
	return true;
}

/* The save's name twice in its folder (onesector_twice), or more often: the
 * one a look-up finds is compared with those behind it, one after the other.
 * The newer by its time has the name in the end, and each other one is kept
 * aside, whole. An empty one is never the newer, and with one time on both it
 * is the one found first. Nothing is changed where there is a .tmp already,
 * another write's, or no kept name is free.
 *
 * Those behind can be asked only once the one found has another name. So it is
 * first written again as the .tmp, with its time, and the .tmp takes the name
 * only where it is free: until then no rename touches it. What a refused
 * rename leaves is whole, under one of the names, and the player hears of it
 * (g_older).
 *
 * True: one from behind has the name now, and may not be the last */
static bool one_of_two(const char *path)
{
	struct stat found, other, st;
	char first[NAME_MAX + 1], kept[NAME_MAX + 1], tmp[1088], real[1024];
	const char *leaf, *aside, *back;
	uint8_t *data = NULL;
	bool newer = false;
	size_t n = 0;
	int dir = safemove_folder(path, &leaf), r;

	if (dir < 0) return false;
	if (!onesector_twice(dir, leaf) || lstat(path, &found) || !S_ISREG(found.st_mode)) goto out;
	/* The card's spelling, while the one found has it */
	card_path(path, real, sizeof real);
	back = strrchr(real, '/');
	back = back ? back + 1 : real;
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	aside = strrchr(tmp, '/');
	aside = aside ? aside + 1 : tmp;
	/* A .tmp that is this one's, of a start before: out of the way, whole */
	if (!lstat(tmp, &st) && found.st_size && st.st_size == found.st_size && st.st_mtime == found.st_mtime)
		name_free(path, tmp, true, true);
	if (!lstat(tmp, &st) || errno != ENOENT) {
		logf_(DIATOM_LOG_WARN, "save: two files are named %s, and both stay: there is a %s", path, aside);
		goto out;
	}
	if (!kept_place(dir, leaf, first, sizeof first)) {
		logf_(DIATOM_LOG_WARN, "save: two files are named %s, and both stay: no name to keep one under", path);
		goto out;
	}
	if (found.st_size &&
	    (!(data = read_whole(path, &n)) || n != (size_t)found.st_size ||
	     !tmp_write(path, tmp, sizeof tmp, data, n, NULL, 0, found.st_mtime, true))) {
		logf_(DIATOM_LOG_WARN, "save: two files are named %s, and both stay: no second one of the first", path);
		goto out;
	}
	if ((r = safemove_new_at(dir, leaf, dir, first)) == SAFEMOVE_NOT) {
		const int err = errno;

		logf_(DIATOM_LOG_ERROR, "save: two files are named %s, and both stay: %s", path, strerror(err));
		/* Refused before a change: the one it was read from is as it was. With
		 * another answer that is not known, and the .tmp stays (tmp_newer) */
		if (n && err == EEXIST) unlink(tmp);
		goto out;
	}
	/* The name is the next one's now */
	while (!lstat(path, &other)) {
		newer = !n || (other.st_size && onesector_newer(&other, &found));
		if (newer) {
			logf_(DIATOM_LOG_WARN, "save: two files are named %s: the newer is the save, the other is now %s", path, first);
			/* Its file is under the kept name, on the card */
			if (n && r == SAFEMOVE_DONE) unlink(tmp);
			goto out;
		}
		if (!kept_place(dir, leaf, kept, sizeof kept) || safemove_new_at(dir, leaf, dir, kept) == SAFEMOVE_NOT) {
			logf_(DIATOM_LOG_ERROR, "save: two files are named %s, and one stays as %s: %s", path, tmp, strerror(errno));
			g_older = true;
			goto out;
		}
		logf_(DIATOM_LOG_WARN, "save: two files are named %s: the newer is the save, the other is now %s", path, kept);
	}
	/* Only where the name is free: the card may not have said what has it.
	 * Refused, it is a whole .tmp: taken as one below, or kept (tmp_newer) */
	if (n && safemove_new_at(dir, aside, dir, back) == SAFEMOVE_NOT) {
		const int err = errno;

		logf_(DIATOM_LOG_ERROR, "save: two files are named %s, and one stays as %s: %s", path, tmp, strerror(err));
		g_older = lstat(path, &other) ? errno != ENOENT : !other.st_size || !onesector_newer(&other, &found);
	}
out:
	free(data);
	safemove_close(dir);
	return newer;
}

/* A save written whole that never got its name, with nothing under the
 * save's name and the .tmp alone. It is written out before anything touches the save's name
 * (tmp_write), so with nothing there it is the save, and is given its name:
 * before the core loads the game, since some look for the file themselves as
 * they do (dsperate-lr takes the size of a game's chip from it).
 * Its length does not say that every byte is there, so it is not written over
 * either: the first save the game makes after it moves it aside (set_aside).
 * Where the card will not rename it, it is read as it is, and stays the only
 * one until the card does (g_only); and so is one the card can't say of.
 *
 * A first save ever has no other to stay in its place while it is written, and
 * the .tmp can be a part of one. Such a core would take the part's
 * length for the chip's: only a length a save chip has, a power of two, is
 * named here. Any other waits for the size the core says (TMP_ODD). */
void diatom_save_find(const char *save_dir, const char *rom_path)
{
	char tmp[1088];
	struct stat st;
	int r;

	g_found = TMP_NONE;
	if (!rom_path) return;
	name_files(save_dir, rom_path);
	snprintf(tmp, sizeof tmp, "%s.tmp", g_sram_path);
	g_older = g_split_said = false;
	for (r = 0; r < LEFTOVER_ASKED && one_of_two(g_sram_path); r++) { }
	/* An empty file is no save either */
	if ((r = diatom_save_look(g_sram_path, &st)) < 0) {
		g_found = TMP_ASK;
		return;
	}
	if (r && st.st_size) return;
	if ((r = diatom_save_look(tmp, &st)) < 0) {
		g_found = TMP_AS_IS;
		return;
	}
	if (!r || !S_ISREG(st.st_mode) || st.st_size == 0) {
		/* Emptied, with its data under a kept name:
		 * the data takes its name back (leftover.h) */
		const char *leaf;
		int dir = safemove_folder(g_sram_path, &leaf);

		if (dir < 0) return;
		if (leftover_return_at(dir, leaf) > 0)
			logf_(DIATOM_LOG_WARN, "save: %s was empty: its data, kept beside it, is back", g_sram_path);
		safemove_close(dir);
		return;
	}
	if (st.st_size & (st.st_size - 1)) {
		g_found = TMP_ODD;
		return;
	}
	g_found = name_take(tmp, g_sram_path, true) == SAFEMOVE_NOT ? TMP_AS_IS : TMP_NAMED;
	logf_(DIATOM_LOG_WARN, "save: no %s, and a save beside it that had not got its name: taken", g_sram_path);
}

/* All of them or none: NULL, the game is saved as it ends */
static bool buffers_make(size_t n)
{
	g_shadow  = malloc(n);
	g_staging = malloc(n);
	g_writing = malloc(n);
	if (g_shadow && g_staging && g_writing) return true;
	free(g_shadow); free(g_staging); free(g_writing);
	g_shadow = g_staging = g_writing = NULL;
	return false;
}

static void buffers_free(void)
{
	free(g_shadow); free(g_staging); free(g_writing); free(g_tail);
	g_shadow = g_staging = g_writing = g_tail = NULL;
	g_tail_size = 0;
	g_unread = g_only = false;
}

static const uint8_t *ram_now(void) { return g_away.on ? g_away.ram : g_sram; }

/* FNV-1a of the battery RAM */
static uint64_t ram_sum(void)
{
	const uint8_t *ram = ram_now();
	uint64_t h = 0xcbf29ce484222325u;
	size_t i;

	for (i = 0; i < g_sram_size; i++) h = (h ^ ram[i]) * 0x100000001b3u;
	return h;
}

/* Whether the game has saved since its file was written, or read */
static bool ram_differs(void)
{
	return g_shadow ? memcmp(ram_now(), g_shadow, g_sram_size) != 0 : ram_sum() != g_first_sum;
}

/* The writer's thread. Without it, and without its copies, the game is saved
 * as it ends and not before, which the player hears of. */
static void writer_start(bool memory)
{
	if (memory && pthread_create(&g_writer, NULL, writer, NULL) == 0) {
		g_running = true;
		return;
	}
	logf_(DIATOM_LOG_ERROR, "save: no %s; this game is saved as it ends only", memory ? "writer thread" : "memory");
	tell();
}

/* A multiple of 16 with the high half that this kernel's addresses have:
 * 0xaaaa, 0xaaab or 0xffff with 48 bits of address, 0x55 or 0x7f with 39
 * (TrimUI's own kernels) */
static bool is_address(const uint8_t *b)
{
	uint32_t low = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
	uint32_t high = b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24;

	return low && !(low & 15) &&
	       (high == 0xaaaa || high == 0xaaab || high == 0xffff || high == 0x55 || high == 0x7f);
}

/* A file that is no PlayStation card: as long as one, with two such numbers
 * (is_address) where a card has its "MC", and no block of it in use. After its
 * first 128 bytes a card has fifteen entries of 128, one for each block of
 * 8 KB, and an entry's first byte is 0x5x with a save in the block:
 * PCSX-ReARMed's own BIOS finds a save by that alone (buopen,
 * libpcsxcore/psxbios.c). So there is no save in such a file, and a game that
 * formats no card could never make one.
 *
 * All of it together, and only for that core. A card with one block in use is
 * read in, as a game's save can be on it. A free one is not asked for: a stray
 * byte can look like it, and there is no save in a free block. Any other
 * core's file is read in, whatever it begins with: a save can stand behind it.
 *
 * One of nothing but zeros is no card either: every byte of it is looked at,
 * and one that is not zero has it read in.
 *
 * Which of the two it is, for the log; NULL for any other file. */
#define PS_CARD  0x20000
#define PS_ENTRY 0x80
static const char *no_card(diatom_core *c, FILE *f)
{
	struct retro_system_info si;
	uint8_t b[16 * PS_ENTRY];
	bool none, zeros = true;
	size_t n, all = 0;
	int i;

	if (g_sram_size != PS_CARD || !c->get_system_info) return NULL;
	memset(&si, 0, sizeof si);
	c->get_system_info(&si);
	if (!si.library_name || strcmp(si.library_name, "PCSX-ReARMed")) return NULL;
	none = fread(b, 1, sizeof b, f) == sizeof b && is_address(b) && is_address(b + 8) &&
	       fseek(f, 0, SEEK_END) == 0 && ftell(f) == PS_CARD;
	for (i = 1; none && i < 16; i++)
		none = (b[i * PS_ENTRY] & 0xf0) != 0x50;
	rewind(f);
	while (!none && zeros && (n = fread(b, 1, sizeof b, f)) > 0) {
		all += n;
		while (n) if (b[--n]) zeros = false;
	}
	rewind(f);
	return none ? "not a card's first bytes" : zeros && all == PS_CARD ? "nothing but zeros" : NULL;
}

bool diatom_save_init(diatom_core *c, const char *save_dir, const char *rom_path)
{
	FILE *f;
	char tmp[1088];
	struct stat st;
	const char *from, *none = NULL;
	bool whole = true, cut_short = false, memory;
	int found;

	/* A new game: its files' names looked at again (card_path) */
	pthread_mutex_lock(&g_card_mx);
	g_ncard = 0;
	pthread_mutex_unlock(&g_card_mx);
	g_sram_named = false;
	g_told = false;
	g_failed = 0;
	g_slowest = 0;
	g_late_file = false;
	/* Its core loads the game between the two: a card that answers by now
	 * says what there is, a save with its name still to come among it */
	if (g_found == TMP_ASK) diatom_save_find(save_dir, rom_path);
	g_unknown = g_found == TMP_ASK;
	found = g_unknown ? TMP_NONE : g_found;
	g_found = TMP_NONE;
	if (!c->get_memory_data || !c->get_memory_size || !rom_path) return true;

	g_sram_size = c->get_memory_size(RETRO_MEMORY_SAVE_RAM);
	g_sram      = c->get_memory_data(RETRO_MEMORY_SAVE_RAM);

	/* Measured: SRAM size is per GAME, not per system. Probotector reports 0,
	 * Final Fantasy on the same core reports 8 KB. A game with no battery must
	 * produce no file at all rather than an empty one. */
	name_files(save_dir, rom_path);
	rtc_load(c);

	g_late_core = NULL;
	if (!g_sram_size || !g_sram) {
		logf_(DIATOM_LOG_INFO, "save: no battery in this game, or none yet");
		g_sram_size = 0;
		g_late_core = c;
		g_late_ticks = 0;
		g_late_file = diatom_save_look(g_sram_path, &st) != 0;
		g_only = found == TMP_AS_IS || found == TMP_ODD;
		asides_ask();
		own_data();
		return true;
	}

	snprintf(tmp, sizeof tmp, "%s.tmp", g_sram_path);
	if (found == TMP_ODD && stat(tmp, &st) == 0 && (size_t)st.st_size >= g_sram_size)
		found = name_take(tmp, g_sram_path, true) == SAFEMOVE_NOT ? TMP_AS_IS : TMP_NAMED;
	from = found == TMP_AS_IS || found == TMP_ODD ? tmp : g_sram_path;
	/* One that had not got its name and is shorter than the core's battery
	 * RAM is not whole: no save to start from, and kept */
	if (found != TMP_NONE && stat(from, &st) == 0 && (size_t)st.st_size < g_sram_size) {
		logf_(DIATOM_LOG_ERROR, "save: %s is %lld of the core's %zu bytes, not whole; not read",
		      from, (long long)st.st_size, g_sram_size);
		tell();
		if (set_aside(from, g_sram_path, true)) {
			found = TMP_NONE;
			/* One more of the name that stays is not this game's to replace */
			if (!freed(g_sram_path)) g_unread = true;
		}
		cut_short = true;
	}
	f = cut_short ? NULL : fopen(from, "rb");
	if (!f && !cut_short && (errno != ENOENT || g_unknown)) {
		/* There, and not to be had: no reason to take it for none. Nor is a
		 * card that could say nothing till now: a .tmp of its can be there */
		logf_(DIATOM_LOG_ERROR, "save: open %s: %s", g_sram_path, strerror(errno));
		g_unread = true;
	}
	if (f && (none = no_card(c, f))) {
		/* The game has the card in its core, as one with no file has. The
		 * file stays under its name until the game saves, and is moved aside
		 * whole then (set_aside): nothing changes on the memory card for a
		 * game that is only looked at, and a resume point still finds the
		 * file it was made with */
		logf_(DIATOM_LOG_WARN, "save: %s is no PlayStation card, %s: not read in", from, none);
		g_unread = true;
		fclose(f);
		f = NULL;
	}
	if (f) {
		size_t got = fread(g_sram, 1, g_sram_size, f);
		long len;

		fseek(f, 0, SEEK_END);
		len = ftell(f);
		whole = tail_load(f, len);
		g_unread = len < 0 || got + g_tail_size != (size_t)len;
		if (g_unread)
			logf_(DIATOM_LOG_ERROR, "save: only %zu of the %ld bytes of %s can be read",
			      got + g_tail_size, len, g_sram_path);
		if ((size_t)len != g_sram_size)
			/* Another core's, or this one's before it changed its layout.
			 * Load what fits and say so: a partial load usually still yields
			 * a working save, whereas refusing guarantees the player loses
			 * it. What does not fit stays in the file (g_tail). */
			logf_(DIATOM_LOG_WARN,
			      "save: %s is %ld bytes, core wants %zu; loaded %zu, kept %zu",
			      g_sram_path, len, g_sram_size, got, g_tail_size);
		else
			logf_(DIATOM_LOG_INFO, "save: loaded %zu bytes from %s",
			      got, g_sram_path);
		fclose(f);
	}
	/* What a write not finished left beside a save that is whole goes from its
	 * name: with the save deleted later it would come back in its place */
	if (found == TMP_NONE && !g_unread && access(g_sram_path, F_OK) == 0) tmp_newer(tmp);
	asides_ask();
	/* An empty file is no save, and none was beside it (diatom_save_find): it
	 * had one before */
	if (found == TMP_NONE && !cut_short && stat(g_sram_path, &st) == 0 && st.st_size == 0) {
		logf_(DIATOM_LOG_ERROR, "save: %s is empty", g_sram_path);
		tell();
	}
	/* The player hears why the game is not where it was, too; not of a file
	 * the memory card gave whole, as what is said is to look at that one */
	if ((g_unread && !none) || g_older) tell();
	/* Not to be written over: diatom_save_find. Nor a file whose end there
	 * is no memory for */
	if (!whole) tell();
	if (found != TMP_NONE || !whole) g_unread = true;
	g_only = found == TMP_AS_IS || found == TMP_ODD;
	own_data();

	g_first_sum = ram_sum();
	memory = buffers_make(g_sram_size);
	if (memory) {
		memcpy(g_shadow, g_sram, g_sram_size);
		memcpy(g_staging, g_sram, g_sram_size);   /* never memory not filled yet, whoever asks */
		memcpy(g_writing, g_sram, g_sram_size);
	}
	g_last_write = now_us();
	writer_start(memory);
	return memory && whole;
}

/* See g_late_core. The chip is written at once, since what made it appear was
 * the game saving. A file that was there at load and gave the core no chip is
 * one this game did not get: moved aside whole as the save takes its name
 * (set_aside), an empty one apart, which is nothing to keep. One that came
 * since is not this game's to move: the core's own writing, or File Transfer's
 * or Sync's. The player hears of either. Where the card can't say, the game
 * is saved once it can, and what is there then moved aside. */
static void late_look(void)
{
	size_t n;
	uint8_t *d;
	struct stat st;
	bool memory;
	int there;

	n = g_late_core->get_memory_size(RETRO_MEMORY_SAVE_RAM);
	d = g_late_core->get_memory_data(RETRO_MEMORY_SAVE_RAM);
	if (!n || !d) return;
	g_late_core = NULL;
	there = diatom_save_look(g_sram_path, &st);
	if (there > 0 && !g_late_file) {
		logf_(DIATOM_LOG_WARN, "save: the game made %zu bytes of battery late, and %s "
		      "came since it started: left as it is, nothing saved", n, g_sram_path);
		tell();
		return;
	}
	g_sram = d;
	g_sram_size = n;
	memory = buffers_make(n);
	if (memory) {
		memcpy(g_shadow, g_sram, n);
		memcpy(g_staging, g_sram, n);
		memcpy(g_writing, g_sram, n);
		g_shadow[0] ^= 0xff;    /* differs, so the next tick writes it */
	}
	g_first_sum = ~ram_sum();
	g_unread = g_only || g_unknown || there < 0 || (there && st.st_size > 0);
	if (g_unread) tell();
	g_last_write = 0;
	logf_(DIATOM_LOG_INFO, "save: the game made %zu bytes of battery; saving to %s",
	      n, g_sram_path);
	writer_start(memory);
}

/* How often the battery RAM is compared with its shadow: every 8th frame,
 * 133 ms at 60 fps. Every frame read 2 x 128 KB a frame for a GBA game (and
 * found nothing on almost all of them) for a write that the interval below
 * holds to one a second anyway; this adds at most 133 ms to when a save is
 * seen, and the flush on every way out compares whatever this skipped. */
#define LOOK_EVERY 8

/* The battery RAM as it is now, handed to the writer. The frame thread waits
 * for no card here: the lock is held for a copy, never for a write. */
static void hand_over(void)
{
	pthread_mutex_lock(&g_mx);
	memcpy(g_staging, ram_now(), g_sram_size);
	memcpy(g_shadow,  ram_now(), g_sram_size);
	g_pending = true;
	pthread_cond_signal(&g_cv);
	pthread_mutex_unlock(&g_mx);
	g_last_write = now_us();
}

/* The interval's end comes with the game's frames, and a pause has none: what
 * the game saved in its last second would wait in memory for as long as the
 * menu is up or the handheld lies locked. So it goes to the writer as the
 * pause begins, and a save the card refused is tried again. Not waited for:
 * the menu opens as ever. */
void diatom_save_pause(void)
{
	if (g_late_core && !g_away.on) late_look();
	if (!g_sram_size || !g_running) return;
	if (memcmp(ram_now(), g_shadow, g_sram_size) || __atomic_load_n(&g_refused, __ATOMIC_ACQUIRE))
		hand_over();
}

void diatom_save_tick(void)
{
	static unsigned frame;
	uint64_t every;

	if (g_late_core && !g_away.on && ++g_late_ticks % LATE_EVERY == 0) late_look();
	if (!g_sram_size || !g_running) return;
	if (++frame % LOOK_EVERY) return;
	/* memcmp of at most 128 KB, tens of microseconds. Most looks find
	 * nothing: only games that actually save touch this. NES carts are the
	 * exception - they use battery RAM as work RAM and change it constantly,
	 * which is what the interval is really bounding. */
	if (__atomic_load_n(&g_refused, __ATOMIC_ACQUIRE)) every = RETRY_INTERVAL_US;
	else if (memcmp(ram_now(), g_shadow, g_sram_size)) every = WRITE_INTERVAL_US;
	else return;
	if (now_us() - g_last_write < every) return;

	hand_over();
}

/* False for a save the card did not take */
static bool srm_flush(void)
{
	uint64_t t0;

	if (!g_sram_size) return true;
	if (!ram_differs() &&
	    !__atomic_load_n(&g_refused, __ATOMIC_ACQUIRE)) return true;

	/* Synchronous on purpose. This runs on the exit and signal paths, where a
	 * stall costs nothing and a missed write costs the player's progress. */
	t0 = now_us();
	if (!srm_write(ram_now(), true)) return false;
	t0 = now_us() - t0;
	if (g_shadow) memcpy(g_shadow, ram_now(), g_sram_size);
	__atomic_store_n(&g_refused, 0, __ATOMIC_RELEASE);
	logf_(DIATOM_LOG_INFO, "save: flushed %zu bytes in %.1f ms to %s",
	      g_sram_size, t0 / 1000.0, g_sram_path);
	return true;
}

/* The lid's `FLUSH`: everything the game has saved on the card now, and true
 * once it is. A game that saved in the second before the lid shut may have its
 * bytes in the battery RAM with the shadow still to follow, and the writer may
 * be in the middle of an older copy, or have one still to write. So the writer
 * is let finish, a copy that waits is dropped, and what is not on the card is
 * written here: the kernel is about to freeze the process.
 *
 * With nothing new the file is left as it is: a new date on the same bytes is
 * a newer save to Sync. */
bool diatom_save_flush_force(void)
{
	if (g_late_core && !g_away.on) late_look();
	rtc_flush();
	if (g_sram_size && g_running) {
		pthread_mutex_lock(&g_mx);
		while (g_busy) pthread_cond_wait(&g_written_cv, &g_mx);
		/* Its copy never goes to the card, so what it had is owed */
		if (g_pending) __atomic_store_n(&g_refused, 1, __ATOMIC_RELEASE);
		g_pending = false;
		pthread_mutex_unlock(&g_mx);
	}
	return srm_flush();
}

static size_t rtc_bytes(uint8_t **d)
{
	*d = g_rtc_core ? g_rtc_core->get_memory_data(RETRO_MEMORY_RTC) : NULL;
	return *d ? g_rtc_core->get_memory_size(RETRO_MEMORY_RTC) : 0;
}

bool diatom_save_away(void)
{
	uint8_t *rtc;
	const size_t n = rtc_bytes(&rtc);

	if (g_away.on) return true;
	g_away.ram = malloc(g_sram_size ? g_sram_size : 1);
	g_away.rtc = malloc(n ? n : 1);
	if (!g_away.ram || !g_away.rtc) {
		diatom_save_home();
		return false;
	}
	if (g_sram_size) memcpy(g_away.ram, g_sram, g_sram_size);
	if (n) memcpy(g_away.rtc, rtc, n);
	g_away.rtc_n = n;
	g_away.on = true;
	return true;
}

void diatom_save_put_back(void)
{
	uint8_t *rtc;

	if (!g_away.on) return;
	if (g_sram_size) memcpy(g_sram, g_away.ram, g_sram_size);
	if (g_away.rtc_n && rtc_bytes(&rtc) == g_away.rtc_n) memcpy(rtc, g_away.rtc, g_away.rtc_n);
}

bool diatom_save_same(void)
{
	return !g_away.on || !g_sram_size || !memcmp(g_sram, g_away.ram, g_sram_size);
}

bool diatom_save_seen(void) { return g_sram_size > 0; }

void diatom_save_home(void)
{
	free(g_away.ram);
	free(g_away.rtc);
	memset(&g_away, 0, sizeof g_away);
}

void diatom_save_shutdown(void)
{
	if (g_running) {
		pthread_mutex_lock(&g_mx);
		g_stop = true;
		pthread_cond_signal(&g_cv);
		pthread_mutex_unlock(&g_mx);
		pthread_join(g_writer, NULL);
		g_running = false;
		/* The writer has gone, so nothing reads these: the next game's
		 * starts with nothing asked of it. Told to stop still, it ended
		 * as it started, and a save made in play was never written; the
		 * one after it found that save still asked for, and wrote its
		 * own copy, not filled yet, over its game's file. */
		g_stop = g_pending = false;
	}
	rtc_flush();
	/* A save the card never took is said however often it was before; one written
	 * after all is not */
	g_failed = !srm_flush();
	buffers_free();
	diatom_save_home();
	g_sram_size = 0;
	g_refused = 0;                  /* this game's, written or not */
	g_late_core = NULL;
	g_rtc_core = NULL;
	g_rtc_kind = GBCLOCK_RAW;
}

/* The save mark at `t` (statefile.h): the game's battery save as the card
 * has it now. A stat, after the save is written: on the way out the save
 * is flushed first (diatom_save_shutdown) and the state written after it,
 * so the mark is the save the state goes with, never one a moment older. */
static void save_mark(uint8_t *t)
{
	struct stat st;
	uint32_t flags = 0;
	uint64_t size = 0;
	int64_t mtime = 0;
	int i;

	if (g_sram_named) {
		flags = SF_SAVEMARK_KNOWN;
		if (!stat(g_sram_path, &st)) {
			flags |= SF_SAVEMARK_THERE;
			size = (uint64_t)st.st_size;
			mtime = (int64_t)st.st_mtime;
		}
	}
	if (diatom_core_kind_from_shelf()) flags |= SF_SAVEMARK_SHELF;
	memcpy(t, SF_SAVEMARK_MAGIC, 4);
	for (i = 0; i < 4; i++) t[4 + i] = (uint8_t)(flags >> (8 * i));
	for (i = 0; i < 8; i++) {
		t[8 + i] = (uint8_t)(size >> (8 * i));
		t[16 + i] = (uint8_t)((uint64_t)mtime >> (8 * i));
	}
}

/* A state as its file holds it before it is packed - header, the core's
 * bytes, the achievement trailer - in one malloc'd buffer: serialized here, on
 * the frame thread, between two frames, so it is one frame's state. The
 * packing is the card's half (sf_pack), done wherever the write is. NULL when
 * the core keeps none. */
static uint8_t *state_build(diatom_core *c, size_t *len, size_t *core_n)
{
	struct retro_system_info si;
	uint8_t *buf;
	size_t   n;
	uint32_t prog;

	*len = 0;
	if (!c->serialize_size || !c->serialize) return NULL;

	/* Called immediately before every serialize, never cached. Measured: mGBA
	 * moved 528448 to 462912 within 600 frames of Golden Sun while reporting
	 * quirks 0x0, having never declared CORE_VARIABLE_SIZE. A cached size that
	 * later grows makes saving fail silently. */
	n = c->serialize_size();
	if (!n) { logf_(DIATOM_LOG_ERROR, "state: core reports no state"); return NULL; }
	/* Achievement progress after the core's own, in a trailer the header's
	 * payload length leaves outside: a Diatom from before it reads the state
	 * and never sees it (diatom_cheevos_progress_restore) */
	prog = diatom_cheevos_progress_size();

	buf = malloc(SF_HEADER + n + (prog ? SF_PROGRESS_HDR + prog : 0) + DIATOM_STATESUM + SF_SAVEMARK);
	if (!buf) return NULL;

	if (!c->serialize(buf + SF_HEADER, n)) {
		logf_(DIATOM_LOG_ERROR, "state: serialize failed");
		free(buf);
		return NULL;
	}
	c->get_system_info(&si);
	sf_header(buf, si.library_name, si.library_version, n);
	if (prog) {
		uint8_t *t = buf + SF_HEADER + n;

		memcpy(t, SF_PROGRESS_MAGIC, 4);
		t[4] = (uint8_t)prog;
		t[5] = (uint8_t)(prog >> 8);
		t[6] = (uint8_t)(prog >> 16);
		t[7] = (uint8_t)(prog >> 24);
		if (!diatom_cheevos_progress_save(t + SF_PROGRESS_HDR, prog)) prog = 0;
	}
	*len = SF_HEADER + n + (prog ? SF_PROGRESS_HDR + prog : 0);
	/* The place of the file's own sum, which state_pack fills in */
	memset(buf + *len, 0, DIATOM_STATESUM);
	memcpy(buf + *len, DIATOM_STATESUM_MAGIC, 4);
	*len += DIATOM_STATESUM;
	/* Last, after the trailer: the save this state goes with */
	save_mark(buf + *len);
	*len += SF_SAVEMARK;
	*core_n = n;
	return buf;
}

/* What a state cost, in microseconds, for its log line: the core's half
 * (serialize or unserialize), the packing or unpacking, and the card's (the
 * write with its fsync, or the read). The device's numbers come from these
 * lines: `grep 'state:'` in the boot's zyperos.log. */
typedef struct { uint64_t core, pack, card; } state_cost;

static double ms(uint64_t us) { return us / 1000.0; }

/* Both lines give the file's bytes on the card and the core's, as it
 * serialized them */
static void log_saved(const char *path, size_t len, size_t core_n, const state_cost *t)
{
	logf_(DIATOM_LOG_INFO, "state: wrote %zu bytes to %s (%zu from the core; serialize %.1f ms, "
	      "pack %.1f ms, write %.1f ms)", len, path, core_n, ms(t->core), ms(t->pack),
	      ms(t->card));
}

/* The file to write and its length: `buf` packed and its sum in it, timed into `t` */
static uint8_t *state_pack(uint8_t *buf, size_t *len, state_cost *t)
{
	uint64_t t0 = now_us();

	buf = sf_pack(buf, len);
	sf_seal(buf, *len);
	t->pack = now_us() - t0;
	return buf;
}

/* ---- a game that is a process of its own (procstate.h) ----
 *
 * The same two halves: `core` is the game standing still, `pack` the file's
 * writing or reading, packed as it goes, so there is no `card` apart. */

/* A load puts older records over the game's, and Undo Load's state is then
 * the only place that has the newer ones: its name is on the card too before
 * the save is answered (pf_place) */
static bool proc_write(diatom_core *c, const char *path, const char *work, size_t *raw, state_cost *t)
{
	struct retro_system_info si;
	uint8_t  mark[SF_SAVEMARK], key[SK_KEY];
	char     real[1024], tmp[1088];
	uint64_t t0 = now_us();
	bool     ok;

	c->get_system_info(&si);
	save_mark(mark);
	card_path(path, real, sizeof real);
	snprintf(tmp, sizeof tmp, "%s.tmp", real);
	ok = pf_beside(tmp, real) && ps_key(key) &&
	     pf_write(tmp, work, si.library_name, si.library_version, mark, key, raw);
	if (ok && !(ok = pf_place(tmp, real))) {
		logf_(DIATOM_LOG_ERROR, "save: %s not in its place: %s", path, strerror(errno));
		unlink(tmp);
	}
	pf_folder_drop(work);
	t->pack = now_us() - t0;
	return ok;
}

static bool proc_read(const char *path, const char *work, sf_state *st, sf_error *e, state_cost *t)
{
	uint64_t t0 = now_us();
	uint8_t  key[SK_KEY];
	struct stat sb;

	memset(st, 0, sizeof *st);
	/* Absent is not an error, and is not said */
	if (stat(path, &sb)) return false;
	st->file_n = (size_t)sb.st_size;
	*e = !ps_key(key) ? SF_FOREIGN : !pf_folder_new(work) ? SF_NO_MEMORY :
	     pf_read(path, work, key, st->core_name, st->core_version);
	t->pack = now_us() - t0;
	return true;
}

static void log_proc_saved(const char *path, size_t raw, const state_cost *t)
{
	struct stat st;

	logf_(DIATOM_LOG_INFO, "state: wrote %lld bytes to %s (%zu of the game's process; stood "
	      "%.1f ms, pack and write %.1f ms)", stat(path, &st) ? 0LL : (long long)st.st_size,
	      path, raw, ms(t->core), ms(t->pack));
}

bool diatom_state_has_records(const diatom_core *c)
{
	return ps_active(c);
}

bool diatom_state_has(const diatom_core *c)
{
	return ps_active(c) || (c->serialize_size && c->serialize_size());
}

bool diatom_state_save(diatom_core *c, const char *path)
{
	state_cost t = { 0 };
	uint8_t *buf;
	size_t   len, core_n;
	uint64_t t0;
	bool     ok;

	g_state_failed = false;
	if (!path) return false;
	diatom_state_bg_poll(c, true, false, NULL, 0, NULL);
	t0 = now_us();
	if (ps_active(c)) {
		char work[1100];

		if (!ps_work(work, sizeof work) || !ps_take(c, work)) return false;
		t.core = now_us() - t0;
		ok = proc_write(c, path, work, &core_n, &t);
		if (ok) log_proc_saved(path, core_n, &t);
		g_state_failed = !ok;
		return ok;
	}
	if (!(buf = state_build(c, &len, &core_n))) return false;
	t.core = now_us() - t0;
	buf = state_pack(buf, &len, &t);
	t0 = now_us();
	ok = write_atomic(path, buf, len);
	t.card = now_us() - t0;
	free(buf);
	if (ok) log_saved(path, len, core_n, &t);
	g_state_failed = !ok;
	return ok;
}

bool diatom_state_failed(void) { return g_state_failed; }

/* ============================================================================
 * DELETE THIS THE DAY LIBRETRO SYNCS ITS mGBA FORK.
 * ============================================================================
 *
 * Two builds that write interchangeable states. This and STATE_READS below
 * are the only things in Diatom that know a particular core by version, and
 * they are here against its own scope on purpose and temporarily.
 *
 * WHY IT EXISTS. libretro's mGBA segfaults on every MBC2 Game Boy cartridge -
 * a regression in mgba a1b2b23, reported as mgba-emu/mgba#3859 and fixed
 * upstream the same day in 543a1975. That fix is in no downloadable core:
 * libretro builds from its own fork, unsynced since 2026-08-06. ZyperOS
 * therefore ships a bridge build - libretro's tree at the pinned commit plus
 * upstream's own fixes and one patch of ours - and it reports `0.11.0` rather than
 * `0.11-219-e31759b` only because there is no git in the build container.
 *
 * WHY IT IS SAFE, which is a claim about these two binaries and not a general
 * one. They are the same commit, and no fix or patch changes what a state holds.
 * 543a1975 touches GBMBCSwitchSramBank, which is mapper code; mGBA's state
 * stores sramCurrentBank as an integer and re-derives the pointer on load, so
 * the fix makes loading MORE correct rather than incompatible. 685023e
 * rescales a FIFO DMA's sourceOffset, which a state never holds:
 * GBADMADeserialize derives it from the DMA's registers. 8485192 corrects the
 * offset a custom RTC source's data is read from, on load only. Nothing about
 * the serialized layout differs.
 *
 * WHAT IT BUYS. Without it, swapping between the two rejects every save state
 * - gracefully, the game just starts normally - so the day the official core
 * becomes usable again, every player silently loses their resume points.
 * Battery saves are unaffected either way; .srm is raw cartridge RAM with no
 * version in it.
 *
 * WHEN TO REMOVE IT: as soon as github.com/libretro/mgba carries all three and
 * ZyperOS goes back to the fetched core. Then this table is not merely dead, it
 * is WRONG - it would let a genuinely foreign state through. Delete the table,
 * delete version_twins, and restore the plain strcmp above, at the same time
 * as ZyperOS deletes its mk/build-mgba-bridge.sh. */
static const struct { const char *a, *b; } STATE_TWINS[] = {
	{ "0.11.0", "0.11-219-e31759b" },   /* the MBC2 bridge, and what it patches */
};

static bool version_twins(const char *have, const char *want)
{
	size_t i;

	if (strcmp(have, want) == 0) return true;
	for (i = 0; i < sizeof STATE_TWINS / sizeof STATE_TWINS[0]; i++) {
		const char *a = STATE_TWINS[i].a, *b = STATE_TWINS[i].b;

		if ((strcmp(have, a) == 0 && strcmp(want, b) == 0) ||
		    (strcmp(have, b) == 0 && strcmp(want, a) == 0))
			return true;
	}
	return false;
}

/* States a newer build of a core reads from an older one: ONE WAY, for that
 * core only, for those two versions only. An entry is a claim about the
 * core's own serializer, checked by reading it and by loading such a state,
 * never a guess that "minor versions are compatible". The other way, a newer
 * state into the older build, stays refused.
 *
 * DSperate v3.0.5 -> v3.4.1: ZyperOS moved its DS core between them. Both
 * write DSperate's save state format 4, and v3.4.1 reads back every field
 * v3.0.5 writes, in the same place. What it added, it appended at the end
 * of a chunk (GXSTAT's swap timing, the sleep state), where an older state
 * leaves them at their defaults, or put in chunks it reads only when they
 * are there (slot 2, the cheat journal). ZyperOS's mk/dsperate-state-check.sh
 * loads a v3.0.5 state into each core it builds and runs it on. Without the
 * entry, the update lost every DS player's resume point (the .srm saves were
 * never at risk). Drop it when DSperate moves again: a new pair is a new
 * claim, to check the same way.
 *
 * Snes9x 2010 7db129b -> fe690dd and Genesis Plus GX b7e79b3 -> b9c2316: the
 * builds ZyperOS 1.0.0 to 1.0.5 shipped and the buildbot's builds that
 * replaced them (mk/fetch-vendor.sh, 2026-11-16). Neither change touches the
 * save side. Snes9x 2010: snapshot.c's field lists and snapshot version are
 * the same (it only waits for the new renderer before a freeze or a thaw),
 * the structs they read (SPPU, InternalPPU, the CPU's, the APU's) did not
 * change, and the S-DSP's new counter tables are constants. Genesis Plus GX:
 * core/state.c and its STATE_VERSION are the same, no *_context_save changed,
 * and the *_context_load changes only bound what a state may restore. A state
 * each older core wrote was loaded into its newer one on the Pixel 2 and ran
 * on (the core update's PR). Drop a row when that core moves again.
 *
 * YabaSanshiro v3.4.2 -> v3.4.2 39535a6: the same source under two names. Every
 * release from 1.0.0 to 1.1.2 built libretro/yabause 39535a6 from an archive,
 * where its Makefile finds no git and leaves the commit out of the version;
 * mk/build-yabasanshiro.sh gives it now. None of ZyperOS's patches to it
 * touches a *SaveState or *LoadState function, and the state holds a format
 * number of its own and no version. Without the row every Saturn resume point
 * is lost to the update. Drop it when the core moves: a "v3.4.2" state is
 * 39535a6's and no other build's.
 *
 * PCSX-ReARMed r26 7b0e8f8 -> r26 e18c574: the PlayStation core ZyperOS 1.0.6
 * to 1.1.2 built and the one after it (mk/build-pcsx-rearmed.sh), both with
 * mk/patches/pcsx_rearmed-memcard-resume.patch. The save side did not
 * change: libpcsxcore/misc.c (SaveState, LoadState, its SaveVersion
 * 0x8b410006) is the same, and so is every freeze function it calls and
 * what they write (the GPU's, the SPU's, sio, cdrom, hw, counters, mdec,
 * the pad, ari64's block list; gpulib's struct changes are in state it
 * does not save). The one change in frontend/libretro.c's state reads
 * and writes (cc7439d) is for lightrec's map at address 0; ZyperOS builds
 * ari64. ZyperOS's mk/pcsx-memcard-check.sh loads a state the 7b0e8f8
 * core made into each core it builds, and a game's auto state from the
 * 7b0e8f8 core was loaded into the e18c574 core on the Pixel 2 and ran on
 * (the core update's PR). */
static const struct { const char *core, *from, *to; } STATE_READS[] = {
	{ "DSperate", "v3.0.5", "v3.4.1" },
	{ "Snes9x 2010", "1.52.4 7db129b", "1.52.4 fe690dd" },
	{ "Genesis Plus GX", "v1.7.4 b7e79b3", "v1.7.4 b9c2316" },
	{ "YabaSanshiro", "v3.4.2", "v3.4.2 39535a6" },
	{ "PCSX-ReARMed", "r26 7b0e8f8", "r26 e18c574" },
};

static bool state_reads(const char *core, const char *have, const char *want)
{
	size_t i;

	for (i = 0; i < sizeof STATE_READS / sizeof STATE_READS[0]; i++)
		if (strcmp(core, STATE_READS[i].core) == 0 &&
		    strcmp(have, STATE_READS[i].from) == 0 && strcmp(want, STATE_READS[i].to) == 0)
			return true;
	return false;
}

/* A core of several consoles whose states do not say which one wrote them.
 * Genesis Plus GX lays a state out by the console it runs as and checks its
 * version alone (core/state.c, state_load), so a Master System game's state
 * from when its .bin ran as a Mega Drive game reads back as garbage in every
 * field after the first: on an R36S such a resume never drew its first frame
 * (1.1.2, 2026-12-22). Diatom's mark says how the game was started. */
static bool state_by_console(const char *core)
{
	return strcmp(core, "Genesis Plus GX") == 0;
}

/* Whether a state of core `name` `version` is one for the core there is now:
 * the same rule for a file's and for a clip's (clipfile.h) */
bool diatom_state_fits(diatom_core *c, const char *name, const char *version, bool shelf)
{
	struct retro_system_info si;
	const char *n, *v;

	memset(&si, 0, sizeof si);
	c->get_system_info(&si);
	n = si.library_name ? si.library_name : "?";
	v = si.library_version ? si.library_version : "?";
	return !strcmp(name, n) && (version_twins(version, v) || state_reads(n, version, v)) &&
	       !(state_by_console(n) && shelf != diatom_core_kind_from_shelf());
}

/* A state read back (sf_unpack), handed to the core: on the frame thread, as a
 * load always was. False, said, when the file was no state for it. */
static bool state_apply(diatom_core *c, const char *path, sf_error e, const sf_state *st,
                        const char *work, state_cost *t)
{
	struct retro_system_info si;
	uint64_t t0;
	bool     ok;

	if (e != SF_OK) {
		logf_(DIATOM_LOG_WARN, "state: %s %s", path, sf_error_text(e));
		return false;
	}

	/* A state is only meaningful to the exact core that wrote it. Refusing is
	 * the whole point of the header: the caller falls back to starting the
	 * game normally, which is right, where handing a core a foreign state is
	 * undefined behavior. A state an older build wrote is handed to a newer
	 * one only where STATE_READS says that build reads it. */
	c->get_system_info(&si);
	{
		const char *name = si.library_name ? si.library_name : "?";
		const char *ver  = si.library_version ? si.library_version : "?";

		if (strcmp(st->core_name, name) != 0 ||
		    (!version_twins(st->core_version, ver) &&
		     !state_reads(name, st->core_version, ver))) {
			logf_(DIATOM_LOG_WARN, "state: %s was written by %s %s, this is %s %s",
			      path, st->core_name, st->core_version, name, ver);
			return false;
		}
		if (state_by_console(name) && st->shelf != diatom_core_kind_from_shelf()) {
			logf_(DIATOM_LOG_WARN, "state: %s was written with the game run as another console",
			      path);
			return false;
		}
		if (strcmp(st->core_version, ver) != 0)
			logf_(DIATOM_LOG_INFO, "state: %s was written by %s %s, which %s reads",
			      path, st->core_name, st->core_version, ver);
	}

	if (work) {
		t0 = now_us();
		ok = ps_put(c, work);
		t->core = now_us() - t0;
		logf_(DIATOM_LOG_INFO, "state: %s %s (%zu bytes; read and unpack %.1f ms, "
		      "stood %.1f ms)", ok ? "restored" : "REFUSED:", path, st->file_n,
		      ms(t->pack), ms(t->core));
		return ok;
	}

	/* The core gets the bytes it serialized, every one: a state that was
	 * packed is unpacked to the whole size first. PPSSPP's unserialize reads
	 * the buffer with no regard for its size (CChunkFileReader::LoadPtr), so
	 * a shorter one would be read past its end. */
	t0 = now_us();
	ok = c->unserialize(st->payload, st->payload_n);
	t->core = now_us() - t0;
	logf_(DIATOM_LOG_INFO, "state: %s %s (%zu bytes, %zu from the core%s; read %.1f ms, "
	      "unpack %.1f ms, unserialize %.1f ms)",
	      ok ? "restored" : "REFUSED by core:", path, st->file_n, st->payload_n,
	      st->version == 1 ? ", version 1" : "", ms(t->card), ms(t->pack), ms(t->core));

	/* Here rather than at the call sites. A loaded state is a different
	 * point in the game's history, so the achievement progress the game had
	 * goes with the game's own: the progress the state carries, or none -
	 * hit counts and the previous frame every delta is measured against,
	 * from a timeline that no longer exists, would credit progress nobody
	 * made. A call site added later inherits this instead of having to
	 * remember it. */
	if (ok) diatom_cheevos_progress_restore(st->prog, st->nprog);
	return ok;
}

/* The whole file into a malloc'd buffer, or NULL. Absent is not an error. */
static uint8_t *read_whole(const char *path, size_t *n)
{
	FILE    *f = fopen(path, "rb");
	uint8_t *buf = NULL;
	long     len;

	*n = 0;
	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
	    (buf = malloc((size_t)len)) && fread(buf, 1, (size_t)len, f) == (size_t)len)
		*n = (size_t)len;
	else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

/* A state file read and unpacked, timed into `t`: where the load's card half
 * runs, on the frame thread or the job's. `*file` is what was read, freed by
 * the caller after `st`. */
static sf_error state_read(const char *path, uint8_t **file, sf_state *st, state_cost *t)
{
	uint64_t t0 = now_us();
	size_t   n;
	sf_error e;

	memset(st, 0, sizeof *st);
	*file = read_whole(path, &n);
	t->card = now_us() - t0;
	if (!*file) return SF_NOT_STATE;
	t0 = now_us();
	e = sf_unpack(*file, n, st);
	t->pack = now_us() - t0;
	return e;
}

bool diatom_state_load(diatom_core *c, const char *path)
{
	state_cost t = { 0 };
	uint8_t *buf;
	sf_state st;
	sf_error e;
	bool     ok;

	if (!c->unserialize || !path) return false;
	/* A state still being written to this path is the one asked for */
	diatom_state_bg_poll(c, true, false, NULL, 0, NULL);
	if (ps_active(c)) {
		char work[1100];

		if (!ps_work(work, sizeof work) || !proc_read(path, work, &st, &e, &t)) return false;
		ok = state_apply(c, path, e, &st, work, &t);
		pf_folder_drop(work);
		return ok;
	}
	e = state_read(path, &buf, &st, &t);
	/* Absent is not an error, and is not said */
	ok = buf && state_apply(c, path, e, &st, NULL, &t);
	sf_state_free(&st);
	free(buf);
	return ok;
}

/* ---- states while the game runs ------------------------------------------
 *
 * A quick save or load (SELECT+R1, SELECT+L1) happens while the game runs,
 * and the card is the slow half of it: an 8 KB write is about 8 ms here and a
 * 528 KB one 68 ms (measured, above), and a PlayStation state is 4 MB, an N64
 * one 16 MB and a PSP one 40 MB before they are packed. So the file goes to a
 * thread of its own, packed or unpacked there too, and the frames keep
 * coming. The core's half, serialize or unserialize, stays on the frame
 * thread, between two frames, where it always was: a state is one frame's.
 *
 * One at a time. A save or load asked for while one is in flight, or any
 * state read or written the old way (the menu's, the exit's), waits for it
 * first, so a load right after a save reads the save. */
static struct {
	pthread_t     th;
	bool          busy;            /* a thread to join */
	diatom_bg_kind kind;
	char          path[1024];
	char          pic_path[1024];  /* a save's picture beside it, or "" */
	uint8_t      *data;            /* a save's bytes; a load's, once read */
	diatom_pic    pic;             /* a save's picture, still to be made */
	size_t        n, core_n;       /* core_n: a save's bytes from the core */
	sf_state      st;              /* a load's, unpacked */
	sf_error      err;
	state_cost    cost;
	bool          ok;
	bool          threaded;        /* run on a thread, which is joined. The frame thread's to know: it is
	                                * set as the thread already runs, which is told by its argument */
	diatom_core  *proc;            /* the core, when its game is a process, or NULL */
	char          work[1100];      /* and that one's work folder */
} g_bg;
/* Raised by the job as its last act: the frame thread may join without
 * waiting. Atomic, because it is the one thing both threads read. */
static int g_bg_done;

/* `arg`: on a thread of its own, NULL on the frame thread */
static void *bg_run(void *arg)
{
#ifdef __linux__
	/* Below the game's threads, as the launcher's own background work is:
	 * packing is CPU the emulator may want, and nothing waits on it but the
	 * slot's answer. A core's real-time threads are above it anyway. */
	if (arg) setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
	if (g_bg.kind == DIATOM_BG_SAVE) {
		uint64_t t0;

		if (g_bg.proc) {
			g_bg.ok = proc_write(g_bg.proc, g_bg.path, g_bg.work, &g_bg.core_n, &g_bg.cost);
		} else {
			g_bg.data = state_pack(g_bg.data, &g_bg.n, &g_bg.cost);
			t0 = now_us();
			g_bg.ok = write_atomic(g_bg.path, g_bg.data, g_bg.n);
			g_bg.cost.card = now_us() - t0;
		}
		/* The picture after the state, so a slot that has one has a game
		 * behind it */
		if (g_bg.ok && g_bg.pic.px && g_bg.pic_path[0])
			diatom_pic_write(g_bg.pic_path, &g_bg.pic);
	} else if (g_bg.proc) {
		g_bg.ok = proc_read(g_bg.path, g_bg.work, &g_bg.st, &g_bg.err, &g_bg.cost);
	} else {
		g_bg.err = state_read(g_bg.path, &g_bg.data, &g_bg.st, &g_bg.cost);
		g_bg.ok = g_bg.data != NULL;
	}
	__atomic_store_n(&g_bg_done, 1, __ATOMIC_RELEASE);
	return arg;
}

/* On a thread, or here when none will start */
static void bg_start(void)
{
	__atomic_store_n(&g_bg_done, 0, __ATOMIC_RELEASE);
	g_bg.busy = true;
	g_bg.threaded = pthread_create(&g_bg.th, NULL, bg_run, &g_bg) == 0;
	if (!g_bg.threaded) bg_run(NULL);
}

bool diatom_state_save_bg(diatom_core *c, const char *path, const char *pic_path, diatom_pic *pic)
{
	uint8_t *buf = NULL;
	size_t   len = 0;
	uint64_t t0;

	diatom_state_bg_poll(c, true, false, NULL, 0, NULL);
	t0 = now_us();
	g_bg.proc = ps_active(c) ? c : NULL;
	if (!path || !(g_bg.proc ? ps_work(g_bg.work, sizeof g_bg.work) && ps_take(c, g_bg.work)
	                         : (buf = state_build(c, &len, &g_bg.core_n)) != NULL)) {
		if (pic) free(pic->px);
		return false;
	}
	memset(&g_bg.cost, 0, sizeof g_bg.cost);
	g_bg.cost.core = now_us() - t0;
	g_bg.kind = DIATOM_BG_SAVE;
	snprintf(g_bg.path, sizeof g_bg.path, "%s", path);
	snprintf(g_bg.pic_path, sizeof g_bg.pic_path, "%s", pic_path ? pic_path : "");
	g_bg.data = buf;
	g_bg.n = len;
	g_bg.pic = pic ? *pic : (diatom_pic){ 0 };
	bg_start();
	return true;
}

bool diatom_state_load_bg(diatom_core *c, const char *path)
{
	diatom_state_bg_poll(c, true, false, NULL, 0, NULL);
	if (!c->unserialize || !path) return false;
	g_bg.proc = ps_active(c) ? c : NULL;
	if (g_bg.proc && !ps_work(g_bg.work, sizeof g_bg.work)) return false;
	g_bg.kind = DIATOM_BG_LOAD;
	snprintf(g_bg.path, sizeof g_bg.path, "%s", path);
	g_bg.pic_path[0] = '\0';
	g_bg.data = NULL;
	g_bg.pic = (diatom_pic){ 0 };
	memset(&g_bg.cost, 0, sizeof g_bg.cost);
	bg_start();
	return true;
}

/* A job that finished, or `wait` for it: joined, a load handed to the core
 * (when `apply`; a game that is ending takes no state), and what it was.
 * Nothing the job writes is read here before g_bg_done says it is done, and
 * the join after it orders the rest, so there is no lock. */
diatom_bg_kind diatom_state_bg_poll(diatom_core *c, bool wait, bool apply,
                                    char *path, size_t n, bool *ok)
{
	diatom_bg_kind k;
	bool good;

	if (!g_bg.busy) return DIATOM_BG_NONE;
	if (!wait && !__atomic_load_n(&g_bg_done, __ATOMIC_ACQUIRE)) return DIATOM_BG_NONE;
	if (g_bg.threaded) pthread_join(g_bg.th, NULL);
	g_bg.busy = false;
	k = g_bg.kind;
	good = g_bg.ok;
	if (k == DIATOM_BG_SAVE) {
		if (good && g_bg.proc) log_proc_saved(g_bg.path, g_bg.core_n, &g_bg.cost);
		else if (good) log_saved(g_bg.path, g_bg.n, g_bg.core_n, &g_bg.cost);
		else logf_(DIATOM_LOG_ERROR, "state: could not write %s", g_bg.path);
	} else if (good) {
		good = apply && state_apply(c, g_bg.path, g_bg.err, &g_bg.st,
		                            g_bg.proc ? g_bg.work : NULL, &g_bg.cost);
	}
	if (k == DIATOM_BG_LOAD && g_bg.proc) pf_folder_drop(g_bg.work);
	sf_state_free(&g_bg.st);
	free(g_bg.data);
	free(g_bg.pic.px);
	g_bg.data = NULL;
	g_bg.pic = (diatom_pic){ 0 };
	if (path && n) snprintf(path, n, "%s", g_bg.path);
	if (ok) *ok = good;
	return k;
}
