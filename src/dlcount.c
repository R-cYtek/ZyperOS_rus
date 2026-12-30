/* SPDX-License-Identifier: GPL-3.0-only */
/* What MENU > Downloads counts: src/dlcount.h */
#include "dlcount.h"

#include "card2.h"
#include "card2_shelf.h"
#include "cheatsdl.h"
#include "db.h"
#include "home.h"
#include "platform.h"
#include "radl.h"
#include "rafetch.h"
#include "scraper_screen.h"
#include "ss.h"
#include "i18n.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>

/* A cover and a snap until the card's own say (the Scraper's guesses) */
#define DL_MB_COVER 0.25
#define DL_MB_VIDEO 2.5

static dl_counts g_lib, g_one, g_work, g_scope;
static const dl_counts *g_fx;
static bool g_lib_ok, g_one_ok, g_working, g_stale, g_no_memory;
static int g_next;
static unsigned g_gen;
static long long g_now;
static unsigned long long g_cov_bytes, g_vid_bytes;
static int g_cov_n, g_vid_n;
static unsigned g_t0;
/* The second card as the count began: its games are counted while its
 * card is in and its games used (card2_shelf_dl), as a run begun now would
 * be given them */
static dl_card2 g_c2;

/* One directory read at a time. A read can itself take longer than a
 * frame. Give it copies of the paths and configuration, never a shelf,
 * a database handle or the page. On cancellation the reader frees its
 * own result; a new count can start without waiting on the card. */
enum { IDLE, READING, READY, DROPPED };
static atomic_int g_state;
static pthread_t g_reader;
static bool g_reads;          /* g_reader is to be joined */
static struct {
	system_cfg sc;
	dl_card2 c2;
	int card, folder, sib;
	bool media, cheats;
	char name[LIB_NAME];
	scraper_part part;
	char **checked;
	int nn;
	radl_sys sets[2];
} g_read;

/* The page owns the cursor. No pointers into a shelf survive a frame. */
static struct {
	int at, card, folder, cheat_at;
	bool has[2], started, card2;
	scraper_sys_count art;
	cheats_count cheats;
	radl_sys sets[2];
} g_sys;

static void release_list(void)
{
	scraper_part_free(&g_read.part);
	for (int i = 0; i < g_read.nn; i++) free(g_read.checked[i]);
	free(g_read.checked);
	atomic_store(&g_state, IDLE);
}

/* The count that asked still wants it */
static bool wanted(void) { return atomic_load(&g_state) == READING; }

static void *read_list(void *unused)
{
	const system_cfg *sc = &g_read.sc;
	dl_apart apart;
	int state = READING;

	(void)unused;
	if (!g_read.card && !g_read.folder) {
		radl_plan_one(sc, P_ROMS, &g_read.sets[0]);
		if (wanted()) radl_plan_card2(sc, &g_read.c2, &g_read.sets[1]);
	}
	if (g_read.cheats && wanted())
		g_read.checked = cheats_checked_names(g_read.name, &g_read.nn);
	if (g_read.media && wanted() &&
	    dl_apart_of(&apart, sc, g_read.card ? &g_read.c2 : NULL, g_read.folder))
		scraper_part_list(&g_read.part, g_read.card ? g_read.c2.root : P_ROMS, g_read.name, sc->exts, &apart, wanted);
	else g_read.media = false;
	/* The release of READY publishes all the lists. A concurrent
	 * cancellation instead gives this thread the cleanup. */
	if (!atomic_compare_exchange_strong(&g_state, &state, READY)) release_list();
	return NULL;
}

static void reader_join(void)
{
	if (g_reads) pthread_join(g_reader, NULL);
	g_reads = false;
}

/* What stops the count's use of the second card before Eject or Flash Drive
 * takes it (card2_on_let_go): the reader's end waited for, as the listing's
 * in card2_shelf.c. A dropped one reads no folder after the one it is in. */
static void let_go(void)
{
	dl_count_cancel();
	reader_join();
}

void dl_count_cancel(void)
{
	int state = READING;

	if (!atomic_compare_exchange_strong(&g_state, &state, DROPPED) && state == READY) release_list();
	memset(&g_sys, 0, sizeof g_sys);
	g_no_memory = false;
	g_working = false;
}

