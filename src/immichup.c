/* SPDX-License-Identifier: GPL-3.0-only */
/* What of the card is in Immich. See src/immichup.h. */
#include "immichup.h"

#include "macfiles.h"
#include "sha1.h"
#include "shotname.h"
#include "syncfile.h"
#include "textadd.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define HEAD "immich "

/* ---- a set of names, by their hash --------------------------------------- */

/* 64 bits a name, so ten thousand of them are 160 KB and not 3 MB; two
 * names of one hash are one in a hundred billion cards */
typedef struct {
	uint64_t *v;
	uint64_t *w;     /* a word beside each, where the set has them */
	size_t cap, n;
	bool words;
} hset;

static uint64_t hash(const char *s)
{
	uint64_t h = 14695981039346656037ull;

	for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ull;
	return h ? h : 1;
}

/* Its place, or -1 */
static long hset_at(const hset *s, uint64_t h)
{
	if (!s->cap) return -1;
	for (size_t i = h & (s->cap - 1);; i = (i + 1) & (s->cap - 1)) {
		if (!s->v[i]) return -1;
		if (s->v[i] == h) return (long)i;
	}
}

static bool hset_put(hset *s, uint64_t h, uint64_t word)
{
	const long was = hset_at(s, h);

	if (was >= 0) {
		if (s->words) s->w[was] = word;
		return true;
	}
	if ((s->n + 1) * 2 > s->cap) {
		size_t cap = s->cap ? s->cap * 2 : 256;
		uint64_t *v = calloc(cap, sizeof *v), *w = s->words ? calloc(cap, sizeof *w) : NULL;

		if (!v || (s->words && !w)) { free(v); free(w); return false; }
		for (size_t i = 0; i < s->cap; i++) {
			size_t at;

			if (!s->v[i]) continue;
			for (at = s->v[i] & (cap - 1); v[at]; at = (at + 1) & (cap - 1)) ;
			v[at] = s->v[i];
			if (w) w[at] = s->w[i];
		}
		free(s->v);
		free(s->w);
		s->v = v;
		s->w = w;
		s->cap = cap;
	}
	for (size_t i = h & (s->cap - 1);; i = (i + 1) & (s->cap - 1))
		if (!s->v[i]) {
			s->v[i] = h;
			if (s->words) s->w[i] = word;
			s->n++;
			return true;
		}
}

/* ---- the list ------------------------------------------------------------ */

/* A path's word is which file it is, and `psha`'s the hash of its SHA-1; a
 * SHA-1's is 0 for one that waits again (immup_forget_gone) */
struct immup_list { hset path, psha, sha; };

/* Which file it is, in a word, never 0. The time's place in a quarter of an
 * hour and not the time: a FAT card keeps the clock on the wall, so another
 * time zone moves every file's by quarters, and by nothing else. Two seconds
 * is what such a card tells apart. */
static uint64_t mark(long size, long mtime)
{
	return (uint64_t)(size > 0 ? size : 1) << 10 | (uint64_t)(((mtime % 900) + 900) % 900 / 2);
}

void immup_free(immup_list *l)
{
	if (!l) return;
	free(l->path.v);
	free(l->path.w);
	free(l->psha.v);
	free(l->psha.w);
	free(l->sha.v);
	free(l->sha.w);
	free(l);
}

static void list_path(const char *card, char *out, size_t n)
{
	snprintf(out, n, "%s/%s", card, IMMUP_LIST);
}

/* "<40 hex digits>\t<size>.<time>\t<a path>", its end taken off already: the
 * path, and which file it is */
static const char *line_path(const char *s, uint64_t *which)
{
	unsigned long long size;
	unsigned at;
	int n = 0;

	for (int i = 0; i < 40; i++)
		if (!isxdigit((unsigned char)s[i])) return NULL;
	if (s[40] != '\t' || sscanf(s + 41, "%19llu.%3u%n", &size, &at, &n) != 2 || !n || s[41 + n] != '\t' || !s[42 + n]) return NULL;
	*which = (uint64_t)size << 10 | (at & 1023);
	return s + 42 + n;
}

/* A SHA-1 as the server and the list write it, whatever its letters' case */
static uint64_t sha_hash(const char *sha)
{
	char s[41];

	snprintf(s, sizeof s, "%.40s", sha);
	for (char *p = s; *p; p++) *p = (char)tolower((unsigned char)*p);
	return hash(s);
}

