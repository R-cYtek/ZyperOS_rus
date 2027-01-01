/* SPDX-License-Identifier: GPL-3.0-only */
/* The card's pictures read off the frame. See src/album_read.h. */
#include "album_read.h"

#include "album_share.h"
#include "hare.h"

#include "clock.h"
#include "db.h"
#include "home.h"
#include "library.h"
#include "panel.h"
#include "shotname.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct album_reader {
	SDL_Thread *t;
	SDL_sem *done;
	bool is_done;
	atomic_bool stop;
	/* What it needs of the app, copied: the shelves are the frame's */
	alb_sys *sys;
	char (*folder)[256];
	int nsys, openbor;
	bool clock_ok, sizes;
	long today;
	/* What it read */
	alb_item *it, *del;
	int n, ndel;
};

/* --album-day YYYY-MM-DD: the day the Album counts from in a shot, late in the
 * evening, so its headings do not follow the computer's own date */
int shot_album_day[3];

long album_now(void)
{
	if (shot_album_day[0])
		return shot_secs(shot_album_day[0], shot_album_day[1], shot_album_day[2], 22, 0, 0);

	time_t t = time(NULL);
	struct tm tm;
	long s;

	localtime_r(&t, &tm);
	s = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	return s < 0 ? 0 : s;
}

/* Every folder of each shelf (src/library.h, "The folders of one shelf"):
 * never a group's, never MP4's. False with no memory. */
static bool systems(app *a, album_reader *r)
{
	const int n = sys_kept(a);
	int all = 0;

	r->openbor = -1;
	r->nsys = 0;
	for (int si = 0; si < n; si++)
		for (int k = 0; lib_shelf_folder(a->sys.systems[si].home, a->sys.systems[si].folder, k, NULL); k++) all++;
	r->sys = calloc((size_t)(all > 0 ? all : 1), sizeof *r->sys);
	r->folder = calloc((size_t)(all > 0 ? all : 1), sizeof *r->folder);
	if (!r->sys || !r->folder) return false;
	for (int si = 0; si < n; si++) {
		const system_cfg *sc = &a->sys.systems[si];
		const char *f;

		if (a->view[si].owner || is_mp4(sc)) continue;
		if (!strcmp(sc->tag, "OPENBOR")) r->openbor = si;
		for (int k = 0; r->nsys < all && (f = lib_shelf_folder(sc->home, sc->folder, k, NULL)); k++) {
			snprintf(r->folder[r->nsys], sizeof r->folder[r->nsys], "%s", f);
			r->sys[r->nsys] = (alb_sys){ r->folder[r->nsys], si };
			r->nsys++;
		}
	}
	return true;
}

static void reader_free(album_reader *r)
{
	if (r->done) SDL_DestroySemaphore(r->done);
	free(r->sys);
	free(r->folder);
	free(r->it);
	free(r->del);
	free(r);
}

static int run(void *ctx)
{
	album_reader *r = ctx;

	alb_purge(P_CARD, r->today, r->clock_ok);
	r->n = alb_scan(P_CARD, r->sys, r->nsys, r->openbor, &r->stop, &r->it);
	if (!atomic_load(&r->stop)) r->ndel = alb_deleted(P_CARD, r->today, &r->del);
	if (r->sizes) alb_sizes(P_CARD, r->it, r->n, &r->stop);
	SDL_SemPost(r->done);
	return 0;
}

album_reader *album_read_start(app *a, bool sizes)
{
	album_reader *r = calloc(1, sizeof *r);

	if (!r) return NULL;
	atomic_init(&r->stop, false);
	r->today = album_now() / 86400;
	r->clock_ok = clock_is_set(time(NULL));
	r->sizes = sizes;
	if (!systems(a, r) || !(r->done = SDL_CreateSemaphore(0))) {
		reader_free(r);
		return NULL;
	}
	if (!(r->t = SDL_CreateThread(run, "zyperos-album", r))) run(r);
	return r;
}

bool album_read_done(album_reader *r, unsigned ms)
{
	if (!r->is_done) r->is_done = SDL_SemWaitTimeout(r->done, ms) == 0;
	return r->is_done;
}

