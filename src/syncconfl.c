/* SPDX-License-Identifier: GPL-3.0-only */
/* Two saves of one game, and its older saves (src/syncconfl.h) */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/vfs.h>
#endif

#include "atomic.h"
#include "resumesave.h"
#include "safemove.h"
#include "syncconfl.h"
#include "syncolder.h"

/* "Moss Knight.srm" into its base and its extension (".srm", or "") */
static void split(const char *file, char *base, size_t bn, const char **ext)
{
	const char *dot = strrchr(file, '.');

	if (!dot || dot == file) dot = file + strlen(file);
	snprintf(base, bn, "%.*s", (int)(dot - file), file);
	*ext = dot;
}

static int newest_first(const void *a, const void *b)
{
	const syncconfl_file *x = a, *y = b;

	if (x->mtime != y->mtime) return x->mtime > y->mtime ? -1 : 1;
	return strcmp(x->name, y->name);
}

static bool fill(const char *dir, const char *name, syncconfl_file *f)
{
	char path[1200];
	struct stat st;

	if (snprintf(path, sizeof path, "%s/%s", dir, name) >= (int)sizeof path || stat(path, &st) ||
	    !S_ISREG(st.st_mode))
		return false;
	memset(f, 0, sizeof *f);
	snprintf(f->name, sizeof f->name, "%s", name);
	f->mtime = st.st_mtime;
	f->size = (long long)st.st_size;
	return true;
}

int syncconfl_find(const char *dir, const char *file, syncconfl_file *out, int max)
{
	char base[SYNCCONFL_NAME], head[SYNCCONFL_NAME + 32];
	const char *ext;
	DIR *d;
	struct dirent *e;
	int n = 0, err;

	split(file, base, sizeof base, &ext);
	snprintf(head, sizeof head, "%s.sync-conflict-", base);
	if (!(d = opendir(dir))) return errno == ENOENT || errno == ENOTDIR ? 0 : -1;
	while (n < max && (errno = 0, e = readdir(d))) {
		size_t hl = strlen(head), el = strlen(ext), l = strlen(e->d_name);
		const char *tag;

		/* <base>.sync-conflict-<date>-<time>-<device><ext>, the base in the
		 * case Sync shares it in, which may not be this handheld's spelling
		 * of the game (src/synccase.h) */
		if (l <= hl + el || strncasecmp(e->d_name, head, hl) || strcasecmp(e->d_name + l - el, ext)) continue;
		if (!fill(dir, e->d_name, &out[n])) continue;
		tag = e->d_name + hl;
		/* 20261211-143012-BRK0C11: the seven after the second dash */
		if (l - el - hl >= 23 && tag[8] == '-' && tag[15] == '-')
			snprintf(out[n].by, sizeof out[n].by, "%.7s", tag + 16);
		n++;
	}
	err = n < max ? errno : 0;
	closedir(d);
	if (err) return -1 - n;
	qsort(out, (size_t)n, sizeof *out, newest_first);
	return n;
}

bool syncconfl_pair(const char *dir, const char *file, syncconfl_file out[2])
{
	syncconfl_file c[SYNCCONFL_MAX];
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX);

	if (n <= 0 || !fill(dir, file, &out[0])) return false;
	out[1] = c[0];
	if (out[1].mtime > out[0].mtime) {
		syncconfl_file t = out[0];

		out[0] = out[1];
		out[1] = t;
	}
	return true;
}

void syncconfl_version_name(const char *file, time_t t, char *out, size_t n) { syncolder_name(file, t, out, n); }

/* The name `file` has in `dir` on the card (its case may not be the
 * caller's: src/synccase.h), else `fallback` */
static void card_name(const char *dir, const char *file, const char *fallback, char *out, size_t n)
{
	char p[1200], real[1200];
	const char *slash;

	snprintf(out, n, "%s", fallback);
	if (snprintf(p, sizeof p, "%s/%s", dir, file) >= (int)sizeof p || !atomic_card_path(p, real, sizeof real)) {
		struct stat st;

		if (!stat(p, &st)) snprintf(out, n, "%s", file);
		return;
	}
	slash = strrchr(real, '/');
	snprintf(out, n, "%s", slash ? slash + 1 : real);
}