static bool list_put(immup_list *l, const char *path, uint64_t which, const char *sha)
{
	const uint64_t h = sha_hash(sha), p = hash(path);

	return hset_put(&l->path, p, which) && hset_put(&l->psha, p, h) && hset_put(&l->sha, h, 1);
}

/* The first line of a file of this account's: past "immich <its id> " */
static const char *head_of(char *line, const char *user)
{
	const size_t n = strlen(user);
	char *who = line + sizeof HEAD - 1;

	if (strncmp(line, HEAD, sizeof HEAD - 1) || !strchr(line, '\n') || strncasecmp(who, user, n) || (who[n] != ' ' && who[n] != '\n')) return NULL;
	return who + n;
}

immup_whose immup_read(const char *card, const char *user, immup_list **out)
{
	immup_list *l = calloc(1, sizeof *l);
	immup_whose whose = IMMUP_NEW;
	char p[1536], line[1024];
	FILE *f;

	*out = l;
	list_path(card, p, sizeof p);
	if (!l) return IMMUP_NEW;
	l->path.words = l->psha.words = l->sha.words = true;
	if (!(f = fopen(p, "r"))) return errno == ENOENT || errno == ENOTDIR ? IMMUP_NEW : IMMUP_UNREAD;
	if (fgets(line, sizeof line, f) && !strncmp(line, HEAD, sizeof HEAD - 1) && strchr(line, '\n')) {
		char *who = line + sizeof HEAD - 1;

		who[strcspn(who, " \n")] = '\0';
		whose = !strcasecmp(who, user) ? IMMUP_OURS : IMMUP_OTHER;
	}
	while (whose == IMMUP_OURS && fgets(line, sizeof line, f)) {
		size_t n = strlen(line);
		const char *path;
		uint64_t which;

		if (!n || line[n - 1] != '\n') continue;
		line[n - 1] = '\0';
		if (!(path = line_path(line, &which))) continue;
		line[40] = '\0';
		if (!list_put(l, path, which, line)) break;
	}
	if (ferror(f)) whose = IMMUP_UNREAD;
	fclose(f);
	return whose;
}

bool immup_begin(const char *card, const char *user, const char *url)
{
	char p[1536], dir[1536], head[512];
	int n = snprintf(head, sizeof head, HEAD "%s %s\n", user, url);

	list_path(card, p, sizeof p);
	snprintf(dir, sizeof dir, "%s", p);
	*strrchr(dir, '/') = '\0';
	return n > 0 && (size_t)n < sizeof head && syncfile_mkdirs(dir) && syncfile_write_if_changed(p, head, (size_t)n) >= 0;
}

bool immup_has(const immup_list *l, const char *path)
{
	const long at = hset_at(&l->path, hash(path));

	return at >= 0 && l->path.w[at];
}

bool immup_has_sha(const immup_list *l, const char *sha)
{
	const long at = hset_at(&l->sha, sha_hash(sha));

	return at >= 0 && l->sha.w[at];
}

/* Where the list's last whole line ends */
static off_t whole_end(int fd)
{
	off_t end = lseek(fd, 0, SEEK_END);
	char b[512];

	while (end > 0) {
		size_t want = end < (off_t)sizeof b ? (size_t)end : sizeof b;
		ssize_t r = pread(fd, b, want, end - (off_t)want);

		if (r != (ssize_t)want) return -1;
		for (size_t i = want; i > 0; i--)
			if (b[i - 1] == '\n') return end - (off_t)(want - i);
		end -= (off_t)want;
	}
	return 0;
}

bool immup_add(const char *card, const immup_file *f, int n)
{
	char p[1536], *b;
	size_t at = 0;
	off_t end;
	bool ok;
	size_t cap = (size_t)n * 340;
	int fd;

	if (n <= 0) return true;
	list_path(card, p, sizeof p);
	/* The list is there, its first line written: one that is gone (the card
	 * was cleaned under us) is begun again by the next run */
	if (!(b = malloc(cap)) || (fd = open(p, O_RDWR | O_CLOEXEC)) < 0) { free(b); return false; }
	for (int i = 0; i < n; i++) {
		const uint64_t which = mark(f[i].size, f[i].mtime);

		text_addf(b, cap, &at, "%s\t%llu.%03u\t%s\n", f[i].sha, (unsigned long long)(which >> 10),
		          (unsigned)(which & 1023), f[i].path);
	}
	end = whole_end(fd);
	ok = end > 0 && ftruncate(fd, end) == 0 && pwrite(fd, b, at, end) == (ssize_t)at && fsync(fd) == 0;
	close(fd);
	free(b);
	return ok;
}