void dl_count_again(app *a, const char *only)
{
	struct statvfs vfs;

	dl_count_cancel();
	memset(&g_work, 0, sizeof g_work);
	snprintf(g_work.only, sizeof g_work.only, "%s", only ? only : "");
	g_work.ss_in = ss_signed_in();
	g_work.ra_in = ra_signed_in();
	g_work.free = statvfs(P_ROMS, &vfs) == 0 ? (unsigned long long)vfs.f_bavail * vfs.f_frsize : 0;
	g_cov_bytes = g_vid_bytes = 0;
	g_cov_n = g_vid_n = 0;
	g_now = (long long)time(NULL);
	g_next = 0;
	g_t0 = plat_now_ms();
	card2_shelf_dl(&g_c2);
	if (g_c2.n) card2_on_let_go(let_go);
	/* A card with no system (no games yet) is counted too, at once: its
	 * count is one of nothing. It was never counted, so the page said
	 * Counting until it closed (my R36S, 1.1.1-rc.1, an empty card) */
	g_working = true;
	scraper_count_begin();
	if (!a || a->sys.count <= 0) dl_count_step(a, 0);
}

static void finish_system(const system_cfg *sc)
{
	scraper_sys_count c = g_sys.art;
	dl_sys *s;
	int w;

	if (!c.games) return;
	s = &g_work.s[g_work.n++];
	memset(s, 0, sizeof *s);
	snprintf(s->folder, sizeof s->folder, "%s", sc->folder);
	snprintf(s->tag, sizeof s->tag, "%s", sc->tag);
	snprintf(s->name, sizeof s->name, "%s", sc->name);
	snprintf(s->key, sizeof s->key, "%s", home_art_key(sc->tag));
	s->games = c.games;
	s->cov_miss = c.miss;
	s->cov_look = c.look;
	for (w = 0; w < SNAPS_FOR_COUNT; w++) {
		s->vid_need[w] = c.vneed[w];
		s->vid_both[w] = c.both[w];
	}
	s->vid_have = c.nvideos;
	s->vid_bytes = c.vroom;
	s->names_todo = c.names;
	s->names_have = c.named;
	s->names_ok = c.ss_named;
	g_cov_bytes += c.cover_bytes;
	g_cov_n += c.ncovers;
	g_vid_bytes += c.vroom;
	g_vid_n += c.nvideos;
	s->cht_sys = g_sys.cheats.mapped;
	s->cht_have = g_sys.cheats.have;
	s->cht_none = g_sys.cheats.none;
	s->cht_todo = g_sys.cheats.todo;
	for (int card = 0; card < 2; card++) {
		const radl_sys *r = &g_sys.sets[card];

		s->ach_games += r->games;
		s->ach_ready += r->ready;
		s->ach_todo += r->todo;
		s->ach_none += r->none;
	}
	s->ach_sys = s->ach_games > 0;
}

