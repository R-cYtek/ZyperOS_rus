/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
#ifndef ZYPEROS_WHOLESAVE_H
#define ZYPEROS_WHOLESAVE_H
/* A save of one file or more, written over the one before: at every moment
 * the card has one of the two whole.
 *
 * A core that writes a save in place, one file after another, leaves some of
 * the new one and some of the old one when the power goes in between. So all
 * that is new goes into one file beside the saves first, WHOLESAVE_NAME:
 *
 *   copy    the new files into it, one after another. Nothing of the save is
 *           touched
 *   count   its head, with the names, lengths and sums, and all of it out on
 *           the card. From here on the new save counts
 *   put     the save's own files written over, in place
 *   done    those out on the card, then the head emptied, that out too
 *
 *   mend    at a start: a head whose sums are right belongs to a save that a
 *           cut stopped after "count", and it is put again. Any other head
 *           is one that never counted, and the save before is untouched
 *
 * No file is renamed and none is removed. On FAT32 and exFAT a rename is more
 * than one write to the card, and a cut inside it can leave both names on one
 * data, or neither (src/leftover.h); a removal gives places free that a name
 * on the card may still have after a cut. So the file beside stays, and the
 * next save writes over it: it is as long as the longest save was. Its name
 * is one that Sync leaves alone, now and in every version before.
 *
 * It is there to add to what a card did for a save before, and takes nothing
 * away. Where no copy can be made (a card with no room for one, a bad place in
 * it), and on a card that answers no flush at all, the save is written as
 * every version before did: not whole after a cut, but not refused. And a save
 * that cannot be put stops no other one.
 *
 * The files themselves are what they always were: any version reads them.
 *
 * mk/patches/ppsspp-save-whole.patch and mk/patches/fake08-save-whole.patch
 * have this file as it is here, for their cores (check-wholesave compares).
 * C and C++, POSIX only. */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define WHOLESAVE_NAME  ".save.zyperos-new"
#define WHOLESAVE_FILES 15
#define WHOLESAVE_REL   240
#define WHOLESAVE_ROOT  1024
#define WHOLESAVE_HEAD  4096                /* one head's room; there are two */
#define WHOLESAVE_DATA  (2 * WHOLESAVE_HEAD)
#define WHOLESAVE_BUF   16384
/* "put" follows "count" within this many seconds (wholesave_other) */
#define WHOLESAVE_SOON  120
/* 1980: a card with FAT32 or exFAT keeps no time before it, and has this one for a clock that starts in 1970 */
#define WHOLESAVE_FIRST 315532800

/* One file of the save: its path below the root, and what is to be in it */
typedef struct {
	const char *rel;
	const void *data;
	size_t len;
} wholesave_file;

typedef struct {
	char magic[8];
	uint32_t n, turn;                   /* turn: how often a start has put it again */
	int64_t at;                         /* when it counted, unix seconds, as the handheld's clock had it */
	struct {
		uint64_t len, sum;
		int64_t was;                    /* the time that the save's own file had then */
		char rel[WHOLESAVE_REL];
	} f[WHOLESAVE_FILES];
	uint64_t sum;                       /* of all before it */
} wholesave_head;

typedef struct {
	int fd;                             /* the file beside; -1 nothing to do */
	bool made;                          /* it was not there before */
	bool grew;                          /* a file here has, since the last fsync */
	bool counted;                       /* the card said that it has the head */
	bool missed;                        /* and then that it does not have the save itself */
	int slot;                           /* where its head goes */
	int out[WHOLESAVE_FILES];           /* the save's files, open since "put" */
	bool named[WHOLESAVE_FILES];        /* its name is new */
	size_t up[WHOLESAVE_FILES];         /* how long the path is of the first folder made for it, 0 none */
	char root[WHOLESAVE_ROOT];
	wholesave_head head;
} wholesave;

static inline uint64_t wholesave_sum(uint64_t h, const void *data, size_t n)
{
	const unsigned char *p = (const unsigned char *)data;

	while (n--) h = (h ^ *p++) * 1099511628211ull;
	return h;
}
#define WHOLESAVE_SUM0 14695981039346656037ull

