/* SPDX-License-Identifier: GPL-3.0-only */
/* See farvid.h. */
#include "farvid.h"
#include "farwin.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

/* How far ahead of a reader is asked for, at most: ahead_of says how far there
 * is room for. BEHIND of what it has read stay for the other one. */
#define AHEAD      96
#define BEHIND     2
/* One run goes on until another reader has less than NEAR blocks before it,
 * and this one more than FED */
#define NEAR       4
#define FED        12
/* What is read as the file is opened is kept, this much of it: its index */
#define KEEP       24
#define LINGER_MS  1500
/* A video plays this long before it stops for want of more, and goes on with
 * this much, in seconds of it */
#define LOW_S      0.7
#define GO_S       3.0

/* One complete quiet request, the existing retry interval and a second
 * quiet request. A retry of the same prefix is still the same wait. */
/* Keep this independent of a shorter per-request NET_QUIET_S in
 * transport tests. The production quiet interval is ten seconds. */
#define WAIT_MS 21000u
typedef struct {
	int64_t block;
	unsigned spent;
	int high;
} demand;

typedef struct {
	demand need[FAR_READERS];
	int count;
	unsigned last;
	int64_t active;
	bool published, expired;
} wait_clock;

enum { NORMAL, PAUSED, BUFFERING };
typedef struct {
	atomic_int playback;
	wait_clock wait;
	unsigned progress;
	farvid_from from;
	int         fd;
	far_head   *h;
	uint32_t    id;
	atomic_bool closing;
	atomic_int  state;
	atomic_llong came;
	atomic_int  refs;           /* the thread's and the owner's */
	/* The request under way: the block it is in, its slot, how much of it */
	int64_t     block;
	int         slot;
	int         have;
	bool        no;             /* the server said no, for good */
} far_video;

static far_video *g;            /* the launcher's thread only */
static uint32_t   g_id;

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

/* Where the window is: its own place, or $ZYPEROS_FAR's for a check on a
 * shared computer, as ZYPEROS_MP4_SOCKET is the daemon's */
static const char *far_at(void)
{
	const char *v = getenv("ZYPEROS_FAR");

	return v && *v ? v : FAR_PATH;
}

static void beat(far_video *v) { __atomic_add_fetch(&v->h->beat, 1, __ATOMIC_RELEASE); }

static _Thread_local far_video *t_v;   /* the thread's own */

static bool expired(far_video *v);

static bool stopped(void *ctx)
{
	far_video *v = ctx;

	beat(v);
	return atomic_load(&v->closing) || (v->from.stop && v->from.stop(v->from.ctx)) || expired(v);
}

bool farvid_wanted(void) { return t_v && !stopped(t_v); }

/* The request under way is over, and the video may be not */
static bool cut(void *ctx)
{
	far_video *v = ctx;

	return stopped(v) || (v->from.cut && v->from.cut(v->from.ctx));
}

static int64_t blocks(const far_head *h) { return (int64_t)((FAR_GET(h->size) + FAR_BLOCK - 1) / FAR_BLOCK); }

/* The first block from `b` that is not here, up to `end`; -1 for none */
static int64_t missing(const far_head *h, int64_t b, int64_t end)
{
	for (; b < end; b++)
		if (far_slot(h, (uint64_t)b) < 0) return b;
	return -1;
}

/* How far ahead of each reader there is room for: with what is kept and one
 * block under way, all that slot_for spares fits the window, so what is asked
 * for never takes the place of what is asked for next */