/* True to take another unit in this frame; false to return to input. */
static bool count_next(app *a, int i)
{
	const system_cfg *sc = &a->sys.systems[i];
	const game_list *gl;
	int state;

	if ((g_work.only[0] && strcmp(sc->folder, g_work.only)) || g_work.n >= CFG_MAX_SYSTEMS ||
	    !sc->folder[0] || a->view[i].owner || is_mp4(sc)) goto done;
	gl = sys_games(&a->view[i]);
	if (!g_sys.started) {
		if (!g_sys.at) g_sys.card2 = dl_card2_folder(&g_c2, sc->tag, 0) != NULL;
		if (g_sys.at < gl->count && (!g_sys.has[0] || (g_sys.card2 && !g_sys.has[1]))) {
			const game_entry *g = &gl->items[g_sys.at++];

			if (scraper_takes(a, i, g, 0)) g_sys.has[0] = true;
			if (g_sys.card2 && scraper_takes(a, i, g, 1)) g_sys.has[1] = true;
			return true;
		}
		if (!g_sys.has[0] && !g_sys.has[1]) goto done;
		g_sys.started = true;
		g_sys.cheats.mapped = cheats_mapped(sc->folder);
	}
	state = atomic_load(&g_state);
	if (state == READING || state == DROPPED) return false;
	if (state == IDLE) {
		int err;
		int sib = 0;
		const char *f = g_sys.card ? dl_card2_folder(&g_c2, sc->tag, g_sys.folder) :
		                             lib_shelf_folder(sc->home, sc->folder, g_sys.folder, &sib);

		if (!f) {
			if (!g_sys.card && g_sys.has[1]) {
				g_sys.card = 1;
				g_sys.folder = 0;
				return true;
			}
			finish_system(sc);
			goto done;
		}
		memset(&g_read, 0, sizeof g_read);
		g_read.sc = *sc;
		g_read.c2 = g_c2;
		g_read.card = g_sys.card;
		g_read.folder = g_sys.folder;
		g_read.sib = sib;
		g_read.media = g_sys.has[g_sys.card];
		g_read.cheats = !g_sys.card && g_sys.cheats.mapped;
		snprintf(g_read.name, sizeof g_read.name, "%s", f);
		reader_join();       /* idle: it has ended, or is about to */
		atomic_store(&g_state, READING);
		err = pthread_create(&g_reader, NULL, read_list, NULL);
		if (!err) g_reads = true;
		else {
			fprintf(stderr, "downloads: cannot start listing: %s\n", strerror(err));
			read_list(NULL);
		}
		return false;
	}
	/* A missing list means allocation failed. An empty folder still has
	 * a list. Discard the entire count, keeping the last complete one
	 * and its generation. Never borrow an active run's ROM storage. */
	if (g_read.media && !g_read.part.es) {
		fprintf(stderr, "downloads: no memory for cover list, count discarded\n");
		dl_count_cancel();
		g_no_memory = true;
		g_stale = true;
		return false;
	}
	if (g_read.cheats && g_sys.cheat_at < gl->count) {
		cheats_count_game(g_read.name, g_read.sib, g_read.checked, g_read.nn,
		                  &gl->items[g_sys.cheat_at++], g_sys.card2, &g_sys.cheats);
		return true;
	}
	if (g_read.media && scraper_part_next(&g_read.part, a, i, g_sys.card, g_read.name,
	                                     g_work.ss_in, g_now, &g_sys.art)) return true;
	if (!g_sys.card && !g_sys.folder) memcpy(g_sys.sets, g_read.sets, sizeof g_sys.sets);
	release_list();
	g_sys.cheat_at = 0;
	g_sys.folder++;
	return true;
done:
	memset(&g_sys, 0, sizeof g_sys);
	g_next++;
	return true;
}

static void count_end(void)
{
	fprintf(stderr, "downloads: counted %d systems%s%s in %u ms\n", g_work.n, g_work.only[0] ? " of " : "",
	        g_work.only, plat_now_ms() - g_t0);
	g_work.mb_cover = g_cov_n >= 5 ? (double)g_cov_bytes / g_cov_n / 1e6 : DL_MB_COVER;
	g_work.mb_video = g_vid_n >= 5 ? (double)g_vid_bytes / g_vid_n / 1e6 : DL_MB_VIDEO;
	if (g_work.only[0]) {
		g_one = g_work;
		g_one_ok = true;
	} else {
		g_lib = g_work;
		g_lib_ok = true;
		g_stale = false;
	}
	g_working = false;
	g_gen++;
}

bool dl_count_step(app *a, unsigned budget_ms)
{
	unsigned t0 = plat_now_ms();

	if (!g_working) return false;
	while (a && g_next < a->sys.count) {
		if (!count_next(a, g_next)) break;
		if (plat_now_ms() - t0 >= budget_ms) break;
	}
	if (!a || g_next >= a->sys.count) count_end();
	return g_working;
}

bool dl_counting(void) { return g_working; }
bool dl_count_no_memory(void) { return g_no_memory; }

bool dl_count_waiting(void)
{
	int state = atomic_load(&g_state);

	return state == READING || state == DROPPED;
}

void dl_count_progress(int *done, int *of)
{
	*done = g_next;
	*of = g_next;
	if (g_working) *of = g_next + 1 > *of ? g_next + 1 : *of;
}

void dl_count_fixture(const dl_counts *fx) { g_fx = fx; }

const dl_counts *dl_count_shown(const char *only)
{
	int i;

	if (g_fx) return g_fx;
	if (!only || !only[0]) return g_lib_ok ? &g_lib : NULL;
	if (g_one_ok && !strcmp(g_one.only, only)) return &g_one;
	if (!g_lib_ok) return NULL;
	/* The console's own line of the library's count */
	g_scope = g_lib;
	g_scope.n = 0;
	snprintf(g_scope.only, sizeof g_scope.only, "%s", only);
	for (i = 0; i < g_lib.n; i++)
		if (!strcmp(g_lib.s[i].folder, only)) g_scope.s[g_scope.n++] = g_lib.s[i];
	return &g_scope;
}