/* A conflict copy's name less its mark: the name as Sync shares it */
static void shared_name(const char *copy, char *out, size_t n)
{
	const char *m = strstr(copy, ".sync-conflict-");
	size_t l;

	snprintf(out, n, "%s", copy);
	/* the mark alone, where the name has no ending (a PSP save's files) */
	if (!m || (l = strlen(m)) < 15 + 16 + 7) return;
	snprintf(out, n, "%.*s%s", (int)(m - copy), copy, m + 15 + 16 + 7);
}

static bool same_file(const syncconfl_file *a, const syncconfl_file *b)
{
	return a->size == b->size && a->mtime == b->mtime;
}

bool syncconfl_resolve_into(const char *dir, const char *vdir, const char *file, const char *keep)
{
	syncconfl_file c[SYNCCONFL_MAX], cur, k;
	syncolder_was was = { .fd = -1 }, pick = { .fd = -1 }, made = { .fd = -1 }, is = { .fd = -1 };
	int n, i;
	bool ok, have, unread = false;
	char name[SYNCCONFL_NAME], shared[SYNCCONFL_NAME];

	/* A copy that is the file already, its bytes and its time, goes first */
	if (keep && strcmp(keep, file) && fill(dir, file, &cur) && fill(dir, keep, &k) && same_file(&cur, &k) &&
	    syncolder_same(dir, file, keep))
		keep = file;
	if (!syncconfl_end_in(dir, vdir, file)) return false;
	/* One that can't be read is no answer: nothing is changed */
	if (keep && !syncolder_reads(dir, keep)) return false;
	have = fill(dir, file, &cur);
	if ((n = syncconfl_find(dir, file, c, SYNCCONFL_MAX)) < 0) return false;
	shared_name(keep ? keep : file, shared, sizeof shared);
	card_name(dir, file, shared, name, sizeof name);
	if (!keep) {
		/* Nothing kept: the file and every copy of it into the older copies.
		 * Its name must be free, so one that can't be read is kept beside it */
		ok = !have || syncolder_aside(dir, file, vdir, file) ||
		     (!syncolder_reads(dir, file) && syncolder_look(dir, file, &was) && syncolder_spare(dir, file, &was));
	} else if (!strcmp(keep, file)) {
		ok = syncolder_look(dir, name, &is);
	} else {
		/* A conflict copy kept. The save as it was is copied first, then the
		 * copy's bytes take its name, as the card has it (else as Sync shares
		 * it: never renamed to another case), and the copy goes last: while it
		 * is there the pick can be made again, from whole files. A save that
		 * comes while they are copied is not replaced. */
		ok = syncolder_look(dir, keep, &pick) && pick.fd >= 0 && syncolder_look(dir, name, &was) &&
		     /* No copy of the same bytes. With no `file` there can be a save
		      * under `name`, on a disk that tells case apart */
		     (was.fd < 0 || syncolder_same(dir, name, keep) || syncolder_copy(dir, name, vdir, have ? file : name, &made) ||
		      (unread = !syncolder_reads(dir, name))) &&
		     syncolder_over(dir, keep, dir, name, false, vdir, &was, &made, unread, &is) &&
		     syncolder_gone(dir, keep, vdir, &pick, &is);
		if (!ok) n = 0;
	}
	/* A copy that can't be read stays under its name, and is in no other
	 * one's way (syncconfl_unread) */
	for (i = 0; i < n; i++)
		if ((!keep || strcmp(c[i].name, keep)) && !syncolder_aside(dir, c[i].name, vdir, file)) ok &= !syncolder_reads(dir, c[i].name);
	/* The one picked has the name now: a save that came while the others were
	 * copied is not the answer that was given */
	ok = ok && syncolder_still(dir, name, &is);
	syncolder_seen(&is);
	syncolder_seen(&made);
	syncolder_seen(&was);
	syncolder_seen(&pick);
	return ok;
}

long long syncconfl_bytes(const char *dir, const char *file)
{
	syncconfl_file c[SYNCCONFL_MAX], cur;
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX), i;
	long long all = fill(dir, file, &cur) ? cur.size : 0;

	for (i = 0; i < n; i++) all += c[i].size;
	return all;
}

bool syncconfl_to_end(const char *dir, const char *file)
{
	syncconfl_file c[SYNCCONFL_MAX], cur;
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX), i;

	if (!n || !fill(dir, file, &cur)) return false;
	for (i = 0; i < n; i++)
		if (same_file(&cur, &c[i])) return true;
	return false;
}