static inline bool wholesave_write(int fd, const void *data, size_t n, off_t at)
{
	const char *p = (const char *)data;

	while (n) {
		ssize_t w = pwrite(fd, p, n, at);

		if (w < 0 && errno == EINTR) continue;
		if (w <= 0) {
			if (!w) errno = ENOSPC;
			return false;
		}
		p += w;
		at += w;
		n -= (size_t)w;
	}
	return true;
}

static inline bool wholesave_read(int fd, void *data, size_t n, off_t at)
{
	char *p = (char *)data;

	while (n) {
		ssize_t r = pread(fd, p, n, at);

		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return false;
		p += r;
		at += r;
		n -= (size_t)r;
	}
	return true;
}

/* A path below the root and nowhere else: a head comes from a card */
static inline bool wholesave_below(const char *rel)
{
	size_t l = strnlen(rel, WHOLESAVE_REL);
	const char *p = rel;

	if (!l || l == WHOLESAVE_REL || *rel == '/') return false;
	for (;;) {
		size_t k = strcspn(p, "/");

		if (!k || (k == 1 && p[0] == '.') || (k == 2 && p[0] == '.' && p[1] == '.')) return false;
		if (!p[k]) return true;
		p += k + 1;
	}
}

static inline bool wholesave_path(char *out, const char *root, const char *rel)
{
	if (snprintf(out, WHOLESAVE_ROOT + WHOLESAVE_REL, "%s/%s", root, rel) < WHOLESAVE_ROOT + WHOLESAVE_REL) return true;
	errno = ENAMETOOLONG;
	return false;
}

/* A folder's names out on the card */
static inline bool wholesave_folder(const char *dir)
{
	int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC), r, err;

	if (fd < 0) return false;
	r = fsync(fd);
	err = errno;
	close(fd);
	errno = err;
	return !r;
}

/* Before the fsync of a file that has grown. Linux writes a FAT32's or exFAT's
 * table of the places in use after the entry of the file that is synced: cut
 * in between, the file is on places that count as free, and the next save can
 * get the same ones, or finds the card shut. A folder's fsync writes that
 * table and no file's entry, so it goes first. No answer to it is no fault */
static inline void wholesave_places(wholesave *w)
{
	if (w->grew && !wholesave_folder(w->root)) { }
	w->grew = false;
}

/* Before a file of `size` bytes grows. A cut after wholesave_places leaves it
 * more places on a FAT32 card than its length has, and Linux shuts the card
 * when such a file grows. Cut to the length it has, it gives them back */
static inline void wholesave_grows(int fd, off_t size)
{
	if (size && ftruncate(fd, size)) { }
}

/* The save's own files closed */
static inline void wholesave_shut(wholesave *w)
{
	int i, err = errno;

	for (i = 0; i < WHOLESAVE_FILES; i++) {
		if (w->out[i] >= 0) close(w->out[i]);
		w->out[i] = -1;
		w->named[i] = false;
		w->up[i] = 0;
	}
	errno = err;
}

static inline void wholesave_close(wholesave *w)
{
	int err = errno;

	wholesave_shut(w);
	if (w->fd >= 0) close(w->fd);       /* and its lock with it */
	w->fd = -1;
	errno = err;
}

/* Both heads emptied: no save waits */
static inline bool wholesave_blank(int fd)
{
	static const char none[WHOLESAVE_DATA] = { 0 };

	return wholesave_write(fd, none, sizeof none, 0);
}

/* And that out on the card, where it answers. errno as it was */
static inline bool wholesave_empty(int fd)
{
	int err = errno;

	if (!wholesave_blank(fd)) return false;
	if (fsync(fd)) { }
	errno = err;
	return true;
}

/* The head in `slot`, true when it and all the data it names are whole */
static inline bool wholesave_head_ok(int fd, int slot, wholesave_head *h)
{
	char b[WHOLESAVE_BUF];
	off_t at = WHOLESAVE_DATA;
	uint32_t i;

	if (!wholesave_read(fd, h, sizeof *h, (off_t)slot * WHOLESAVE_HEAD) || memcmp(h->magic, "ZYSAVE1\n", 8) ||
	    !h->n || h->n > WHOLESAVE_FILES || h->sum != wholesave_sum(WHOLESAVE_SUM0, h, offsetof(wholesave_head, sum)))
		return false;
	for (i = 0; i < h->n; i++) {
		uint64_t sum = WHOLESAVE_SUM0, left = h->f[i].len;

		if (!wholesave_below(h->f[i].rel)) return false;
		while (left) {
			size_t k = left < sizeof b ? (size_t)left : sizeof b;

			if (!wholesave_read(fd, b, k, at)) return false;
			sum = wholesave_sum(sum, b, k);
			at += (off_t)k;
			left -= k;
		}
		if (sum != h->f[i].sum) return false;
	}
	return true;
}