static int ahead_of(const far_head *h)
{
	int64_t at[FAR_READERS];
	int n = 0, kept = 0, a;

	for (int i = 0; i < FAR_SLOTS; i++) kept += FAR_GET(h->tag[i]) && FAR_GET(h->keep[i]) && kept < KEEP;
	for (int i = 0; i < FAR_READERS; i++) {
		int64_t b;
		int k;

		if (FAR_GET(h->reader[i].live) == FAR_FREE) continue;
		b = (int64_t)(FAR_GET(h->reader[i].at) / FAR_BLOCK);
		for (k = n++; k > 0 && at[k - 1] > b; k--) at[k] = at[k - 1];
		at[k] = b;
	}
	for (a = AHEAD; a > 1; a--) {
		int64_t all = 0;

		for (int i = 0; i < n; i++)
			all += i + 1 < n && at[i + 1] - at[i] < a + BEHIND ? at[i + 1] - at[i] : a + BEHIND;
		if (all <= FAR_SLOTS - 1 - kept) break;
	}
	return a;
}

/* Worker only. An opening read may need the tail before the head.
 * Keep the budget of each missing range when another reader gets a turn.
 * Neither the heartbeat nor a fresh request says that bytes arrived. */
static bool expired(far_video *v)
{
	wait_clock *w = &v->wait;
	const far_head *h = v->h;
	const unsigned now = (unsigned)now_ms();
	const unsigned delta = now - w->last;
	const int64_t total = blocks(h);
	const int playback = atomic_load(&v->playback);
	demand next[FAR_READERS];
	int n = 0, active = 0;

	if (w->expired) return true;
	w->last = now;
	if (playback == PAUSED) {
		w->active = -1;
		return false;
	}
	for (int i = 0; i < FAR_READERS; i++) {
		const far_reader *r = &h->reader[i];
		const uint32_t live = FAR_GET(r->live);
		if (!live) continue;
		const int64_t b = (int64_t)(FAR_GET(r->at) / FAR_BLOCK);
		int64_t m = -1;

		if (total && b >= total) continue;
		if (FAR_GET(r->waits) && far_slot(h, (uint64_t)b) < 0) m = b;
		else if (playback == BUFFERING && live == FAR_READING && total) {
			const int64_t end = b + ahead_of(h);

			m = missing(h, b, end < total ? end : total);
		}
		if (m < 0) continue;
		int k = 0;
		while (k < n && next[k].block != m) k++;
		if (k == n) next[n++] = (demand){ .block = m };
	}
	/* Before any reader registers, the first readable block is due. */
	if (!n && !w->published) next[n++] = (demand){ .block = 0 };
	for (int i = 0; i < n; i++) {
		demand *d = &next[i];

		for (int j = 0; j < w->count; j++)
			if (w->need[j].block == d->block) { *d = w->need[j]; break; }
		if (d->block == v->block) active = i;
		if (d->block == w->active) {
			if (delta >= WAIT_MS - d->spent) {
				w->expired = true;
				return true;
			}
			d->spent += delta;
		}
	}
	memcpy(w->need, next, (size_t)n * sizeof *next);
	w->count = n;
	w->active = n ? next[active].block : -1;
	return false;
}

static void written(far_video *v)
{
	for (int i = 0; i < v->wait.count; i++) {
		demand *d = &v->wait.need[i];

		if (d->block == v->block && v->have > d->high) {
			d->high = v->have;
			d->spent = 0;
			v->progress++;
		}
	}
}

/* What is to come next: what a reader waits for, else what the nearest to its
 * end will want; -1 for nothing now. One that only stands at a block that is
 * not here (it paused, and the video jumped) is after one that waits: the
 * request for its block is let go for that one (elsewhere), and was asked for
 * again and again. `on` is where the request under way goes
 * on, -1 for none: another costs a new one, so two readers that are apart take
 * turns of many blocks. */