/* `name` written once more, on data of its own, where another name may have the
 * one it is on (src/syncolder.h). With no room it stays as it is, and what
 * replaces it later asks */
static void own_data(const char *dir, const char *vdir, const char *name, bool now)
{
	syncolder_was was, put = { .fd = -1 };

	if (syncolder_look(dir, name, &was) && was.fd >= 0 && !syncolder_over(dir, name, dir, name, now, vdir, &was, NULL, false, &put))
		fprintf(stderr, "sync: %s stays on the data it has\n", name);
	syncolder_seen(&put);
	syncolder_seen(&was);
}

bool syncconfl_end_in(const char *dir, const char *vdir, const char *file)
{
	syncconfl_file c[SYNCCONFL_MAX], cur;
	syncolder_was was;
	char name[SYNCCONFL_NAME];
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX), i;
	bool ok = true, ended = false;

	for (i = 0; i < n; i++) {
		if (!fill(dir, file, &cur) || !same_file(&cur, &c[i]) || !syncolder_same(dir, file, c[i].name)) continue;
		/* A pick of ours that was not ended, or a rename of Syncthing's
		 * that was not: that one leaves two names on one data, the two look
		 * the same, and neither is given back */
		ended |= cur.size > 0;
		ok &= syncolder_look(dir, c[i].name, &was) && syncolder_gone(dir, c[i].name, vdir, &was, NULL);
		syncolder_seen(&was);
	}
	card_name(dir, file, file, name, sizeof name);
	if (ended) own_data(dir, vdir, name, false);
	return ok;
}

bool syncconfl_end(const char *dir, const char *file)
{
	char vdir[1200];

	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	return syncconfl_end_in(dir, vdir, file);
}

bool syncconfl_resolve(const char *dir, const char *file, const char *keep)
{
	char vdir[1200];

	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	return syncconfl_resolve_into(dir, vdir, file, keep ? keep : file);
}

bool syncconfl_set_aside(const char *dir, const char *vdir, const char *file)
{
	syncolder_was was, made = { .fd = -1 };
	bool ok = syncolder_look(dir, file, &was) && was.fd >= 0;

	/* With no room for a copy the file itself: the game's end writes over it */
	if (ok)
		ok = syncolder_copy(dir, file, vdir, file, &made) ? syncolder_gone(dir, file, vdir, &was, &made)
		                                                  : syncolder_move(dir, file, vdir, file, &was);
	syncolder_seen(&made);
	syncolder_seen(&was);
	return ok;
}

/* ---- who played a version ------------------------------------------------ */

/* Seven base32 characters, as a device's short ID is */
static bool short_ok(const char *s, size_t n)
{
	size_t i;

	if (n != 7) return false;
	for (i = 0; i < 7; i++)
		if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '2' && s[i] <= '7'))) return false;
	return true;
}

int syncconfl_sessions(const char *lists_dir, const char *skip, const char *tag, const char *file,
                       syncconfl_session *out, int max)
{
	char want[700], path[1200], line[2048];
	DIR *d;
	struct dirent *e;
	int n = 0;

	if (!lists_dir || !tag || !file || !(d = opendir(lists_dir))) return 0;
	/* "sess<TAB><start>.<clock>.<tag><TAB><file><TAB><seconds><TAB>..." */
	snprintf(want, sizeof want, ".%s\t%s\t", tag, file);
	while ((e = readdir(d)) && n < max) {
		size_t l = strlen(e->d_name);
		FILE *f;

		if (l != 11 || strcmp(e->d_name + 7, ".txt") || !short_ok(e->d_name, 7)) continue;
		if (skip && !strncmp(e->d_name, skip, 7)) continue;
		if (snprintf(path, sizeof path, "%s/%s", lists_dir, e->d_name) >= (int)sizeof path ||
		    !(f = fopen(path, "r")))
			continue;
		while (n < max && fgets(line, sizeof line, f)) {
			char *p, *end;
			long long start;

			if (strncmp(line, "sess\t", 5) || !(p = strstr(line + 5, want))) continue;
			start = strtoll(line + 5, &end, 10);
			if (end == line + 5 || *end != '.') continue;
			memset(&out[n], 0, sizeof out[n]);
			snprintf(out[n].by, sizeof out[n].by, "%.7s", e->d_name);
			out[n].start = start;
			out[n].seconds = strtol(p + strlen(want), NULL, 10);
			n++;
		}
		fclose(f);
	}
	closedir(d);
	return n;
}