unsigned dl_count_gen(void) { return g_gen; }
void dl_count_stale(void)
{
	dl_count_cancel();
	g_stale = true;
	g_one_ok = false;
}
bool dl_count_is_stale(void) { return g_stale || !g_lib_ok; }

/* ---- the switches ---------------------------------------------------------------- */

static const char *const KIND_KEY[DLK_KINDS] = { "covers", "videos", "names", "ach", "cheats" };

static bool db_flag(const char *key, const char *want)
{
	char v[8];

	return db_get_str(db_dev(), key, v, sizeof v, NULL) && !strcmp(v, want);
}

bool dl_kind_in(dl_kind k)
{
	char key[48];

	if (g_fx) return g_fx->fx_in[k];
	if (k == DLK_NAMES) return scraper_names_on();
	snprintf(key, sizeof key, "dl.off.%s", KIND_KEY[k]);
	return !db_flag(key, "1");
}

void dl_kind_set(dl_kind k, bool in)
{
	char key[48];

	if (k == DLK_NAMES) { scraper_names_set(in); return; }
	snprintf(key, sizeof key, "dl.off.%s", KIND_KEY[k]);
	if (in) db_del(db_dev(), key);
	else db_set_str(db_dev(), key, "1");
}

bool dl_sys_on(dl_kind k, const char *folder)
{
	char key[CFG_STR + 24];

	if (g_fx) {
		for (int i = 0; i < g_fx->n; i++)
			if (!strcmp(g_fx->s[i].folder, folder)) return g_fx->s[i].fx_on[k];
		return false;
	}
	switch (k) {
	case DLK_COVERS: return snaps_covers(folder);
	case DLK_VIDEOS: return snaps_get(folder);
	case DLK_NAMES:
		/* the system's covers switch, until it is set apart */
		snprintf(key, sizeof key, "dl.names.%s", folder);
		if (db_flag(key, "on")) return true;
		if (db_flag(key, "off")) return false;
		return snaps_covers(folder);
	case DLK_ACH:
	case DLK_CHEATS:
		snprintf(key, sizeof key, "dl.off.%s.%s", KIND_KEY[k], folder);
		return !db_flag(key, "1");
	default: return false;
	}
}

void dl_sys_set(dl_kind k, const char *folder, bool on)
{
	char key[CFG_STR + 24];

	switch (k) {
	case DLK_COVERS: snaps_set_covers(folder, on); break;
	case DLK_VIDEOS: snaps_set_get(folder, on); break;
	case DLK_NAMES:
		snprintf(key, sizeof key, "dl.names.%s", folder);
		db_set_str(db_dev(), key, on ? "on" : "off");
		break;
	case DLK_ACH:
	case DLK_CHEATS:
		snprintf(key, sizeof key, "dl.off.%s.%s", KIND_KEY[k], folder);
		if (on) db_del(db_dev(), key);
		else db_set_str(db_dev(), key, "1");
		break;
	default: break;
	}
}

const char *dl_kind_blocked(const dl_counts *c, dl_kind k)
{
	if ((k == DLK_VIDEOS || k == DLK_NAMES) && !c->ss_in) return T(S_DOWNLOADS_NEEDS_SS);
	if (k == DLK_ACH && !c->ra_in) return T(S_DOWNLOADS_SIGN_IN_FIRST);
	return NULL;
}

/* ---- the totals ------------------------------------------------------------------- */

int dl_sys_todo(const dl_counts *c, int i, dl_kind k, bool *on)
{
	const dl_sys *s = &c->s[i];
	bool o = dl_sys_on(k, s->folder);

	if (on) *on = o;
	switch (k) {
	case DLK_COVERS: return s->cov_look;
	case DLK_VIDEOS: return s->vid_need[snaps_for()];
	case DLK_NAMES:
		if (!s->names_ok) return 0;
		/* a system whose covers are out asks its games with no cover too */
		return s->names_todo + (dl_sys_on(DLK_COVERS, s->folder) && dl_kind_in(DLK_COVERS) ? 0 : s->cov_miss);
	case DLK_ACH: return s->ach_sys ? s->ach_todo : 0;
	case DLK_CHEATS: return s->cht_sys ? s->cht_todo : 0;
	default: return 0;
	}
}