bool album_read_take(album_reader *r, alb_item **it, int *n, alb_item **del, int *ndel)
{
	bool ok = r->n >= 0;

	if (r->t) SDL_WaitThread(r->t, NULL);
	*it = r->it;
	*n = ok ? r->n : 0;
	*del = r->del;
	*ndel = r->ndel > 0 ? r->ndel : 0;
	r->it = r->del = NULL;
	reader_free(r);
	return ok;
}

void album_read_drop(album_reader *r)
{
	atomic_store(&r->stop, true);
	if (r->t) SDL_WaitThread(r->t, NULL);
	reader_free(r);
}

void album_share_card(app *a, bool on)
{
	album_reader r;

	hare_set_album(NULL, NULL);
	album_share_end();
	if (!on) return;
	memset(&r, 0, sizeof r);
	if (systems(a, &r)) {
		album_share_begin(P_CARD, r.sys, r.nsys, r.openbor);
		hare_set_album(album_share_list, album_share_open);
	}
	free(r.sys);
	free(r.folder);
}

/* ---- the home's number ---------------------------------------------------- */

#define COUNT_KEY "album.count"      /* "<pictures> <deleted>", in the card's own database */
#define COUNT_FEW 256

/* The count that runs: `r` its copy of what it needs, and what it found */
static struct {
	bool asked;
	SDL_Thread *t;
	atomic_bool stop, done;
	album_reader r;
} g_count;

static void count_free(void)
{
	free(g_count.r.sys);
	free(g_count.r.folder);
	memset(&g_count.r, 0, sizeof g_count.r);
}

static int count_run(void *ctx)
{
	album_reader *r = ctx;

	SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
	r->n = alb_count_slow(P_CARD, r->sys, r->nsys, r->openbor, late_work_may, &g_count.stop);
	r->ndel = alb_deleted_count(P_CARD);
	atomic_store(&g_count.done, true);
	return 0;
}

void album_count_keep(int n, int deleted)
{
	char now[48], was[48];

	if (g_count.t) g_count.asked = true;      /* what that one says is older */
	if (n < 0) return;
	snprintf(now, sizeof now, "%d %d", n, deleted);
	db_get_str(db_lib(), COUNT_KEY, was, sizeof was, "");
	if (strcmp(now, was)) db_set_str(db_lib(), COUNT_KEY, now);
}

int album_count(app *a, int *deleted)
{
	char kept[48];
	album_reader r;
	bool all = false;
	int n = 0;

	g_count.asked = true;
	db_get_str(db_lib(), COUNT_KEY, kept, sizeof kept, "");
	if (sscanf(kept, "%d %d", &n, deleted) == 2 && n >= 0 && *deleted >= 0 && (n || *deleted)) return n;
	/* The first start with this card, or it had none: a small one is counted
	 * here, and of another only whether it has any */
	n = 0;
	memset(&r, 0, sizeof r);
	if (systems(a, &r)) n = alb_count_few(P_CARD, r.sys, r.nsys, r.openbor, COUNT_FEW, &all);
	free(r.sys);
	free(r.folder);
	*deleted = alb_deleted_count(P_CARD);
	return all || !n ? n : ALBUM_COUNT_LATER;
}

void album_count_ask(void)
{
	g_count.asked = true;
}

bool album_count_new(app *a, int *n, int *deleted)
{
	if (g_count.t && atomic_load(&g_count.done)) {
		SDL_WaitThread(g_count.t, NULL);
		g_count.t = NULL;
		*n = g_count.r.n;
		*deleted = g_count.r.ndel;
		count_free();
		/* Another picture since it began: that count says it all */
		if (*n >= 0 && !g_count.asked) return true;
	}
	if (g_count.t || !g_count.asked || !late_work_may()) return false;
	g_count.asked = false;
	atomic_store(&g_count.stop, false);
	atomic_store(&g_count.done, false);
	if (!systems(a, &g_count.r) || !(g_count.t = SDL_CreateThread(count_run, "zyperos-count", &g_count.r))) count_free();
	return false;
}

void album_count_stop(void)
{
	if (!g_count.t) return;
	atomic_store(&g_count.stop, true);
	SDL_WaitThread(g_count.t, NULL);
	g_count.t = NULL;
	count_free();
	g_count.asked = true;
}