bool syncconfl_played_at(const syncconfl_session *s, int n, time_t t, char by[8])
{
	int i;

	by[0] = '\0';
	for (i = 0; i < n; i++) {
		if ((long long)t < s[i].start - SYNCCONFL_WINDOW_S ||
		    (long long)t > s[i].start + s[i].seconds + SYNCCONFL_WINDOW_S)
			continue;
		/* Two handhelds playing it at that moment: not known which */
		if (by[0] && strcmp(by, s[i].by)) {
			by[0] = '\0';
			return false;
		}
		snprintf(by, 8, "%s", s[i].by);
	}
	return by[0] != '\0';
}

/* ---- a game's versions --------------------------------------------------- */

/* `file` in `dir` as it is and its conflict copies: the file first */
static int with_copies(const char *dir, const char *file, syncconfl_file *out, int max, int *copies)
{
	int n = 0;

	*copies = 0;
	if (!dir || !file || !*file) return 0;
	if (fill(dir, file, &out[0])) n = 1;
	*copies = syncconfl_find(dir, file, out + n, max - n);
	return *copies < 0 ? -1 : n + *copies;
}

/* A conflict copy by its name, length and time: another one has another number */
static unsigned long long number(const char *dir, const syncconfl_file *f)
{
	unsigned long long h = 14695981039346656037ull;
	char t[SYNCCONFL_NAME + 1300];
	const char *p;

	snprintf(t, sizeof t, "%s/%s\n%lld\n%lld\n", dir, f->name, f->size, (long long)f->mtime);
	for (p = t; *p; p++) h = (h ^ (unsigned char)*p) * 1099511628211ull;
	return h;
}

void syncconfl_unread(const char *dir, const char *file, syncconfl_known known, void *ctx)
{
	syncconfl_file c[SYNCCONFL_MAX];
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX);

	while (n-- > 0)
		if (!syncolder_reads(dir, c[n].name)) known(ctx, number(dir, &c[n]), true);
}

bool syncconfl_any_reads(const char *dir, const char *file)
{
	syncconfl_file c[SYNCCONFL_MAX], cur;
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX);
	const bool own = fill(dir, file, &cur);

	if (n < 0 || (!n && !own) || (own && syncolder_reads(dir, file))) return true;
	while (n-- > 0)
		if (syncolder_reads(dir, c[n].name)) return true;
	return false;
}

/* The `copies` at the end of `f`'s `n`, less those known not to be read */
static void less_unread(const syncconfl_game *g, const char *dir, syncconfl_file *f, int *n, int *copies)
{
	const int from = *n - *copies;
	int i, k = from;

	if (!g->known || *copies <= 0) return;
	for (i = from; i < *n; i++)
		if (!g->known(g->ctx, number(dir, &f[i]), false)) f[k++] = f[i];
	*n = k;
	*copies = k - from;
}

static syncconfl_mark mark_of(const syncconfl_file *f) { return (syncconfl_mark){ f->size, f->mtime }; }

static bool on_fat(const char *path)
{
#ifdef __linux__
	struct statfs fs;

	return !statfs(path, &fs) && (unsigned long)fs.f_type == 0x4d44;   /* MSDOS_SUPER_MAGIC */
#else
	(void)path;
	return false;
#endif
}

bool syncconfl_is(const char *dir, const char *file, const syncconfl_mark *as)
{
	char path[1200];
	struct stat st;

	if (snprintf(path, sizeof path, "%s/%s", dir, file) >= (int)sizeof path) return false;
	if (stat(path, &st)) return as->size < 0 && (errno == ENOENT || errno == ENOTDIR);
	if (!S_ISREG(st.st_mode) || (long long)st.st_size != as->size) return false;
	if (st.st_mtime == as->mtime) return true;
	/* FAT keeps a time in steps of two seconds. The Brick's kernel (4.9,
	 * setattr_copy in fs/attr.c) shows the odd second a file was given while
	 * it holds the file in memory, and the even one below it, as it is on the
	 * card, once it reads it from there again. Only that way, and nothing
	 * else says it is the same file: its number is a new one then too
	 * (iunique in fs/fat/inode.c) */
	return as->mtime % 2 && st.st_mtime == as->mtime - 1 && on_fat(path);
}