static inline int64_t wholesave_when(time_t t) { return t < WHOLESAVE_FIRST ? WHOLESAVE_FIRST : (int64_t)t; }

/* w->head into its slot, and the whole file out on the card. False when that
 * is not known: the save can be put all the same, as before there was a copy */
static inline bool wholesave_count(wholesave *w)
{
	char up[WHOLESAVE_ROOT + 4];

	if (w->fd < 0) return true;
	wholesave_places(w);
	w->head.at = wholesave_when(time(NULL));
	w->head.sum = wholesave_sum(WHOLESAVE_SUM0, &w->head, offsetof(wholesave_head, sum));
	w->counted = wholesave_write(w->fd, &w->head, sizeof w->head, (off_t)w->slot * WHOLESAVE_HEAD) && !fsync(w->fd);
	if (w->counted && w->made) {
		/* Its name is out since wholesave_places, and the root's own with this */
		snprintf(up, sizeof up, "%s/..", w->root);
		w->counted = wholesave_folder(up);
	}
	return w->counted;
}

/* The folders of `rel`, those that are not there made; *up as in wholesave */
static inline bool wholesave_folders(const char *root, const char *rel, size_t *up)
{
	char dir[WHOLESAVE_ROOT + WHOLESAVE_REL];
	size_t l = strlen(root) + 1;
	char *p;

	if (!wholesave_path(dir, root, rel)) return false;
	for (p = dir + l; (p = strchr(p, '/')); *p++ = '/') {
		*p = '\0';
		if (!mkdir(dir, 0777)) *up = *up ? *up : strlen(dir);
		else if (errno != EEXIST) return false;
	}
	return true;
}