static int64_t next_block(far_video *v, int64_t on)
{
	const far_head *h = v->h;
	const int64_t all = blocks(h);
	const int ahead = ahead_of(h);
	int64_t best = -1, gap = INT64_MAX, mine = INT64_MAX;

	if (!all) return 0;
	if (on >= all || (on >= 0 && far_slot(h, (uint64_t)on) >= 0)) on = -1;
	for (int i = 0; i < FAR_READERS; i++) {
		int64_t b, m;

		if (FAR_GET(h->reader[i].live) == FAR_FREE) continue;
		b = (int64_t)(FAR_GET(h->reader[i].at) / FAR_BLOCK);
		if (on >= b && on < b + ahead && on - b < mine) mine = on - b;
		m = missing(h, b, b + ahead < all ? b + ahead : all);
		if (m < 0) continue;
		m -= b;
		if (!m && FAR_GET(h->reader[i].waits)) m = -1;
		if (m < gap) { gap = m; best = m < 0 ? b : b + m; }
	}
	return mine != INT64_MAX && (gap >= NEAR || mine <= FED) ? on : best;
}

/* A reader waits for a block, and nobody for the one under way */
static bool elsewhere(far_video *v)
{
	bool other = false;

	for (int i = 0; i < FAR_READERS; i++) {
		const far_reader *r = &v->h->reader[i];
		const int64_t b = (int64_t)(FAR_GET(r->at) / FAR_BLOCK);

		if (FAR_GET(r->live) == FAR_FREE || !FAR_GET(r->waits) || far_slot(v->h, (uint64_t)b) >= 0) continue;
		if (b == v->block) return false;
		other = true;
	}
	return other;
}

/* A slot for the block that begins: a free one, else the one read longest ago
 * that no reader is near, else the farthest from any */
static int slot_for(far_video *v)
{
	far_head *h = v->h;
	const int ahead = ahead_of(h);
	const uint32_t uses = FAR_GET(h->uses);
	int old = -1, far = -1, kept = 0;
	uint32_t age = 0;
	int64_t dist = -1;

	for (int i = 0; i < FAR_SLOTS; i++) {
		const uint64_t t = FAR_GET(h->tag[i]);
		int64_t d = INT64_MAX;
		bool keep;

		if (!t) return i;
		/* Too many are kept: one of them goes as any other does */
		keep = FAR_GET(h->keep[i]) && kept++ < KEEP;
		for (int k = 0; k < FAR_READERS; k++) {
			int64_t b;

			if (FAR_GET(h->reader[k].live) == FAR_FREE) continue;
			b = (int64_t)(t - 1) - (int64_t)(FAR_GET(h->reader[k].at) / FAR_BLOCK);
			/* Just behind one is where the other still reads */
			if (b >= -BEHIND && b < ahead) { d = b < 0 ? 0 : b; break; }
		}
		if (keep) continue;
		if (d == INT64_MAX) {
			const uint32_t a = uses - FAR_GET(h->used[i]);

			if (old < 0 || a > age) { old = i; age = a; }
		} else if (d > dist) {
			dist = d;
			far = i;
		}
	}
	return old >= 0 ? old : far >= 0 ? far : 0;
}

static bool begins(void *ctx, int http, long long at, long long size)
{
	far_video *v = ctx;
	const uint64_t was = FAR_GET(v->h->size);

	if (stopped(v)) return false;
	if (http != 200 && http != 206) {
		if (http < 500 && http != 408 && http != 429 && (!v->from.no || !v->from.no(v->from.ctx, http))) v->no = true;
		return false;
	}
	/* Not from where it was asked, a file of no size, or another file now */
	if (at != v->block * FAR_BLOCK || size <= 0 || (was && was != (uint64_t)size)) {
		fprintf(stderr, "farvid: the server gives no parts of it\n");
		v->no = true;
		return false;
	}
	FAR_SET(v->h->size, (uint64_t)size);
	atomic_store(&v->state, FARVID_COMES);
	return true;
}