static int version_order(const void *a, const void *b)
{
	const syncconfl_version *x = a, *y = b;

	if (x->resumes != y->resumes) return x->resumes ? -1 : 1;
	if (x->when != y->when) return x->when > y->when ? -1 : 1;
	return 0;
}

/* The same bytes in two files of `dir`, read only as far as they are: two
 * auto states have one length, and are 17 MB. Two that are the same are read
 * whole, once (syncconfl_game's `known`). False when one can't be read */
static bool same_bytes(const syncconfl_game *g, const char *dir, const char *a, const char *b)
{
	unsigned long long x, y, pair;
	syncconfl_file fa, fb;
	char pa[1600], pb[1600], ba[8192], bb[sizeof ba];
	FILE *in = NULL, *with = NULL;
	bool same = false;
	size_t n;

	if (!strcmp(a, b)) return true;
	if (!*a || !*b || !fill(dir, a, &fa) || !fill(dir, b, &fb) || fa.size != fb.size) return false;
	x = number(dir, &fa);
	y = number(dir, &fb);
	pair = (x < y ? x : y) * 1099511628211ull ^ (x < y ? y : x);
	if (g->known && g->known(g->ctx, pair, false)) return true;
	if (snprintf(pa, sizeof pa, "%s/%s", dir, a) >= (int)sizeof pa || snprintf(pb, sizeof pb, "%s/%s", dir, b) >= (int)sizeof pb)
		return false;
	if ((in = fopen(pa, "rb")) && (with = fopen(pb, "rb"))) {
		do {
			n = fread(ba, 1, sizeof ba, in);
			same = fread(bb, 1, sizeof bb, with) == n && !memcmp(ba, bb, n);
		} while (same && n == sizeof ba);
		same = same && !ferror(in) && !ferror(with);
	}
	if (in) fclose(in);
	if (with) fclose(with);
	if (same && g->known) g->known(g->ctx, pair, true);
	return same;
}

/* What a start from a version has: its save, or the one the game has ("" none),
 * and its auto state where the start goes on from it ("" none) */
static const char *save_of(const syncconfl_game *g, const syncconfl_version *v)
{
	return v->save[0] ? v->save : v->save_is.size >= 0 ? g->sfile : "";
}

static const char *state_of(const syncconfl_version *v) { return v->resumes ? v->state : ""; }

/* Whether a start from `v` has what one from `w` has not: another save, or a
 * state to go on from. The same save with no state is only less */
static bool offers(const syncconfl_game *g, const syncconfl_version *v, const syncconfl_version *w)
{
	return !same_bytes(g, g->sdir, save_of(g, v), save_of(g, w)) ||
	       (*state_of(v) && !same_bytes(g, g->tdir, state_of(v), state_of(w)));
}

/* The version of the files the game has now, which is what it would start
 * from: by their names. NULL: none of the versions is */
static const syncconfl_version *in_use(const syncconfl_game *g, const syncconfl_version *all, int n)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(save_of(g, &all[i]), g->sfile) && (!all[i].state[0] || !strcmp(all[i].state, g->tfile))) return &all[i];
	return NULL;
}