/* The save's own files, all of them open and not a byte of one written */
static inline bool wholesave_open(wholesave *w)
{
	char p[WHOLESAVE_ROOT + WHOLESAVE_REL];
	uint32_t i;

	for (i = 0; i < w->head.n; i++) {
		if (!wholesave_path(p, w->root, w->head.f[i].rel) ||
		    !wholesave_folders(w->root, w->head.f[i].rel, &w->up[i])) return false;
		/* Not emptied: its places on the card stay its own */
		w->out[i] = open(p, O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
		if (w->out[i] < 0 && errno == ENOENT) {
			w->out[i] = open(p, O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0666);
			w->named[i] = true;
		}
		if (w->out[i] < 0) return false;
	}
	return true;
}

/* Written over: with what `f` has, or else the file beside */
static inline bool wholesave_over(wholesave *w, const wholesave_file *f)
{
	char b[WHOLESAVE_BUF];
	off_t at = WHOLESAVE_DATA;
	struct stat st;
	uint32_t i;

	for (i = 0; i < w->head.n; i++) {
		uint64_t left = w->head.f[i].len;
		int fd = w->out[i];
		off_t to = 0;

		if (fstat(fd, &st)) return false;
		if (left > (uint64_t)st.st_size) {
			wholesave_grows(fd, st.st_size);
			w->grew = true;
		}
		if (f) {
			if (!wholesave_write(fd, f[i].data, f[i].len, 0)) return false;
			to = (off_t)left;
			left = 0;
		}
		while (left) {
			size_t k = left < sizeof b ? (size_t)left : sizeof b;

			if (!wholesave_read(w->fd, b, k, at)) {
				errno = EIO;
				return false;
			}
			if (!wholesave_write(fd, b, k, to)) return false;
			at += (off_t)k;
			to += (off_t)k;
			left -= k;
		}
		if (fstat(fd, &st) || (st.st_size != to && ftruncate(fd, to))) return false;
	}
	return true;
}

/* The save's own files written over with what the file beside has. They stay
 * open, and are not known to be on the card before wholesave_done. False with
 * errno: one of them cannot be opened, and the save before is as it was; or
 * the card stopped in the middle, and the next start puts it again */
static inline bool wholesave_put(wholesave *w)
{
	if (w->fd < 0) return true;
	if (wholesave_open(w)) return wholesave_over(w, NULL);
	if (!wholesave_empty(w->fd)) { }
	return false;
}

/* The save's files out on the card, each of them asked */
static inline bool wholesave_flush(wholesave *w)
{
	char dir[WHOLESAVE_ROOT + WHOLESAVE_REL], last[WHOLESAVE_ROOT + WHOLESAVE_REL] = "";
	bool ok = true;
	uint32_t i;

	wholesave_places(w);
	for (i = 0; i < w->head.n; i++) ok = !fsync(w->out[i]) && ok;
	for (i = 0; i < w->head.n; i++) {
		if (!w->named[i] || !wholesave_path(dir, w->root, w->head.f[i].rel)) continue;
		/* The folder that names it, once for all that it names now, and
		 * above it each one that names a folder made for it */
		*strrchr(dir, '/') = '\0';
		if (strcmp(dir, last)) ok = wholesave_folder(dir) && ok;
		snprintf(last, sizeof last, "%s", dir);
		while (w->up[i] && strlen(dir) >= w->up[i]) {
			*strrchr(dir, '/') = '\0';
			ok = wholesave_folder(dir) && ok;
		}
	}
	return ok;
}

/* The save's files out on the card, then the head emptied. False: the card has
 * the copy and does not take the save itself, and the head stays for the next
 * start, but not for a second try (`again`). A card that did not say that it
 * has the copy answers no flush at all: its word on the files is none either */
static inline bool wholesave_finish(wholesave *w, bool again)
{
	bool ok = wholesave_flush(w) || !w->counted;

	if ((ok || again) && !wholesave_empty(w->fd)) { }
	wholesave_shut(w);
	w->missed = !ok;
	return ok;
}

/* That, for a save that was put. Closes `w`. False: it failed, and the player has to hear it */
static inline bool wholesave_done(wholesave *w)
{
	bool ok = w->fd < 0 || wholesave_finish(w, false);

	wholesave_close(w);
	return ok;
}

/* Whether the file at `path` has these bytes and no others */
static inline bool wholesave_same(const char *path, const void *data, size_t len)
{
	char b[WHOLESAVE_BUF];
	const char *p = (const char *)data;
	struct stat st;
	size_t at = 0;
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	bool same = fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) && (uint64_t)st.st_size == len;

	while (same && at < len) {
		size_t k = len - at < sizeof b ? len - at : sizeof b;

		same = wholesave_read(fd, b, k, (off_t)at) && !memcmp(b, p + at, k);
		at += k;
	}
	if (fd >= 0) close(fd);
	return same;
}

/* Whether the save's file at `p` is one that this head knows nothing of: not
 * the one that was there, and not one that "put" wrote. By their times, and
 * the clock can have been wrong, ahead or behind: what it said then counts,
 * two seconds more or less, as a card keeps it. It is of a version that has no
 * copy, or of another handheld, and it stays */
static inline bool wholesave_other(const char *p, const wholesave_head *h, uint32_t i)
{
	struct stat st;
	int64_t t;

	if (stat(p, &st)) return false;
	t = wholesave_when(st.st_mtime);
	return (t < h->f[i].was - 2 || t > h->f[i].was + 2) && (t < h->at - 2 || t > h->at + WHOLESAVE_SOON);
}

/* The times of the save's own files, for a head that is about to count */
static inline void wholesave_times(wholesave *w)
{
	char p[WHOLESAVE_ROOT + WHOLESAVE_REL];
	struct stat st;
	uint32_t i;

	for (i = 0; i < w->head.n; i++)
		w->head.f[i].was = wholesave_path(p, w->root, w->head.f[i].rel) && !stat(p, &st) ? wholesave_when(st.st_mtime) : 0;
}

/* A save that waits in the open file beside, put. 1 when there was one, 0 when
 * there was none or another one is there, -1 with errno when it could not be:
 * it waits on. `again` as in wholesave_finish. `w` has root and fd, and keeps them */