static bool data(void *ctx, const void *p, size_t n)
{
	far_video *v = ctx;
	const uint8_t *at = p;
	const int64_t size = (int64_t)FAR_GET(v->h->size);

	atomic_fetch_add(&v->came, (long long)n);
	while (n > 0) {
		const int64_t left = size - v->block * FAR_BLOCK;
		const int whole = left < FAR_BLOCK ? (int)left : FAR_BLOCK;
		int k = whole - v->have;

		if (whole <= 0) return false;
		if (cut(v) || elsewhere(v)) return false;
		if (v->slot < 0) {
			v->slot = slot_for(v);
			FAR_SET(v->h->tag[v->slot], (uint64_t)0);
			FAR_SET(v->h->keep[v->slot], 0u);
			__atomic_thread_fence(__ATOMIC_SEQ_CST);
		}
		if ((size_t)k > n) k = (int)n;
		if (pwrite(v->fd, at, (size_t)k, FAR_HEAD + (off_t)v->slot * FAR_BLOCK + v->have) != k) {
			fprintf(stderr, "farvid: no memory: %s\n", strerror(errno));
			v->no = true;
			return false;
		}
		if (stopped(v)) return false;
		v->have += k;
		written(v);
		at += k;
		n -= (size_t)k;
		if (v->have < whole) continue;
		FAR_SET(v->h->used[v->slot], FAR_GET(v->h->uses));
		FAR_SET(v->h->tag[v->slot], (uint64_t)v->block + 1);
		v->wait.published = true;
		v->progress++;
		v->slot = -1;
		v->have = 0;
		/* The window is full, or nobody reads: held here, and so is the server */
		for (;;) {
			const int64_t next = next_block(v, v->block + 1);

			if (cut(v)) return false;
			if (next == v->block + 1) break;
			if (next >= 0) return false;
			usleep(20000);
		}
		v->block++;
	}
	return true;
}

static void drop_ref(far_video *v)
{
	if (atomic_fetch_sub(&v->refs, 1) != 1) return;
	munmap(v->h, FAR_HEAD);
	close(v->fd);
	free(v);
}

static void *fetcher(void *arg)
{
	far_video *v = arg;
	long since;

	t_v = v;

	v->wait.active = -1;
	while (!v->no && !stopped(v)) {
		net_req q = { 0 };
		int64_t b = next_block(v, -1);
		unsigned was;

		if (b < 0) { usleep(20000); continue; }
		v->block = b;
		if (v->from.where(v->from.ctx, &q) && !stopped(v)) {
			q.stop = cut;
			q.ctx = v;
			v->slot = -1;
			v->have = 0;
			was = v->progress;
			net_stream(&q, b * FAR_BLOCK, begins, data);
			/* It gave something, or is not wanted there any more: at once */
			if (v->progress != was || v->no || elsewhere(v)) continue;
		}
		if (stopped(v)) break;
		if (atomic_exchange(&v->state, FARVID_AWAY) != FARVID_AWAY) fprintf(stderr, "farvid: no answer, asked again\n");
		for (int i = 0; i < 20 && !stopped(v); i++) usleep(50000);
	}
	if (v->wait.expired) {
		atomic_store(&v->state, FARVID_TIMEOUT);
		FAR_SET(v->h->state, (uint32_t)FAR_CLOSED);
	} else if (v->no) {
		atomic_store(&v->state, FARVID_NO);
		FAR_SET(v->h->state, (uint32_t)FAR_REFUSED);
	} else {
		/* The player has been told, and its reads end by that word. This is
		 * for one that did not hear it. */
		for (since = now_ms(); now_ms() - since < LINGER_MS; usleep(20000)) {
			bool any = false;

			beat(v);
			for (int i = 0; i < FAR_READERS; i++) any = any || FAR_GET(v->h->reader[i].live) != FAR_FREE;
			if (!any) break;
		}
		FAR_SET(v->h->state, (uint32_t)FAR_CLOSED);
	}
	fprintf(stderr, "farvid: %lld KB of %lld KB came\n", (long long)atomic_load(&v->came) / 1024, (long long)FAR_GET(v->h->size) / 1024);
	if (v->from.done) v->from.done(v->from.ctx);
	drop_ref(v);
	return NULL;
}

