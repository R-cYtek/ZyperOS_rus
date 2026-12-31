/* SPDX-License-Identifier: GPL-3.0-only */
/* ZyperOS's own older copies (src/syncolder.h) */
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "leftover.h"
#include "safemove.h"
#include "syncolder.h"

#define TRIES 60    /* names a second apart, before it is given up */

void syncolder_stamp(time_t t, char out[SYNCOLDER_STAMP])
{
	struct tm tm;

	localtime_r(&t, &tm);
	strftime(out, SYNCOLDER_STAMP, "%Y%m%d-%H%M%S", &tm);
}

/* Where a name's ending starts (".srm"), its end when it has none */
static const char *ending(const char *file)
{
	const char *dot = strrchr(file, '.');

	return dot && dot != file ? dot : file + strlen(file);
}

void syncolder_name(const char *file, time_t t, char *out, size_t n)
{
	const char *end = ending(file);
	char at[SYNCOLDER_STAMP];

	syncolder_stamp(t, at);
	snprintf(out, n, "%.*s~%s%s", (int)(end - file), file, at, end);
}

/* "~20261226-013000" */
static bool stamped(const char *s)
{
	return s[0] == '~' && strspn(s + 1, "0123456789") == 8 && s[9] == '-' && strspn(s + 10, "0123456789") >= 6;
}

bool syncolder_of(const char *file, const char *version)
{
	const char *end = ending(file), *at;
	const size_t base = (size_t)(end - file), l = strlen(version), e = strlen(end);

	if (l < base + SYNCOLDER_STAMP + e || strncasecmp(version, file, base) || strcasecmp(version + l - e, end)) return false;
	at = version + base;
	if (!stamped(at)) return false;
	return l == base + SYNCOLDER_STAMP + e || (l == base + 2 * SYNCOLDER_STAMP + e && stamped(at + SYNCOLDER_STAMP));
}

static int folder_open(const char *p) { return open(p, O_RDONLY | O_DIRECTORY | O_CLOEXEC); }

/* The folder `p`, there or made. A new one's name is out on the card before
 * anything is put in it: on FAT32 a wait for the folder itself does not write
 * its entry in the one it is in */
static bool folder_made(const char *p)
{
	const char *leaf;
	int up;
	bool ok;

	if (mkdir(p, 0755)) return errno == EEXIST;
	if ((up = safemove_folder(p, &leaf)) < 0) return false;
	ok = !SAFEMOVE_FSYNC(up);
	safemove_close(up);
	return ok;
}

/* `vdir` and the folders above it that are not there yet */
static bool folders(const char *vdir)
{
	char p[1200];
	size_t i;

	if (snprintf(p, sizeof p, "%s", vdir) >= (int)sizeof p) return false;
	for (i = 1; p[i]; i++)
		if (p[i] == '/') {
			p[i] = '\0';
			if (!folder_made(p)) return false;
			p[i] = '/';
		}
	return folder_made(p);
}

/* ---- bytes ---------------------------------------------------------------- */

#ifdef __APPLE__
#define MTIME(st) (st)->st_mtimespec
#else
#define MTIME(st) (st)->st_mtim
#endif

/* A file's length and its bytes' sum (FNV-1a, 64 bits) */
typedef struct { long long len; uint64_t sum; } bytes;

/* `in` from its start, into `out` too when that is one (not -1) */
static bool pass(int in, int out, bytes *is)
{
	unsigned char b[16384];
	ssize_t n, i;

	is->len = 0;
	is->sum = 0xcbf29ce484222325u;
	if (lseek(in, 0, SEEK_SET)) return false;
	while ((n = read(in, b, sizeof b)) != 0) {
		if (n < 0) {
			if (errno == EINTR) continue;
			return false;
		}
		for (i = 0; i < n; i++) is->sum = (is->sum ^ b[i]) * 0x100000001b3u;
		is->len += n;
		for (i = 0; out >= 0 && i < n;) {
			ssize_t w = write(out, b + i, (size_t)(n - i));

			if (w > 0) i += w;
			else if (!w || errno != EINTR) return false;
		}
	}
	return true;
}

static bool alike(const bytes *a, const bytes *b) { return a->len == b->len && a->sum == b->sum; }

/* A plain file to read; -1 (errno) */
static int plain_open(int dir, const char *name, struct stat *st)
{
	const int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);

	if (fd < 0) return -1;
	if (!fstat(fd, st) && S_ISREG(st->st_mode)) return fd;
	close(fd);
	errno = EINVAL;
	return -1;
}