static inline int wholesave_mend_open(wholesave *w, bool again)
{
	char p[WHOLESAVE_ROOT + WHOLESAVE_REL];
	wholesave_head h[2];
	bool ok[2];
	int s;
	uint32_t i;

	for (s = 0; s < 2; s++) ok[s] = wholesave_head_ok(w->fd, s, &h[s]);
	if (!ok[0] && !ok[1]) return 0;
	s = !ok[0] || (ok[1] && h[1].turn > h[0].turn);
	w->head = h[s];
	for (i = 0; i < h[s].n; i++)
		if (wholesave_path(p, w->root, h[s].f[i].rel) && wholesave_other(p, &h[s], i))
			return wholesave_empty(w->fd) ? 0 : -1;
	/* In the other place, with the times of now: a second cut finds each file
	 * as it is here, or as it is written now */
	w->head.turn++;
	w->slot = !s;
	wholesave_times(w);
	if (!wholesave_count(w)) { }
	if (!wholesave_open(w) || !wholesave_over(w, NULL)) {
		wholesave_shut(w);
		return -1;
	}
	return wholesave_finish(w, again) || again ? 1 : -1;
}

static inline void wholesave_start(wholesave *w, const char *root)
{
	int i;

	memset(w, 0, sizeof *w);
	w->fd = -1;
	for (i = 0; i < WHOLESAVE_FILES; i++) w->out[i] = -1;
	snprintf(w->root, sizeof w->root, "%s", root);
}

/* The file beside, open and with no save in it that waits. False with errno
 * when no copy can go into it; one that waits in it for better times stays,
 * and w->head is its head then */
static inline bool wholesave_beside(wholesave *w)
{
	char p[WHOLESAVE_ROOT + WHOLESAVE_REL];
	struct stat st;

	if (!wholesave_path(p, w->root, WHOLESAVE_NAME)) return false;
	w->fd = open(p, O_RDWR | O_CLOEXEC | O_NOFOLLOW);
	if (w->fd < 0 && errno == ENOENT) {
		w->fd = open(p, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0666);
		w->made = true;
	}
	if (w->fd < 0) return false;
	while (flock(w->fd, LOCK_EX))           /* one save at a time */
		if (errno != EINTR) return false;
	if (fstat(w->fd, &st)) return false;
	if (st.st_size < WHOLESAVE_DATA) {
		/* A new one. Its places can have been another such file's, whose
		 * head is then there until they are written: no byte of a save
		 * before the empty heads are out */
		wholesave_grows(w->fd, st.st_size);
		if (!wholesave_blank(w->fd)) return false;
		w->grew = true;
		wholesave_places(w);
		if (fsync(w->fd)) { }
		return true;
	}
	/* One that a cut or a full card stopped goes first */
	if (wholesave_mend_open(w, true) >= 0) return true;
	/* It waits for room, or for what this moment has too little of. Any other
	 * fault is there tomorrow too, and it gives its place up */
	if (errno == ENOSPC || errno == EROFS || errno == ENOMEM || errno == EMFILE || errno == ENFILE) return false;
	w->head.n = 0;
	return wholesave_blank(w->fd);
}

/* Whether the card has `more` places left, and some for its own names */
static inline bool wholesave_room(const char *root, uint64_t more, uint64_t unit)
{
	struct statvfs fs;

	/* Not asked for nothing: the first answer after a mount can read a FAT32 card's whole table */
	return !more || statvfs(root, &fs) || (uint64_t)fs.f_bavail * fs.f_frsize >= (more + 8) * unit;
}

/* The new files into the file beside, with their sums into the head. What the
 * save's own files grow by (wholesave_room) has to fit too, before one is touched */
static inline bool wholesave_take(wholesave *w, const wholesave_file *f, uint64_t more, uint64_t unit)
{
	off_t at = WHOLESAVE_DATA;
	uint64_t all = WHOLESAVE_DATA;
	struct stat st;
	uint32_t i;

	if (fstat(w->fd, &st)) return false;
	for (i = 0; i < w->head.n; i++) all += f[i].len;
	w->grew = all > (uint64_t)st.st_size;
	if (w->grew) wholesave_grows(w->fd, st.st_size);
	for (i = 0; i < w->head.n; i++) {
		w->head.f[i].sum = wholesave_sum(WHOLESAVE_SUM0, f[i].data, f[i].len);
		if (!wholesave_write(w->fd, f[i].data, f[i].len, at)) break;
		at += (off_t)f[i].len;
	}
	if (i == w->head.n && wholesave_room(w->root, more, unit)) return true;
	if (w->grew && ftruncate(w->fd, st.st_size)) { }   /* a full card gets back what this took */
	w->grew = false;
	return false;
}