bool farvid_open(const farvid_from *from, char *path, size_t n)
{
	far_video *v = calloc(1, sizeof *v);
	pthread_attr_t at;
	pthread_t th;
	void *p;
	bool ok;

	farvid_close();
	if (!v) return false;
	v->from = *from;
	v->slot = -1;
	atomic_init(&v->playback, NORMAL);
	atomic_init(&v->state, FARVID_COMES);
	atomic_init(&v->refs, 2);
	/* A launcher that died left its own: the name is taken from it */
	unlink(far_at());
	v->fd = open(far_at(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (v->fd < 0 || ftruncate(v->fd, FAR_HEAD + (off_t)FAR_SLOTS * FAR_BLOCK) != 0 ||
	    (p = mmap(NULL, FAR_HEAD, PROT_READ | PROT_WRITE, MAP_SHARED, v->fd, 0)) == MAP_FAILED) {
		fprintf(stderr, "farvid: %s: %s\n", far_at(), strerror(errno));
		if (v->fd >= 0) { close(v->fd); unlink(far_at()); }
		free(v);
		return false;
	}
	v->h = p;
	if (!g_id) g_id = (uint32_t)now_ms();
	v->id = ++g_id;
	v->h->version = FAR_VERSION;
	v->h->id = v->id;
	FAR_SET(v->h->magic, FAR_MAGIC);
	pthread_attr_init(&at);
	pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
	ok = pthread_create(&th, &at, fetcher, v) == 0;
	pthread_attr_destroy(&at);
	if (!ok) {
		unlink(far_at());
		munmap(v->h, FAR_HEAD);
		close(v->fd);
		free(v);
		return false;
	}
	g = v;
	/* Under the card's root, which MP4 puts before it */
	snprintf(path, n, "%s%u", &FAR_DIR[1], v->id);
	return true;
}

void farvid_close(void)
{
	if (!g) return;
	unlink(far_at());
	atomic_store(&g->closing, true);
	drop_ref(g);
	g = NULL;
}

void farvid_init(void) { unlink(far_at()); }

farvid_state farvid_now(void) { return g ? (farvid_state)atomic_load(&g->state) : FARVID_NONE; }
long long farvid_came(void) { return g ? atomic_load(&g->came) : 0; }

void farvid_playback(bool paused, bool buffering)
{
	if (g) atomic_store(&g->playback, paused ? PAUSED : buffering ? BUFFERING : NORMAL);
}

bool farvid_short(double s, bool held)
{
	const far_head *h;
	double rate, least = 1e18;
	int64_t all;
	int ahead;

	if (!g || atomic_load(&g->state) >= FARVID_NO) return false;
	h = g->h;
	if (!(all = blocks(h))) return false;
	ahead = ahead_of(h);
	rate = s > 0.5 ? (double)FAR_GET(h->size) / s : 512 * 1024;
	for (int i = 0; i < FAR_READERS; i++) {
		int64_t at, b, m;

		if (FAR_GET(h->reader[i].live) != FAR_READING) continue;
		at = (int64_t)FAR_GET(h->reader[i].at);
		b = at / FAR_BLOCK;
		m = missing(h, b, b + ahead < all ? b + ahead : all);
		/* Here to its end, or as far as is asked for */
		if (m < 0) continue;
		if ((double)(m * FAR_BLOCK - at) < least) least = (double)(m * FAR_BLOCK - at);
	}
	return least < rate * (held ? GO_S : LOW_S);
}

bool farvid_waits(void)
{
	if (!g || atomic_load(&g->state) >= FARVID_NO) return false;
	for (int i = 0; i < FAR_READERS; i++) {
		const far_reader *r = &g->h->reader[i];

		if (FAR_GET(r->live) != FAR_FREE && FAR_GET(r->waits) && far_slot(g->h, FAR_GET(r->at) / FAR_BLOCK) < 0) return true;
	}
	return false;
}