/* `in` whole into `to`, a new file of `dir`, and out on the card with its
 * time (`t`, NULL: now). Its bytes are `is`, or it changed as it was read.
 * False (errno) with no such file, but EEXIST: that one is another's */
static bool write_new(int in, const bytes *is, int dir, const char *to, const struct timespec *t)
{
	const struct timespec at[2] = { t ? *t : (struct timespec){ 0, UTIME_NOW }, t ? *t : (struct timespec){ 0, UTIME_NOW } };
	const int out = openat(dir, to, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
	bytes got;
	bool ok;
	int err;

	if (out < 0) return false;
	errno = 0;
	ok = pass(in, out, &got) && alike(&got, is) && !futimens(out, at) && !SAFEMOVE_FSYNC(out);
	err = errno;
	if (close(out)) ok = false;
	if (!ok) unlinkat(dir, to, 0);
	errno = err ? err : EIO;
	return ok;
}

/* ---- a file as it was ------------------------------------------------------ */

static bool look(int d, const char *name, syncolder_was *was)
{
	was->fd = plain_open(d, name, &was->st);
	return was->fd >= 0 || errno == ENOENT;
}

static bool still(int d, const char *name, const syncolder_was *was)
{
	struct stat st;

	if (fstatat(d, name, &st, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT && was->fd < 0;
	return was->fd >= 0 && st.st_dev == was->st.st_dev && st.st_ino == was->st.st_ino && st.st_size == was->st.st_size &&
	       MTIME(&st).tv_sec == MTIME(&was->st).tv_sec && MTIME(&st).tv_nsec == MTIME(&was->st).tv_nsec;
}

bool syncolder_look(const char *dir, const char *name, syncolder_was *was)
{
	const int d = folder_open(dir);
	bool ok;

	was->fd = -1;
	if (d < 0) return false;
	ok = look(d, name, was);
	safemove_close(d);
	return ok;
}

bool syncolder_still(const char *dir, const char *name, const syncolder_was *was)
{
	const int d = folder_open(dir);
	/* No folder, no file: as it was, for one that was not there */
	const bool is = d >= 0 ? still(d, name, was) : (errno == ENOENT || errno == ENOTDIR) && was->fd < 0;

	safemove_close(d);
	return is;
}

void syncolder_seen(syncolder_was *was)
{
	safemove_close(was->fd);
	was->fd = -1;
}

bool syncolder_same(const char *dir, const char *a, const char *b)
{
	const int d = folder_open(dir);
	struct stat x, y;
	bytes p, q;
	bool same = false;
	int fa, fb;

	if (d < 0) return false;
	fa = plain_open(d, a, &x);
	fb = plain_open(d, b, &y);
	if (fa >= 0 && fb >= 0 && x.st_size == y.st_size) same = pass(fa, -1, &p) && pass(fb, -1, &q) && alike(&p, &q);
	safemove_close(fa);
	safemove_close(fb);
	safemove_close(d);
	return same;
}

/* ---- another name with the same data ---------------------------------------- */

/* The same bytes in `a` and `b`; true too when one can't be read: not known */
static bool may_be_one(int da, const char *a, int db, const char *b)
{
	struct stat x, y;
	bytes p, q;
	const int fa = plain_open(da, a, &x), fb = plain_open(db, b, &y);
	const bool differ = fa >= 0 && fb >= 0 && pass(fa, -1, &p) && pass(fb, -1, &q) && !alike(&p, &q);

	safemove_close(fa);
	safemove_close(fb);
	return !differ;
}

static bool is_file(const struct stat *st, const syncolder_was *was)
{
	return was && was->fd >= 0 && st->st_dev == was->st.st_dev && st->st_ino == was->st.st_ino;
}

/* `name` in `d` out of the way with nothing given back, when any other file of
 * `d` or `also` (-1: none) may be on its data: renamed to a kept name of that
 * one's, beside it. Of more than one the shortest name, which is the game's
 * own save where that is one of them, as its writer asks for its own kept
 * names. The others are read here, which takes time: only while `name` is `was`
 * still (NULL: a part, which no other program writes), asked last. 1: so,
 * `name` is free. 0: it has its data alone, and is as it was. -1: not known,
 * not renamed, or another file now: it is not to be removed or replaced */
static int apart(int d, const char *name, int also, const syncolder_was *was, const syncolder_was *own, const syncolder_was *own2)
{
	const int in[2] = { d, also };
	char of[NAME_MAX + 1] = "", owner[NAME_MAX + 1], kept[NAME_MAX + 1];
	struct stat n, st;
	struct dirent *e;
	int i, at = -1;

	if (fstatat(d, name, &n, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	/* No bytes of its own, so none to give back */
	if (!S_ISREG(n.st_mode) || !n.st_size) return 0;
	for (i = 0; i < 2 && in[i] >= 0; i++) {
		const int fd = openat(in[i], ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		DIR *l = fd < 0 ? NULL : fdopendir(fd);
		int err;

		if (!l) {
			safemove_close(fd);
			return -1;
		}
		while ((errno = 0, e = readdir(l))) {
			if ((!i && !strcasecmp(e->d_name, name)) || fstatat(in[i], e->d_name, &st, AT_SYMLINK_NOFOLLOW)) continue;
			if (!S_ISREG(st.st_mode) || st.st_size != n.st_size || st.st_mtime != n.st_mtime) continue;
			if (is_file(&st, own) || is_file(&st, own2) || !may_be_one(d, name, in[i], e->d_name)) continue;
			if (!leftover_kept_of(e->d_name, owner, sizeof owner)) snprintf(owner, sizeof owner, "%s", e->d_name);
			if (at >= 0 && strlen(owner) >= strlen(of)) continue;
			memcpy(of, owner, sizeof of);
			at = in[i];
		}
		err = errno;
		closedir(l);
		if (err) return -1;
	}
	if (at >= 0 && !leftover_free_name(at, of, kept, sizeof kept) &&
	    (errno != ENAMETOOLONG || !leftover_free_name(at, NULL, kept, sizeof kept)))
		return -1;
	if (was && !still(d, name, was)) return -1;
	if (at < 0) return 0;
	return safemove_new_at(d, name, at, kept) == SAFEMOVE_NOT ? -1 : 1;
}

/* `name` to a kept name of its own, with nothing given back */
static bool spared(int d, const char *name)
{
	char kept[NAME_MAX + 1];

	if (!leftover_free_name(d, name, kept, sizeof kept) &&
	    (errno != ENAMETOOLONG || !leftover_free_name(d, NULL, kept, sizeof kept)))
		return false;
	if (safemove_new_at(d, name, d, kept) != SAFEMOVE_DONE) return false;
	fprintf(stderr, "sync: %s can't be read: kept as %s\n", name, kept);
	return true;
}

bool syncolder_spare(const char *dir, const char *name, const syncolder_was *was)
{
	const int d = folder_open(dir);
	const bool ok = d >= 0 && was->fd >= 0 && still(d, name, was) && spared(d, name);

	safemove_close(d);
	return ok;
}

bool syncolder_reads(const char *dir, const char *name)
{
	const int d = folder_open(dir);
	struct stat st;
	bytes is;
	int fd = -1;
	bool ok;

	if (d < 0) return errno == ENOENT || errno == ENOTDIR;
	fd = plain_open(d, name, &st);
	ok = fd >= 0 ? pass(fd, -1, &is) : errno == ENOENT;
	safemove_close(fd);
	safemove_close(d);
	return ok;
}

/* The folder `also` to ask in: false when it is there and can't be opened */
static bool also_open(const char *also, int *fd)
{
	*fd = also ? folder_open(also) : -1;
	return *fd >= 0 || !also || errno == ENOENT || errno == ENOTDIR;
}

/* ---- the copy being made --------------------------------------------------- */

#define NOTE ".older-copy.zyperos-new"
#define NOTE_HEAD "zyperos-older-copy\t1\t"
#define NOTE_END "\nend\n"
#define NOTE_MAX 1200

/* One copy is made at a time: a note names one */
static pthread_mutex_t making = PTHREAD_MUTEX_INITIALIZER;

static bool note_gone(int v)
{
	return (!unlinkat(v, NOTE, 0) || errno == ENOENT) && !SAFEMOVE_FSYNC(v);
}

/* Written in place and good only with its last line, so one that is cut short
 * is no note; nothing has been made then. On the card before the copy is */
static bool note_write(int v, const char *name, const bytes *is)
{
	char text[NOTE_MAX];
	const int n = snprintf(text, sizeof text, NOTE_HEAD "%lld\t%016llx\t%s" NOTE_END, is->len, (unsigned long long)is->sum, name);
	int fd;
	bool ok;

	if (n >= (int)sizeof text || (fd = openat(v, NOTE, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644)) < 0) return false;
	ok = write(fd, text, (size_t)n) == n && !SAFEMOVE_FSYNC(fd);
	if (close(fd)) ok = false;
	if (ok && !SAFEMOVE_FSYNC(v)) return true;
	note_gone(v);
	return false;
}

/* The name in a note's `text` and what its copy is; NULL: no whole note */
static char *note_read(char *text, size_t n, bytes *is)
{
	const size_t head = sizeof NOTE_HEAD - 1, end = sizeof NOTE_END - 1;
	char *p, *q;

	if (n < head + end || strlen(text) != n || strncmp(text, NOTE_HEAD, head) || strcmp(text + n - end, NOTE_END)) return NULL;
	text[n - end] = '\0';
	is->len = strtoll(text + head, &p, 10);
	if (p == text + head || *p != '\t') return NULL;
	is->sum = strtoull(p + 1, &q, 16);
	if (q != p + 17 || *q != '\t' || !q[1] || strchr(q + 1, '/')) return NULL;
	return q + 1;
}

static bool note_end(int v, char *part, size_t pn)
{
	char text[NOTE_MAX + 1], *name;
	struct stat st;
	bytes was, is = { 0, 0 };
	ssize_t n;
	int fd = plain_open(v, NOTE, &st);

	if (part) part[0] = '\0';
	if (fd < 0) return errno == ENOENT;
	n = read(fd, text, NOTE_MAX);
	safemove_close(fd);
	if (n < 0) return false;
	text[n] = '\0';
	if (!(name = note_read(text, (size_t)n, &was))) return note_gone(v);
	if ((fd = plain_open(v, name, &st)) >= 0) {
		const bool other = st.st_size != was.len, known = other || pass(fd, -1, &is);
		const bool whole = !other && known && alike(&is, &was);

		safemove_close(fd);
		/* One that can't be read may be whole: not shown, and not removed.
		 * The part is off the card before its note is */
		if (!known || (!whole && (unlinkat(v, name, 0) || SAFEMOVE_FSYNC(v)))) {
			if (part) snprintf(part, pn, "%s", name);
			return false;
		}
	} else if (errno != ENOENT) {
		if (part) snprintf(part, pn, "%s", name);
		return false;
	}
	return note_gone(v);
}

bool syncolder_end(const char *vdir, char *part, size_t n)
{
	const int v = folder_open(vdir);
	bool ok;

	if (part) part[0] = '\0';
	if (v < 0) return errno == ENOENT || errno == ENOTDIR;
	pthread_mutex_lock(&making);
	ok = note_end(v, part, n);
	pthread_mutex_unlock(&making);
	safemove_close(v);
	return ok;
}

/* `in`, whose bytes are `is`, as `to` in the older copies: the note, the copy
 * and its name on the card, the note gone. False with errno */
static bool copy_as(int in, const bytes *is, const struct timespec *t, int v, const char *to)
{
	struct stat st;
	int err;

	/* A name that is there is not one to write a note for: the note's copy is
	 * removed when its bytes are others */
	if (!fstatat(v, to, &st, AT_SYMLINK_NOFOLLOW)) {
		errno = EEXIST;
		return false;
	}
	if (errno != ENOENT) return false;
	if (!note_write(v, to, is)) {
		errno = EIO;
		return false;
	}
	if (write_new(in, is, v, to, t)) {
		if (!SAFEMOVE_FSYNC(v)) return note_gone(v);
		unlinkat(v, to, 0);
		errno = EIO;
	}
	err = errno;
	/* The copy's removal is out before the note's, and the note stays with a
	 * part the card did not remove. EEXIST: that name is another's file */
	if (err == EEXIST || (fstatat(v, to, &st, AT_SYMLINK_NOFOLLOW) && errno == ENOENT && !SAFEMOVE_FSYNC(v))) note_gone(v);
	errno = err;
	return false;
}

/* The note free for the next copy. One whose copy can't be read, or not be
 * removed, is in no other copy's way: that copy goes under a kept name, which
 * no list shows and nothing removes, and it may be whole */
static bool note_free(int v, char *bad, size_t n)
{
	char kept[NAME_MAX + 1];

	if (note_end(v, bad, n)) return true;
	if (!bad[0]) return false;
	if (!leftover_free_name(v, bad, kept, sizeof kept) &&
	    (errno != ENAMETOOLONG || !leftover_free_name(v, NULL, kept, sizeof kept)))
		return false;
	if (safemove_new_at(v, bad, v, kept) != SAFEMOVE_DONE) return false;
	fprintf(stderr, "sync: an older copy can't be read: kept as %s\n", kept);
	return note_gone(v);
}

bool syncolder_copy(const char *dir, const char *name, const char *vdir, const char *file, syncolder_was *made)
{
	const time_t now = time(NULL);
	char once[900], twice[950], bad[NAME_MAX + 1];
	int from, in = -1, v = -1, k = 0;
	bool two = true, done = false;
	struct stat st;
	bytes is;

	if (made) made->fd = -1;
	if (!folders(vdir) || (from = folder_open(dir)) < 0) return false;
	pthread_mutex_lock(&making);
	if ((v = folder_open(vdir)) >= 0 && (in = plain_open(from, name, &st)) >= 0 && note_free(v, bad, sizeof bad) && pass(in, -1, &is)) {
		const struct timespec t = MTIME(&st);

		while (k < TRIES && !done) {
			syncolder_name(file, now + k, once, sizeof once);
			syncolder_name(once, now + k, twice, sizeof twice);
			done = copy_as(in, &is, &t, v, two ? twice : once);
			if (done) {
				if (made) (void)look(v, two ? twice : once, made);
				break;
			}
			if (errno == EEXIST) k++;
			else if (errno == ENAMETOOLONG && two) two = false;
			else break;
		}
	}
	pthread_mutex_unlock(&making);
	safemove_close(in);
	safemove_close(v);
	safemove_close(from);
	return done;
}

/* ---- a file removed, a file replaced --------------------------------------- */

bool syncolder_gone(const char *dir, const char *name, const char *also, const syncolder_was *was, const syncolder_was *own)
{
	const int d = folder_open(dir);
	bool ok = false;
	int v = -1, r = -1;

	if (d >= 0 && also_open(also, &v) && still(d, name, was)) r = apart(d, name, v, was, own, NULL);
	if (r >= 0) ok = (r || !unlinkat(d, name, 0)) && !SAFEMOVE_FSYNC(d);
	safemove_close(v);
	safemove_close(d);
	return ok;
}

bool syncolder_aside(const char *dir, const char *name, const char *vdir, const char *file)
{
	syncolder_was was, made = { .fd = -1 };
	const bool ok = syncolder_look(dir, name, &was) && was.fd >= 0 && syncolder_copy(dir, name, vdir, file, &made) &&
	                syncolder_gone(dir, name, vdir, &was, &made);

	syncolder_seen(&made);
	syncolder_seen(&was);
	return ok;
}

bool syncolder_move(const char *dir, const char *name, const char *vdir, const char *file, const syncolder_was *was)
{
	const time_t now = time(NULL);
	char once[900], twice[950];
	int from, v = -1, k = 0, r = SAFEMOVE_NOT;
	bool two = true;

	if (!folders(vdir) || (from = folder_open(dir)) < 0) return false;
	v = folder_open(vdir);
	while (v >= 0 && k < TRIES && r == SAFEMOVE_NOT && still(from, name, was)) {
		syncolder_name(file, now + k, once, sizeof once);
		syncolder_name(once, now + k, twice, sizeof twice);
		r = safemove_new_at(from, name, v, two ? twice : once);
		if (r != SAFEMOVE_NOT) break;
		if (errno == EEXIST) k++;
		else if (errno == ENAMETOOLONG && two) two = false;
		else break;
	}
	safemove_close(v);
	safemove_close(from);
	return r == SAFEMOVE_DONE;
}

/* What a part of `name` is called. Diatom's own files: as Diatom calls it,
 * which a game's start takes when the save has no name (diatom/src/save.c).
 * With no file under the name from the start (`fresh`) none is to be taken
 * so: a part the power cut can have the whole length, and what it is copied
 * from is still there. That and another core's: as Sync's folders leave out in
 * each of them */
static const char *part_end(const char *name, bool fresh)
{
	static const char *const OURS[] = { ".srm", ".rtc", ".state", ".png", ".bmp" };
	size_t i;

	for (i = 0; !fresh && i < sizeof OURS / sizeof *OURS; i++)
		if (!strcasecmp(ending(name), OURS[i])) return ".tmp";
	return ".zyperos-new";
}

/* `part` of `name` free to write. One that is there and is not `from`'s bytes
 * can be a save that was written whole and has no name yet, when it is no
 * shorter than the one that has: kept, as Diatom does */
static bool part_free(int d, const char *part, const char *name, int also, const bytes *from)
{
	char kept[NAME_MAX + 1];
	struct stat p, n;
	bytes is;
	int fd = plain_open(d, part, &p), r;
	bool same;

	if (fd < 0) return errno == ENOENT;
	same = p.st_size == from->len && pass(fd, -1, &is) && alike(&is, from);
	safemove_close(fd);
	if (!same && p.st_size && !strcasecmp(ending(name), ".srm") &&
	    (fstatat(d, name, &n, AT_SYMLINK_NOFOLLOW) || p.st_size >= n.st_size))
		return (leftover_free_name(d, name, kept, sizeof kept) ||
		        (errno == ENAMETOOLONG && leftover_free_name(d, NULL, kept, sizeof kept))) &&
		       safemove_new_at(d, part, d, kept) == SAFEMOVE_DONE;
	if ((r = apart(d, part, also, NULL, NULL, NULL))) return r > 0;
	return !unlinkat(d, part, 0) || errno == ENOENT;
}

bool syncolder_over(const char *fdir, const char *from, const char *dir, const char *name, bool now, const char *also,
                    const syncolder_was *was, const syncolder_was *own, bool spare, syncolder_was *put)
{
	const int fd = folder_open(fdir), d = folder_open(dir);
	char part[NAME_MAX + 1];
	struct stat st;
	bytes is;
	int in = -1, v = -1, r = SAFEMOVE_NOT;

	put->fd = -1;
	if (fd >= 0 && d >= 0 && also_open(also, &v) &&
	    snprintf(part, sizeof part, "%s%s", name, part_end(name, was->fd < 0)) < (int)sizeof part &&
	    (in = plain_open(fd, from, &st)) >= 0 && pass(in, -1, &is) && part_free(d, part, name, v, &is)) {
		const struct timespec t = MTIME(&st);

		if (write_new(in, &is, d, part, now ? NULL : &t)) {
			int free_now = -1;

			/* Only the one that was looked at is replaced; and its place
			 * is not given back while any other name has it too */
			if (look(d, part, put) && put->fd >= 0 && still(d, name, was)) free_now = apart(d, name, v, was, own, put);
			if (!free_now && spare && was->fd >= 0) free_now = spared(d, name) ? 1 : -1;
			/* With no file there, one that comes now is not replaced */
			if (free_now > 0 || (!free_now && was->fd < 0)) r = safemove_new_at(d, part, d, name);
			else if (!free_now) r = safemove_synced_at(d, part, d, name);
			/* and one that came since is not the one put there */
			if (r == SAFEMOVE_DONE && !still(d, name, put)) r = SAFEMOVE_UNSYNCED;
			/* With nothing under the name the part is all there is of it */
			if (r == SAFEMOVE_NOT && !fstatat(d, name, &st, AT_SYMLINK_NOFOLLOW)) unlinkat(d, part, 0);
		}
	}
	safemove_close(in);
	safemove_close(v);
	safemove_close(d);
	safemove_close(fd);
	return r == SAFEMOVE_DONE;
}

/* ---- a save of many files --------------------------------------------------- */

bool syncolder_folder(const char *vdir, const char *save, const char *stamp, char *out, size_t n)
{
	size_t l = strlen(save);

	/* Room for the time in a name of 255 bytes, and no letter cut */
	if (l > 200) for (l = 200; l && ((unsigned char)save[l] & 0xc0) == 0x80; l--) { }
	return snprintf(out, n, "%s/%.*s %s", vdir, (int)l, save, stamp) < (int)n;
}

bool syncolder_gathered(const char *vdir, const char *part, const char *save)
{
	const time_t now = time(NULL);
	const int d = folder_open(vdir);
	char to[1600], at[SYNCOLDER_STAMP];
	int k, r = SAFEMOVE_NOT;

	if (d < 0) return false;
	for (k = 0; k < TRIES; k++) {
		syncolder_stamp(now + k, at);
		if (!syncolder_folder(vdir, save, at, to, sizeof to)) break;
		r = safemove_new_at(d, part, d, strrchr(to, '/') + 1);
		if (r != SAFEMOVE_NOT || errno != EEXIST) break;
	}
	safemove_close(d);
	return r == SAFEMOVE_DONE;
}