/* The `n` files of a new save into the file beside those of `root`, a folder
 * that is there. Nothing when the save has all of it already; else all of
 * them, so that the files of one save have one time. Nothing of the save is
 * touched, but where there can be no copy: then it is written here and now, as
 * before there was one, and nothing is left to do. False with errno when it
 * does not fit, or could not be: `w` is closed then, and the save before is as
 * it was where the card had no room */
static inline bool wholesave_copy(wholesave *w, const char *root, const wholesave_file *f, int n)
{
	char p[WHOLESAVE_ROOT + WHOLESAVE_REL];
	uint64_t more = 0, unit;
	struct stat st;
	bool beside, same, own = false;
	uint32_t k;
	int i;

	wholesave_start(w, root);
	if (strlen(root) >= WHOLESAVE_ROOT || n > WHOLESAVE_FILES) {
		errno = ENAMETOOLONG;
		return false;
	}
	for (i = 0; i < n; i++)
		if (strlen(f[i].rel) >= WHOLESAVE_REL || !wholesave_below(f[i].rel)) {
			errno = EINVAL;
			return false;
		}
	beside = wholesave_beside(w);
	same = !w->missed;                      /* what reads the same then is not on the card */
	/* This save after one that waits, of the same files */
	for (k = 0; !beside && k < w->head.n; k++)
		for (i = 0; i < n; i++) own = own || !strcasecmp(w->head.f[k].rel, f[i].rel);
	unit = !stat(root, &st) && st.st_blksize > 0 ? (uint64_t)st.st_blksize : 4096;   /* on FAT32 and exFAT a place of the card */
	memset(&w->head, 0, sizeof w->head);
	memcpy(w->head.magic, "ZYSAVE1\n", 8);
	w->head.n = (uint32_t)n;
	w->slot = 0;
	for (i = 0; i < n; i++) {
		uint64_t has = 0;

		if (!wholesave_path(p, root, f[i].rel)) goto no;
		same = same && wholesave_same(p, f[i].data, f[i].len);
		if (!stat(p, &st)) has = (uint64_t)st.st_size;
		if (f[i].len > has) more += (f[i].len + unit - 1) / unit - (has + unit - 1) / unit;
		snprintf(w->head.f[i].rel, WHOLESAVE_REL, "%s", f[i].rel);
		w->head.f[i].len = f[i].len;
	}
	if (same) {                             /* nothing new: it never counts */
		wholesave_close(w);
		return true;
	}
	wholesave_times(w);
	if (beside && wholesave_take(w, f, more, unit)) return true;
	if (!wholesave_room(root, more, unit)) {
		errno = ENOSPC;
		goto no;
	}
	if (!wholesave_open(w) || !wholesave_over(w, f)) goto no;
	if (!wholesave_flush(w)) { }            /* no more is known of it than before */
	if (own && !wholesave_empty(w->fd)) { }
	wholesave_close(w);
	return true;
no:
	wholesave_close(w);
	return false;
}

/* At a start, with no game running: a save below `root` that a cut stopped is
 * made whole. As wholesave_mend_open; 0 too when a game or another start is at
 * it just now, but with `wait` that is waited for */
static inline int wholesave_mend(const char *root, bool wait)
{
	char p[WHOLESAVE_ROOT + WHOLESAVE_REL];
	wholesave w;
	int r = 0;

	wholesave_start(&w, root);
	if (strlen(root) >= WHOLESAVE_ROOT || !wholesave_path(p, root, WHOLESAVE_NAME)) return -1;
	w.fd = open(p, O_RDWR | O_CLOEXEC | O_NOFOLLOW);
	if (w.fd < 0) return errno == ENOENT || errno == ENOTDIR ? 0 : -1;
	while ((r = flock(w.fd, wait ? LOCK_EX : LOCK_EX | LOCK_NB)) && errno == EINTR) { }
	if (!r) r = wholesave_mend_open(&w, false);
	else if (errno == EWOULDBLOCK) r = 0;
	wholesave_close(&w);
	return r;
}

#endif