int syncconfl_game_versions(const syncconfl_game *g, const syncconfl_session *s, int ns,
                            syncconfl_version *out, int max)
{
	syncconfl_file *sv, *tv, *bv;
	syncconfl_version *all = NULL;
	bool *used = NULL;
	char sp[1200], tp[1200], none[1300];
	syncconfl_mark live = { -1, 0 };
	int nsv, ntv = 0, nbv = 0, cs, ct = 0, cb, nall = 0, n = 0, i, k;

	if (!g || max <= 0) return 0;
	if (!(sv = calloc(4 * (SYNCCONFL_MAX + 1), sizeof *sv))) return 0;
	tv = sv + SYNCCONFL_MAX + 1;
	bv = tv + SYNCCONFL_MAX + 1;
	nsv = with_copies(g->sdir, g->sfile, sv, SYNCCONFL_MAX + 1, &cs);
	if (g->tfile) {
		ntv = with_copies(g->tdir, g->tfile, tv, SYNCCONFL_MAX + 1, &ct);
		nbv = with_copies(g->tdir, g->bfile, bv, SYNCCONFL_MAX + 1, &cb);
		if (nbv < 0) nbv = 0;
		/* The .bmp ones after them: of two as near a state, the .png is its picture */
		if ((k = with_copies(g->tdir, g->bold, bv + nbv, SYNCCONFL_MAX + 1, &cb)) > 0) nbv += k;
	}
	/* Not a copy that could not be read when another one was picked */
	less_unread(g, g->sdir, sv, &nsv, &cs);
	less_unread(g, g->tdir, tv, &ntv, &ct);
	/* A folder that can't be read whole: a question only where a copy was seen */
	if (nsv < 0 || ntv < 0) {
		n = cs > 0 || ct > 0 || cs < -1 || ct < -1 ? -1 : 0;
		fprintf(stderr, "sync: the folder of %s can't be read%s\n", nsv < 0 ? g->sfile : g->tfile,
		        n ? ", and it has a conflict copy" : ": no question known, the game starts as always");
	}
	if (n < 0 || nsv < 0 || ntv < 0 || (!cs && !ct)) {
		free(sv);
		return n;
	}
	if (!(all = calloc((size_t)(nsv + ntv), sizeof *all)) || !(used = calloc((size_t)nsv + 1, sizeof *used))) {
		free(all);
		free(sv);
		return -1;
	}
	/* The save the game has now: the file itself comes first */
	if (nsv > cs) live = mark_of(&sv[0]);
	/* A path that is no file: a state's mark that says it had no save */
	snprintf(none, sizeof none, "%s/.zyperos-no-such-save", g->sdir);
	/* Each state, with the save it was made with and its picture */
	for (i = 0; i < ntv; i++) {
		syncconfl_version *v = &all[nall];
		long best = SYNCCONFL_WINDOW_S + 1;

		/* The same file as one before it (two copies of one version) */
		for (k = 0; k < i && !same_file(&tv[k], &tv[i]); k++) { }
		if (k < i) continue;
		snprintf(tp, sizeof tp, "%s/%s", g->tdir, tv[i].name);
		snprintf(v->state, sizeof v->state, "%s", tv[i].name);
		v->when = tv[i].mtime;
		v->state_is = mark_of(&tv[i]);
		v->save_is = live;
		for (k = 0; k < nsv && !v->save[0]; k++) {
			snprintf(sp, sizeof sp, "%s/%s", g->sdir, sv[k].name);
			if (rsv_made_with(tp, sp)) {
				snprintf(v->save, sizeof v->save, "%s", sv[k].name);
				v->save_is = mark_of(&sv[k]);
				used[k] = true;
			}
		}
		/* No save of its own here: it goes on only when it had none, or it
		 * is from before the mark (it goes on with whatever save is here) */
		v->resumes = v->save[0] || rsv_made_with(tp, none) ||
		             (!rsv_save_changed(tp, none) && !rsv_made_with(tp, none));
		for (k = 0; k < nbv; k++) {
			long d = labs((long)(bv[k].mtime - tv[i].mtime));

			if (d < best) {
				best = d;
				snprintf(v->bmp, sizeof v->bmp, "%s", bv[k].name);
			}
		}
		syncconfl_played_at(s, ns, v->when, v->by);
		nall++;
	}
	/* Each save no state was made with, alone */
	for (i = 0; i < nsv; i++) {
		syncconfl_version *v = &all[nall];

		if (used[i]) continue;
		for (k = 0; k < i && !same_file(&sv[k], &sv[i]); k++) { }
		if (k < i) continue;
		snprintf(v->save, sizeof v->save, "%s", sv[i].name);
		v->when = sv[i].mtime;
		v->save_is = mark_of(&sv[i]);
		v->state_is.size = -1;
		syncconfl_played_at(s, ns, v->when, v->by);
		nall++;
	}
	qsort(all, (size_t)nall, sizeof *all, version_order);
	/* Each handheld's first (its newest, the one that goes on before one
	 * that starts from a save); one not known counts alone */
	for (i = 0; i < nall && n < max; i++) {
		for (k = 0; k < n && !(all[i].by[0] && !strcmp(out[k].by, all[i].by)); k++) { }
		if (k < n) continue;
		out[n++] = all[i];
	}
	/* No save under the game's own name, only copies: one of them is among
	 * those shown, also when one handheld has both the state and the save */
	if (n && max > 1 && nsv > 0 && nsv == cs) {
		for (k = 0; k < n && !out[k].save[0]; k++) { }
		for (i = 0; k == n && i < nall; i++)
			if (all[i].save[0]) {
				out[n < max ? n++ : n - 1] = all[i];
				break;
			}
	}
	if (n && nall > 1 && max > 1) {
		const syncconfl_version *use = in_use(g, all, nall);

		/* All by one handheld: the one in use and the first that has what it
		 * has not, as the start would say nothing of that one and no screen
		 * does. With none in use, the first two that differ */
		if (n == 1)
			for (i = 0; n == 1 && i < nall; i++)
				for (k = i + 1; n == 1 && k < nall; k++) {
					if (use && use != &all[i] && use != &all[k]) continue;
					if (use ? !offers(g, use == &all[i] ? &all[k] : &all[i], use)
					        : !offers(g, &all[i], &all[k]) && !offers(g, &all[k], &all[i])) continue;
					out[0] = all[i];
					out[1] = all[k];
					n = 2;
				}
		/* By more: the one in use is one of the two shown all the same, in
		 * the place of its own handheld's other one, else of the last */
		else if (n == 2 && use && offers(g, &out[0], use) && offers(g, &out[1], use)) {
			out[use->by[0] && !strcmp(use->by, out[0].by) ? 0 : 1] = *use;
			qsort(out, 2, sizeof *out, version_order);
		}
	}
	free(used);
	free(all);
	free(sv);
	return n;
}