void immup_note(immup_list *l, const immup_file *f)
{
	list_put(l, f->path, mark(f->size, f->mtime), f->sha);
}

bool immup_empty(const immup_list *l)
{
	return !l || !l->path.n;
}

/* The list's lines of this account, one after another */
static FILE *list_open(const char *card, const char *user)
{
	char p[1536], line[1024];
	FILE *f;

	list_path(card, p, sizeof p);
	if (!(f = fopen(p, "r"))) return NULL;
	if (fgets(line, sizeof line, f) && head_of(line, user)) return f;
	fclose(f);
	return NULL;
}

/* The next whole one: its path, which file it is, and its SHA-1 in line[0..40] */
static const char *list_next(FILE *f, char *line, size_t cap, uint64_t *which)
{
	while (fgets(line, (int)cap, f)) {
		const size_t n = strlen(line);
		const char *path;

		if (!n || line[n - 1] != '\n') continue;
		line[n - 1] = '\0';
		if (!(path = line_path(line, which))) continue;
		line[40] = '\0';
		return path;
	}
	return NULL;
}

static bool is_file(const char *path, uint64_t which)
{
	struct stat st;

	return lstat(path, &st) == 0 && S_ISREG(st.st_mode) && mark((long)st.st_size, (long)st.st_mtime) == which;
}

int immup_held(const char *card, const char *user, immup_file **out)
{
	FILE *f = list_open(card, user);
	immup_file *v = NULL;
	hset had = { 0 };
	char line[1024], full[1536];
	const char *path;
	uint64_t which;
	int n = 0, cap = 0;
	bool ok = true;

	*out = NULL;
	if (!f) return 0;
	while (ok && (path = list_next(f, line, sizeof line, &which))) {
		if (strlen(path) >= sizeof v->path || hset_at(&had, hash(path)) >= 0) continue;
		snprintf(full, sizeof full, "%s/%s", card, path);
		if (!is_file(full, which)) continue;
		if (n == cap) {
			immup_file *g = realloc(v, (size_t)(cap = cap ? cap * 2 : 64) * sizeof *g);

			if (!g) { ok = false; break; }
			v = g;
		}
		memset(&v[n], 0, sizeof *v);
		snprintf(v[n].path, sizeof v->path, "%s", path);
		memcpy(v[n++].sha, line, 41);
		ok = hset_put(&had, hash(path), 0);
	}
	if (ferror(f)) ok = false;
	fclose(f);
	free(had.v);
	if (!ok) { free(v); return -1; }
	*out = v;
	return n;
}

bool immup_sha_of(const char *card, const char *user, const char *path, const char *file, char sha[41])
{
	FILE *f = list_open(card, user);
	char line[1024];
	const char *p;
	uint64_t which;
	bool ok = false;

	if (!f) return false;
	while ((p = list_next(f, line, sizeof line, &which)))
		if (!strcmp(p, path) && is_file(file, which)) {
			memcpy(sha, line, 41);
			ok = true;
		}
	fclose(f);
	return ok;
}

/* ---- what the server said of them ----------------------------------------- */

/* Its hashes cannot be written, so each SHA-1 is kept too */
struct immup_seen {
	long when;
	hset w;           /* a SHA-1's place in `v`, and one */
	struct { char sha[41]; long word; } *v;
	int n, cap;
};

immup_seen *immup_seen_new(long when)
{
	immup_seen *s = calloc(1, sizeof *s);

	if (s) {
		s->when = when;
		s->w.words = true;
	}
	return s;
}

void immup_seen_free(immup_seen *s)
{
	if (!s) return;
	free(s->w.v);
	free(s->w.w);
	free(s->v);
	free(s);
}

static long seen_at(const immup_seen *s, uint64_t h)
{
	const long at = hset_at(&s->w, h);

	return at >= 0 ? (long)s->w.w[at] - 1 : -1;
}

void immup_seen_put(immup_seen *s, const char *sha, long word)
{
	const uint64_t h = sha_hash(sha);
	long at = seen_at(s, h);

	if (at < 0) {
		if (s->n == s->cap) {
			const int cap = s->cap ? s->cap * 2 : 32;
			void *g = realloc(s->v, (size_t)cap * sizeof *s->v);

			if (!g) return;
			s->v = g;
			s->cap = cap;
		}
		if (!hset_put(&s->w, h, (uint64_t)s->n + 1)) return;
		at = s->n++;
		snprintf(s->v[at].sha, sizeof s->v[at].sha, "%.40s", sha);
	}
	s->v[at].word = word;
}