static bool kind_of_sys(const dl_sys *s, dl_kind k)
{
	if (k == DLK_ACH) return s->ach_sys;
	if (k == DLK_CHEATS) return s->cht_sys;
	if (k == DLK_NAMES) return s->names_ok;
	return true;
}

void dl_sum_of(const dl_counts *c, dl_kind k, dl_sum *o)
{
	int i;

	memset(o, 0, sizeof *o);
	for (i = 0; i < c->n; i++) {
		const dl_sys *s = &c->s[i];
		bool on;
		int todo = dl_sys_todo(c, i, k, &on), have = 0;

		if (!kind_of_sys(s, k)) continue;
		o->all++;
		switch (k) {
		case DLK_COVERS: have = s->games - s->cov_miss; break;
		case DLK_VIDEOS: have = s->vid_have; o->bytes += s->vid_bytes; break;
		case DLK_NAMES:  have = s->names_have; break;
		case DLK_ACH:    have = s->ach_ready; o->none += s->ach_none; break;
		case DLK_CHEATS: have = s->cht_have; o->none += s->cht_none; break;
		default: break;
		}
		o->have += have;
		if (have) o->have_sys++;
		if (!on) continue;
		o->on++;
		o->todo += todo;
		if (todo) o->todo_sys++;
	}
	if (k == DLK_COVERS) o->bytes = (unsigned long long)(o->have * c->mb_cover * 1e6);
	if (k == DLK_ACH) o->bytes = (unsigned long long)(o->have * DL_MB_SET * 1e6);
	if (k == DLK_CHEATS) o->bytes = (unsigned long long)(o->have * CHT_MB_FILE * 1e6);
}

void dl_plan_of(const dl_counts *c, int only, dl_plan *o)
{
	int i, fw = snaps_for();
	bool in[DLK_KINDS];

	memset(o, 0, sizeof *o);
	for (i = 0; i < DLK_KINDS; i++)
		in[i] = (only < 0 ? dl_kind_in((dl_kind)i) : only == i) && !dl_kind_blocked(c, (dl_kind)i);
	for (i = 0; i < c->n; i++) {
		const dl_sys *s = &c->s[i];
		bool cov = in[DLK_COVERS] && dl_sys_on(DLK_COVERS, s->folder);
		bool vid = in[DLK_VIDEOS] && dl_sys_on(DLK_VIDEOS, s->folder);
		int nm = 0;

		if (cov) o->covers += s->cov_look;
		if (vid) o->videos += s->vid_need[fw];
		if (in[DLK_NAMES] && s->names_ok && dl_sys_on(DLK_NAMES, s->folder))
			nm = s->names_todo + (cov ? 0 : s->cov_miss);
		o->names += nm;
		/* a game asked once for its names and its video */
		o->looks += nm + (vid ? s->vid_need[fw] - (nm ? s->vid_both[fw] : 0) : 0);
		if (in[DLK_ACH] && s->ach_sys && dl_sys_on(DLK_ACH, s->folder) && s->ach_todo) {
			o->ach += s->ach_todo;
			o->ach_sys++;
		}
		if (in[DLK_CHEATS] && s->cht_sys && dl_sys_on(DLK_CHEATS, s->folder)) o->cheats += s->cht_todo;
	}
	o->n = o->covers + o->videos + o->names + o->ach + o->cheats;
	o->bytes = (o->covers * c->mb_cover + o->videos * c->mb_video + o->ach * DL_MB_SET) * 1e6;
	/* cheats: the list's index once, then a few KB a game that has some
	 * (about six in ten, the lab's measure) */
	if (o->cheats) o->bytes += (CHT_MB_INDEX + o->cheats * DL_CHT_HITS * CHT_MB_FILE) * 1e6;
	o->art_secs = o->covers * (c->ss_in ? DL_S_SS : DL_S_LR) + o->looks * DL_S_SS + o->videos * DL_S_VIDEO;
	o->ra_secs = o->ach ? o->ach * DL_S_SET + o->ach_sys * DL_S_SYSTEM : 0;
	o->cht_secs = o->cheats ? DL_S_CHT_INDEX + o->cheats * DL_CHT_HITS * DL_S_CHT : 0;
	/* side by side: the longest lane is the time */
	o->secs = o->art_secs > o->ra_secs ? o->art_secs : o->ra_secs;
	if (o->cht_secs > o->secs) o->secs = o->cht_secs;
	o->fits = !c->free || o->bytes + (double)DL_RESERVE <= (double)c->free;
}