int syncconfl_versions(const char *dir, const char *file, syncconfl_file *out, int max)
{
	char vdir[1200];
	char part[SYNCCONFL_NAME];
	DIR *d;
	struct dirent *e;
	int n = 0;

	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	/* One that was not made to its end is none */
	syncolder_end(vdir, part, sizeof part);
	if (!(d = opendir(vdir))) return 0;
	while ((e = readdir(d)) && n < max)
		if (syncolder_of(file, e->d_name) && strcasecmp(e->d_name, part) && fill(vdir, e->d_name, &out[n])) n++;
	closedir(d);
	qsort(out, (size_t)n, sizeof *out, newest_first);
	return n;
}

#define PUT_BACK_MAX 5    /* saves that come while one is put back, before it is given up */

bool syncconfl_put_back(const char *dir, const char *file, const char *version)
{
	char vdir[1200], from[1800], rel[SYNCCONFL_NAME + 16], name[SYNCCONFL_NAME];
	syncconfl_file cur, old;
	syncolder_was was, is, made, put = { .fd = -1 };
	struct stat st;
	bool ok = false, again = true;
	int k;

	if (snprintf(vdir, sizeof vdir, "%s/.stversions", dir) >= (int)sizeof vdir ||
	    snprintf(from, sizeof from, "%s/%s", vdir, version) >= (int)sizeof from || stat(from, &st))
		return false;
	/* Back under the name the save has on the card */
	card_name(dir, file, file, name, sizeof name);
	if (!syncolder_look(vdir, version, &is) || is.fd < 0) return false;
	/* The save now already, its bytes and its time */
	snprintf(rel, sizeof rel, ".stversions/%s", version);
	if (fill(dir, file, &cur) && fill(vdir, version, &old) && same_file(&cur, &old) && syncolder_same(dir, file, rel)) {
		ok = syncolder_gone(vdir, version, dir, &is, NULL);
		syncolder_seen(&is);
		if (ok && cur.size) own_data(dir, vdir, name, true);
		return ok;
	}
	/* The save now is copied into the older copies first. The one put back
	 * has the time it is, which says so, and Syncthing sends it on as this
	 * handheld's newest change. It leaves the older copies last: still
	 * there, the card has it twice, and the game has it all the same. A save
	 * that comes meanwhile is copied too, and it starts once more */
	for (k = 0; k < PUT_BACK_MAX && !ok && again; k++) {
		made.fd = -1;
		ok = syncolder_look(dir, name, &was) && (was.fd < 0 || syncolder_copy(dir, name, vdir, file, &made)) &&
		     syncolder_over(vdir, version, dir, name, true, vdir, &was, &made, false, &put);
		again = !ok && !syncolder_still(dir, name, &was);
		syncolder_seen(&made);
		syncolder_seen(&was);
		if (!ok) syncolder_seen(&put);
	}
	if (ok) (void)syncolder_gone(vdir, version, dir, &is, &put);
	ok = ok && syncolder_still(dir, name, &put);
	syncolder_seen(&put);
	syncolder_seen(&is);
	return ok;
}