static void seen_path(const char *card, char *out, size_t n)
{
	snprintf(out, n, "%s/%s", card, IMMUP_SEEN);
}

immup_seen *immup_seen_read(const char *card, const char *user)
{
	immup_seen *s = NULL;
	char p[1536], line[256];
	const char *rest;
	FILE *f;

	seen_path(card, p, sizeof p);
	if (!(f = fopen(p, "r"))) return NULL;
	if (fgets(line, sizeof line, f) && (rest = head_of(line, user))) s = immup_seen_new(atol(rest));
	while (s && fgets(line, sizeof line, f)) {
		char *t = strchr(line, '\t');
		long word;

		if (!t || strlen(t + 1) != 41 || t[41] != '\n') continue;
		*t = t[41] = '\0';
		word = !strcmp(line, "gone") ? IMMUP_S_GONE : !strcmp(line, "trash") ? IMMUP_S_TRASH : atol(line);
		if (word > 0 && strspn(t + 1, "0123456789abcdefABCDEF") == 40) immup_seen_put(s, t + 1, word);
	}
	fclose(f);
	return s;
}

bool immup_seen_write(const char *card, const char *user, const immup_seen *s)
{
	const size_t cap = 128 + (size_t)s->n * 64;
	char p[1536], *b = malloc(cap);
	size_t at;
	bool ok;

	if (!b) return false;
	at = (size_t)snprintf(b, cap, HEAD "%.60s %ld\n", user, s->when);
	for (int i = 0; i < s->n; i++) {
		const long w = s->v[i].word;

		if (w == IMMUP_S_GONE || w == IMMUP_S_TRASH) text_addf(b, cap, &at, "%s\t%s\n", w == IMMUP_S_GONE ? "gone" : "trash", s->v[i].sha);
		else text_addf(b, cap, &at, "%ld\t%s\n", w, s->v[i].sha);
	}
	seen_path(card, p, sizeof p);
	ok = syncfile_write_if_changed(p, b, at) >= 0;
	free(b);
	return ok;
}

long immup_seen_when(const immup_seen *s)
{
	return s ? s->when : 0;
}

int immup_seen_missing(const immup_seen *s, int *trash)
{
	int n = 0;

	*trash = 0;
	for (int i = 0; s && i < s->n; i++) {
		if (s->v[i].word == IMMUP_S_TRASH) (*trash)++;
		if (s->v[i].word == IMMUP_S_GONE || s->v[i].word == IMMUP_S_TRASH) n++;
	}
	return n;
}

long immup_seen_path(const immup_seen *s, const immup_list *l, const char *path)
{
	const long p = l ? hset_at(&l->psha, hash(path)) : -1;
	long at, word = 0;

	if (!s || p < 0) return 0;
	if ((at = seen_at(s, l->psha.w[p])) >= 0) word = s->v[at].word;
	if (word == IMMUP_S_GONE || word == IMMUP_S_TRASH) return -1;
	return word > s->when ? word : s->when;
}

void immup_forget_gone(immup_list *l, const immup_seen *s)
{
	for (int i = 0; s && i < s->n; i++) {
		long at;

		if (s->v[i].word != IMMUP_S_GONE || (at = hset_at(&l->sha, sha_hash(s->v[i].sha))) < 0) continue;
		l->sha.w[at] = 0;
	}
	for (size_t i = 0; i < l->path.cap; i++) {
		long at;

		if (!l->path.v[i] || (at = hset_at(&l->psha, l->path.v[i])) < 0 || (at = hset_at(&l->sha, l->psha.w[at])) < 0) continue;
		if (!l->sha.w[at]) l->path.w[i] = 0;
	}
}

/* ---- the card's files ----------------------------------------------------- */

/* A recording's name is a screenshot's with another ending */
static bool name_takes(const char *name, char *game, size_t n, long *when)
{
	size_t l = strlen(name);
	char png[256];

	/* A clip is ZyperOS's alone: a server would keep its one picture as a
	 * photo, and may write it again without the play in it */
	if (shot_is_clip(name)) return false;
	if (l > 4 && l < sizeof png && !strcasecmp(name + l - 4, ".mp4")) {
		snprintf(png, sizeof png, "%.*s.png", (int)l - 4, name);
		name = png;
	}
	return shot_parse(name, game, n, when);
}

bool immup_takes(const char *path, char *game, size_t n, long *when)
{
	size_t d = strlen(SHOT_DIR), o = strlen(SHOT_OPENBOR_DIR);
	const char *s, *base;

	if (!strncmp(path, SHOT_OPENBOR_DIR, o) && path[o] == '/' && !strchr(path + o + 1, '/')) {
		if (when) *when = 0;
		return !card_hidden_name(path + o + 1) && shot_parse_openbor(path + o + 1, game, n, NULL);
	}
	if (strncmp(path, SHOT_DIR, d) || path[d] != '/') return false;
	s = path + d + 1;
	if (*s == '.' || !(base = strchr(s, '/')) || strchr(base + 1, '/') || card_hidden_name(base + 1)) return false;
	return name_takes(base + 1, game, n, when);
}

void immup_folder(const char *path, char *out, size_t n)
{
	const char *s = path + strlen(SHOT_DIR), *e;

	*out = '\0';
	if (strncmp(path, SHOT_DIR "/", strlen(SHOT_DIR) + 1) || !(e = strchr(s + 1, '/'))) return;
	snprintf(out, n, "%.*s", (int)(e - s - 1), s + 1);
}

typedef struct { immup_file *v; int n, cap; bool full; } files;

static void scan_dir(const char *card, const char *rel, bool openbor, immup_list *l, files *o)
{
	char dir[1536];
	struct dirent *e;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/%s", card, rel);
	if (!(d = opendir(dir))) return;
	while (!o->full && (e = readdir(d))) {
		char path[512], game[8];
		struct stat st;
		long when = 0, at;

		if (snprintf(path, sizeof path, "%s/%s", rel, e->d_name) >= (int)sizeof o->v->path) continue;
		if (!immup_takes(path, game, sizeof game, &when)) continue;
		/* A link is no file of this folder's, and one of no bytes was
		 * never written */
		if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISREG(st.st_mode) || !st.st_size) continue;
		if (l && (at = hset_at(&l->path, hash(path))) >= 0) {
			if (l->path.w[at] == mark((long)st.st_size, (long)st.st_mtime)) continue;
			l->path.w[at] = 0;
		}
		if (openbor) {
			struct tm tm;

			localtime_r(&st.st_mtime, &tm);
			when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
			if (when < 0) when = 0;
		}
		if (o->n == o->cap) {
			int cap = o->cap ? o->cap * 2 : 64;
			immup_file *g = realloc(o->v, (size_t)cap * sizeof *g);

			if (!g) { o->full = true; break; }
			o->v = g;
			o->cap = cap;
		}
		memset(&o->v[o->n], 0, sizeof *o->v);
		memcpy(o->v[o->n].path, path, strlen(path) + 1);   /* its length was held above */
		o->v[o->n].size = (long)st.st_size;
		o->v[o->n].mtime = (long)st.st_mtime;
		o->v[o->n++].when = when;
	}
	closedir(d);
}

static int oldest_first(const void *x, const void *y)
{
	const immup_file *a = x, *b = y;

	return a->when != b->when ? (a->when < b->when ? -1 : 1) : strcmp(a->path, b->path);
}

int immup_waiting(const char *card, immup_list *l, immup_file **out)
{
	files o = { 0 };
	char dir[1536], rel[512];
	struct dirent *e;
	DIR *d;

	*out = NULL;
	snprintf(dir, sizeof dir, "%s/%s", card, SHOT_DIR);
	if ((d = opendir(dir))) {
		while (!o.full && (e = readdir(d))) {
			if (e->d_name[0] == '.' || snprintf(rel, sizeof rel, "%s/%s", SHOT_DIR, e->d_name) >= (int)sizeof rel) continue;
			scan_dir(card, rel, false, l, &o);
		}
		closedir(d);
	}
	scan_dir(card, SHOT_OPENBOR_DIR, true, l, &o);
	if (o.full) { free(o.v); return -1; }
	if (o.n) qsort(o.v, (size_t)o.n, sizeof *o.v, oldest_first);
	*out = o.v;
	return o.n;
}

bool immup_sha(const char *path, char out[41], bool (*stop)(void *), void *ctx)
{
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	char *b = fd >= 0 ? malloc(65536) : NULL;
	uint8_t d[20];
	sha1_ctx c;
	ssize_t r = -1;

	if (b) {
		sha1_begin(&c);
		while ((r = read(fd, b, 65536)) > 0 && !(stop && stop(ctx))) sha1_add(&c, b, (size_t)r);
		if (r == 0) {
			sha1_end(&c, d);
			sha1_hex(d, out);
		}
	}
	free(b);
	if (fd >= 0) close(fd);
	return r == 0;
}
