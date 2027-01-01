/* The tape a rewind goes back along; see rewind.h. */
#include "rewind.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "lz4.h"

/* A cell's length: 8 frames where the core gives a state cheaply. A dearer
 * one is taken less often, so that it stays at about 2% of the game's time:
 * 3 frames for each millisecond. It is never longer than a second. */
#define CELL_MIN    8
#define CELL_MAX    60
#define CELL_PER_MS 3.0
/* A picture is kept when one comes and this many frames have run since the
 * last kept: never by the count of frames alone, as a game that draws every
 * other frame would then have all of its pictures missed */
#define PIC_EVERY   2
/* States and pictures waiting for the thread, at most */
#define STATE_BUFS  3
#define PIC_BUFS    8

typedef struct { int off, w, h, bpp, z; uint8_t *data; } pic;   /* `off`: the cell's frames run */

/* The names in a cell, at most: past them the oldest is lost */
#define NAMES 6

typedef struct {
	long     at;                       /* the moment of its state */
	rw_what  cut;                      /* its state came by a load or a reset */
	bool     jump;                     /* the frames before it do not lead to it: a cut, named or not */
	struct { int off; rw_what what; } ix[NAMES];
	int      nix;
	bool     bare;                     /* from a file: its pictures were not kept */
	int      frames;
	size_t   n, x;                     /* the state's bytes; and of the change, the longer of the two */
	uint8_t *data;                     /* the change, packed */
	int      z;
	bool     ready;                    /* the thread is done with its state */
	pic     *pics;
	int      npics, cpics;
	int16_t *in;
	int     *ends;                     /* where each frame's answers end in `in` */
	int      nin, cin, cends;
} cell;

typedef struct job {
	struct job *next;
	cell   *c;
	uint8_t *buf;
	int      pic;                      /* -1: the state */
} job;

typedef struct { uint8_t *p; size_t cap; } block;

static struct {
	bool    on, held, cut, due_late;
	rw_what cut_for;                   /* the cut that waits for its cell */
	rw_core core;
	long    keep;                      /* moments */
	size_t  room;
	long    now, pic_at;               /* pic_at: the last picture kept */
	int     period;
	double  cost_us;                   /* a state's, running */
	cell  **tape, **fut;
	int     n, cap, nfut, capfut;
	/* The undo: the first cell the kept ones replace, the moment the rewind
	 * began at and its state, and the moment it landed on */
	bool    undo;
	int     join;
	long    undo_last, undo_landed, undo_ends;
	block   undo_state;
	size_t  undo_n;

	/* The walk: the whole state of cell `cur` */
	block   walk, spare;
	int     cur;
	/* The picture unpacked last */
	block   shown;
	const pic *shown_of;

	/* The replay */
	cell   *play;
	int     play_at, play_end;
	bool    playing;

	/* The thread's */
	pthread_t       th;
	pthread_mutex_t mu;
	pthread_cond_t  more, idle;
	job    *head, *tail;
	bool    busy, quit, broke;
	uint8_t *sfree[STATE_BUFS], *pfree[PIC_BUFS];
	int     nsfree, npfree;
	size_t  scap, pcap;
	block   last, out;                 /* the newest state whole, and the packing's */
	size_t  last_n;
	size_t  bytes;
	rw_stats st;
	double  take_sum, pack_sum;
	long    packed;
	double  fps;
} g = { .mu = PTHREAD_MUTEX_INITIALIZER, .more = PTHREAD_COND_INITIALIZER, .idle = PTHREAD_COND_INITIALIZER };

static bool grow(block *b, size_t n)
{
	uint8_t *p;

	if (n <= b->cap) return true;
	if (!(p = realloc(b->p, n))) return false;
	b->p = p;
	b->cap = n;
	return true;
}

static bool grown(void **p, int *cap, int need, size_t each)
{
	int c = *cap ? *cap : 16;
	void *q;

	if (need <= *cap) return true;
	while (c < need) c *= 2;
	if (!(q = realloc(*p, (size_t)c * each))) return false;
	*p = q;
	*cap = c;
	return true;
}

/* a ^= b, over n */
static void change(uint8_t *restrict a, const uint8_t *restrict b, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) a[i] ^= b[i];
}

/* ---- the thread ---- */

/* The state in `buf` as its change from the last one, packed into the cell */
static bool pack_state(cell *c, uint8_t *buf)
{
	const size_t x = c->n > g.last_n ? c->n : g.last_n;
	int z;

	if (!grow(&g.last, x) || !grow(&g.out, (size_t)LZ4_compressBound((int)x))) return false;
	memset(g.last.p + g.last_n, 0, x - g.last_n);
	memset(buf + c->n, 0, x - c->n);
	/* last becomes the change, then is given the state itself: one pass each */
	change(g.last.p, buf, x);
	z = LZ4_compress_default((const char *)g.last.p, (char *)g.out.p, (int)x, (int)g.out.cap);
	if (z <= 0 || !(c->data = malloc((size_t)z))) return false;
	memcpy(c->data, g.out.p, (size_t)z);
	memcpy(g.last.p, buf, c->n);
	c->z = z;
	c->x = x;
	g.last_n = c->n;
	return true;
}

static bool pack_pic(pic *p, const uint8_t *buf)
{
	const int n = p->w * p->h * p->bpp;
	int z;

	if (!grow(&g.out, (size_t)LZ4_compressBound(n))) return false;
	z = LZ4_compress_default((const char *)buf, (char *)g.out.p, n, (int)g.out.cap);
	if (z <= 0 || !(p->data = malloc((size_t)z))) return false;
	memcpy(p->data, g.out.p, (size_t)z);
	p->z = z;
	return true;
}

static void *worker(void *arg)
{
	(void)arg;
	pthread_mutex_lock(&g.mu);
	for (;;) {
		job *j;
		bool ok;
		uint64_t t0;
		pic p = { 0 };

		while (!g.head && !g.quit) pthread_cond_wait(&g.more, &g.mu);
		if (!g.head) break;
		j = g.head;
		if (!(g.head = j->next)) g.tail = NULL;
		g.busy = true;
		/* The list of a cell's pictures can move as one is added: this
		 * one's is worked on aside, and put in under the lock */
		if (j->pic >= 0) p = j->c->pics[j->pic];
		pthread_mutex_unlock(&g.mu);

		t0 = g.core.now_us();
		ok = j->pic < 0 ? pack_state(j->c, j->buf) : pack_pic(&p, j->buf);

		pthread_mutex_lock(&g.mu);
		if (!ok) g.broke = true;
		if (j->pic < 0) {
			j->c->ready = ok;
			if (ok) g.bytes += (size_t)j->c->z;
			g.pack_sum += (double)(g.core.now_us() - t0) / 1000.0;
			g.packed++;
			g.sfree[g.nsfree++] = j->buf;
		} else {
			j->c->pics[j->pic] = p;
			if (ok) g.bytes += (size_t)p.z;
			g.pfree[g.npfree++] = j->buf;
		}
		free(j);
		g.busy = false;
		if (!g.head) pthread_cond_signal(&g.idle);
	}
	pthread_mutex_unlock(&g.mu);
	return NULL;
}

/* Every job done: the cells are the caller's alone until the next one */
static void settle(void)
{
	pthread_mutex_lock(&g.mu);
	while (g.head || g.busy) pthread_cond_wait(&g.idle, &g.mu);
	pthread_mutex_unlock(&g.mu);
}

static bool give(cell *c, uint8_t *buf, int which)
{
	job *j = malloc(sizeof *j);

	if (!j) return false;
	*j = (job){ .c = c, .buf = buf, .pic = which };
	pthread_mutex_lock(&g.mu);
	if (g.tail) g.tail->next = j; else g.head = j;
	g.tail = j;
	pthread_cond_signal(&g.more);
	pthread_mutex_unlock(&g.mu);
	return true;
}

/* A buffer of at least `n` from a pool, or NULL with the thread behind. The
 * pool's size only grows, and grows with every buffer home. */
static uint8_t *borrow(uint8_t **pool, int *have, int all, size_t *cap, size_t n)
{
	uint8_t *b = NULL;

	if (n > *cap) {
		int i;

		settle();
		for (i = 0; i < all; i++) {
			uint8_t *p = realloc(pool[i], n);

			if (!p) { g.broke = true; return NULL; }
			pool[i] = p;
		}
		*cap = n;
	}
	pthread_mutex_lock(&g.mu);
	if (*have > 0) b = pool[--*have];
	pthread_mutex_unlock(&g.mu);
	return b;
}

static void hand_back(uint8_t **pool, int *have, uint8_t *b)
{
	pthread_mutex_lock(&g.mu);
	pool[(*have)++] = b;
	pthread_mutex_unlock(&g.mu);
}

/* ---- the tape ---- */

static size_t cell_bytes(const cell *c)
{
	size_t n = c->data ? (size_t)c->z : 0;
	int i;

	for (i = 0; i < c->npics; i++) if (c->pics[i].data) n += (size_t)c->pics[i].z;
	return n;
}

static void pics_after(cell *c, int off)
{
	while (c->npics && c->pics[c->npics - 1].off > off) free(c->pics[--c->npics].data);
}

/* The thread has nothing of it: a cell older than the newest whose state and
 * pictures are packed, or any after settle */
static void cell_free(cell *c)
{
	if (!c) return;
	g.bytes -= cell_bytes(c);
	pics_after(c, -1);
	free(c->pics);
	free(c->data);
	free(c->in);
	free(c->ends);
	free(c);
}

/* The first `frames` of a cell, a copy */
static cell *cell_part(const cell *c, int frames)
{
	cell *d = calloc(1, sizeof *d);
	const int nin = frames ? c->ends[frames - 1] : 0;
	int i;

	if (!d) return NULL;
	*d = (cell){ .bare = c->bare && frames > 1, .cut = c->cut, .jump = c->jump, .at = c->at, .frames = frames, .n = c->n, .x = c->x, .z = c->z, .ready = true };
	d->data = malloc((size_t)c->z);
	if (!d->data || !grown((void **)&d->in, &d->cin, nin + 1, sizeof *d->in) ||
	    !grown((void **)&d->ends, &d->cends, frames + 1, sizeof *d->ends) ||
	    !grown((void **)&d->pics, &d->cpics, c->npics + 1, sizeof *d->pics))
		goto no;
	memcpy(d->data, c->data, (size_t)c->z);
	memcpy(d->in, c->in, (size_t)nin * sizeof *d->in);
	d->nin = nin;
	memcpy(d->ends, c->ends, (size_t)frames * sizeof *d->ends);
	for (i = 0; i < c->npics && c->pics[i].off <= frames; i++) {
		pic p = c->pics[i];

		if (!p.data) continue;
		if (!(p.data = malloc((size_t)p.z))) goto no;
		memcpy(p.data, c->pics[i].data, (size_t)p.z);
		d->pics[d->npics++] = p;
	}
	for (i = 0; i < c->nix; i++) if (c->ix[i].off <= frames) d->ix[d->nix++] = c->ix[i];
	g.bytes += cell_bytes(d);
	return d;
no:
	pics_after(d, -1);
	free(d->pics);
	free(d->data);
	free(d->in);
	free(d->ends);
	free(d);
	return NULL;
}

/* Its names past `off` go */
static void names_after(cell *c, int off)
{
	int i, n = 0;

	for (i = 0; i < c->nix; i++) if (c->ix[i].off <= off) c->ix[n++] = c->ix[i];
	c->nix = n;
}

static void undo_drop(void)
{
	while (g.nfut) cell_free(g.fut[--g.nfut]);
	g.undo = false;
}

/* The oldest go: past the length asked for, or past the room. Never the two
 * newest, which the thread may be at. */
static void trim(void)
{
	pthread_mutex_lock(&g.mu);
	for (;;) {
		const bool old = g.n > 2 && g.tape[1]->at <= g.now - g.keep;

		if (!(old || (g.n > 2 && g.bytes > g.room))) break;
		if (g.head || g.busy) {
			/* Not while the thread holds one of its cells: the next frame's */
			cell *c = g.tape[0];
			job *j;
			bool used = !c->ready || g.busy;

			for (j = g.head; j && !used; j = j->next) used = j->c == c;
			if (used) break;
		}
		cell_free(g.tape[0]);
		memmove(g.tape, g.tape + 1, (size_t)--g.n * sizeof *g.tape);
		if (g.undo && --g.join < 0) undo_drop();
	}
	pthread_mutex_unlock(&g.mu);
}

/* A cell from here on, with the machine as it is now; false with the thread
 * behind, or with no state to be had (g.broke) */
static bool begin_cell(void)
{
	const size_t n = g.core.size(g.core.ctx);
	uint64_t t0;
	double us;
	uint8_t *buf;
	cell *c;

	if (!n || n > LZ4_MAX_INPUT_SIZE) { g.broke = true; return false; }
	/* Room for the change against a longer one before it */
	if (!(buf = borrow(g.sfree, &g.nsfree, STATE_BUFS, &g.scap, n > g.st.state ? n : g.st.state))) return false;
	t0 = g.core.now_us();
	if (!g.core.take(g.core.ctx, buf, n) || !(c = calloc(1, sizeof *c))) {
		hand_back(g.sfree, &g.nsfree, buf);
		g.broke = true;
		return false;
	}
	us = (double)(g.core.now_us() - t0);
	if (n > g.st.state) g.st.state = n;
	g.take_sum += us / 1000.0;
	if (us / 1000.0 > g.st.take_max_ms) g.st.take_max_ms = us / 1000.0;
	g.st.states++;
	g.cost_us = g.cost_us > 0.0 ? g.cost_us + (us - g.cost_us) / 8.0 : us;
	g.period = (int)(g.cost_us / 1000.0 * CELL_PER_MS);
	if (g.period < CELL_MIN) g.period = CELL_MIN;
	if (g.period > CELL_MAX) g.period = CELL_MAX;
	c->at = g.now;
	c->cut = g.cut_for;
	c->jump = g.cut;
	c->n = n;
	if (!grown((void **)&g.tape, &g.cap, g.n + 1, sizeof *g.tape) || !give(c, buf, -1)) {
		hand_back(g.sfree, &g.nsfree, buf);
		free(c);
		g.broke = true;
		return false;
	}
	g.tape[g.n++] = c;
	g.cut = false;
	g.cut_for = RW_NONE;
	return true;
}

bool rw_start(const rw_core *core, double seconds, double fps, size_t room)
{
	rw_stop();
	if (!core->size(core->ctx) || seconds <= 0.0 || fps <= 0.0) return false;
	memset(&g.st, 0, sizeof g.st);
	g.core = *core;
	g.keep = (long)(seconds * fps);
	g.fps = fps;
	g.room = room;
	g.now = 0;
	g.pic_at = -PIC_EVERY;
	g.period = CELL_MIN;
	g.cost_us = g.take_sum = g.pack_sum = 0.0;
	g.packed = 0;
	g.last_n = 0;
	g.bytes = 0;
	g.cur = -1;
	g.shown_of = NULL;
	g.nsfree = STATE_BUFS;
	g.npfree = PIC_BUFS;
	g.cut = true;
	g.cut_for = RW_NONE;
	g.held = g.quit = g.broke = g.playing = g.undo = false;
	if (pthread_create(&g.th, NULL, worker, NULL)) return false;
	g.on = true;
	return true;
}

void rw_stop(void)
{
	int i;

	if (!g.on) return;
	pthread_mutex_lock(&g.mu);
	g.quit = true;
	pthread_cond_signal(&g.more);
	pthread_mutex_unlock(&g.mu);
	pthread_join(g.th, NULL);
	g.on = g.held = g.playing = false;
	undo_drop();
	while (g.n) cell_free(g.tape[--g.n]);
	for (i = 0; i < STATE_BUFS; i++) { free(g.sfree[i]); g.sfree[i] = NULL; }
	for (i = 0; i < PIC_BUFS; i++) { free(g.pfree[i]); g.pfree[i] = NULL; }
	g.scap = g.pcap = 0;
	free(g.tape);
	free(g.fut);
	g.tape = g.fut = NULL;
	g.cap = g.capfut = 0;
	for (i = 0; i < 6; i++) {
		block *b = (block *[]){ &g.walk, &g.spare, &g.shown, &g.last, &g.out, &g.undo_state }[i];

		free(b->p);
		*b = (block){ 0 };
	}
}

bool rw_on(void) { return g.on && !g.broke; }

void rw_frame_begin(double spare_us)
{
	const cell *c = g.n ? g.tape[g.n - 1] : NULL;

	if (!rw_on()) return;
	if (g.undo && g.now > g.undo_ends) {
		settle();
		undo_drop();
	}
	/* The machine is another one: its state is not to be left out, or the
	 * frames from here would be run again from the old one */
	if (g.cut) settle();
	if (c && !g.cut) {
		if (c->frames < g.period) return;
		if (c->frames < 2 * g.period && g.cost_us > spare_us) {
			if (!g.due_late) g.st.states_late++;
			g.due_late = true;
			return;
		}
	}
	g.due_late = false;
	(void)begin_cell();
	trim();
}

void rw_input(int16_t v)
{
	cell *c;

	if (!rw_on() || !g.n || g.playing) return;
	c = g.tape[g.n - 1];
	if (!grown((void **)&c->in, &c->cin, c->nin + 1, sizeof *c->in)) { g.broke = true; return; }
	c->in[c->nin++] = v;
}

void rw_frame_end(const void *px, int w, int h, size_t pitch, int bpp)
{
	cell *c;
	uint8_t *buf;
	int y;

	if (!rw_on() || !g.n) return;
	c = g.tape[g.n - 1];
	if (!grown((void **)&c->ends, &c->cends, c->frames + 1, sizeof *c->ends)) { g.broke = true; return; }
	c->ends[c->frames++] = c->nin;
	g.now++;
	if (!px || g.now - g.pic_at < PIC_EVERY || w <= 0 || h <= 0) return;
	if (!(buf = borrow(g.pfree, &g.npfree, PIC_BUFS, &g.pcap, (size_t)w * (size_t)h * (size_t)bpp))) {
		g.st.pics_left++;
		return;
	}
	for (y = 0; y < h; y++)
		memcpy(buf + (size_t)y * (size_t)(w * bpp), (const uint8_t *)px + (size_t)y * pitch, (size_t)(w * bpp));
	pthread_mutex_lock(&g.mu);
	if (!grown((void **)&c->pics, &c->cpics, c->npics + 1, sizeof *c->pics)) {
		pthread_mutex_unlock(&g.mu);
		hand_back(g.pfree, &g.npfree, buf);
		g.broke = true;
		return;
	}
	c->pics[c->npics++] = (pic){ .off = c->frames, .w = w, .h = h, .bpp = bpp };
	pthread_mutex_unlock(&g.mu);
	if (!give(c, buf, c->npics - 1)) {
		hand_back(g.pfree, &g.npfree, buf);
		c->npics--;
		g.broke = true;
		return;
	}
	g.pic_at = g.now;
	g.st.pics++;
}

void rw_cut(void) { g.cut = true; }

bool rw_cut_for(rw_what what)
{
	const bool named = rw_on() && g.n && !g.cut_for;

	g.cut = true;
	if (!rw_on() || !g.n) return false;
	/* Two with no frame between them are one: the place before the first */
	g.cut_for = what;
	if (named) g.now++;
	return named;
}

static int cell_of(long at)
{
	int i = g.n - 1;

	while (i > 0 && g.tape[i]->at > at) i--;
	return i;
}

void rw_index(long at, rw_what what)
{
	cell *c;
	int off, i;

	if (!rw_on() || !g.n || (g.cut && !g.held)) return;
	c = g.tape[cell_of(at)];
	off = (int)(at - c->at);
	if (off < 0 || off > c->frames) return;
	for (i = 0; i < c->nix; i++) if (c->ix[i].off == off) { c->ix[i].what = what; return; }
	if (c->nix == NAMES) memmove(c->ix, c->ix + 1, (size_t)--c->nix * sizeof *c->ix);
	for (i = c->nix++; i > 0 && c->ix[i - 1].off > off; i--) c->ix[i] = c->ix[i - 1];
	c->ix[i].off = off;
	c->ix[i].what = what;
}

/* ---- going back ---- */

/* The walk's state is cell `to`'s, one change at a time. The newest one's is
 * at hand while the tape is held, whatever the way to it. */
static bool walk_to(int to)
{
	if (g.held && to == g.n - 1 && g.cur != to) {
		if (!grow(&g.walk, g.last_n)) return false;
		memcpy(g.walk.p, g.last.p, g.last_n);
		g.cur = to;
	}
	while (g.cur != to) {
		g.st.walked++;
		const cell *c = g.tape[g.cur > to ? g.cur : g.cur + 1];

		if (!grow(&g.spare, c->x) || !grow(&g.walk, c->x)) return false;
		if (LZ4_decompress_safe((const char *)c->data, (char *)g.spare.p, c->z, (int)c->x) != (int)c->x)
			return false;
		/* Past a state's own end it is nothing, for the longer one beside it */
		{
			const size_t n = g.tape[g.cur]->n;

			if (n < c->x) memset(g.walk.p + n, 0, c->x - n);
		}
		change(g.walk.p, g.spare.p, c->x);
		g.cur += g.cur > to ? -1 : 1;
	}
	return true;
}

bool rw_hold(void)
{
	if (!rw_on() || !g.n || g.held) return g.held;
	if (g.tape[g.n - 1]->frames || g.cut) {
		/* The buffers all home first: this state is not one to leave out */
		settle();
		if (!begin_cell()) return false;
	}
	settle();
	/* With the thread behind, the oldest were left for a later frame */
	trim();
	if (!rw_on() || !grow(&g.walk, g.last_n)) return false;
	memcpy(g.walk.p, g.last.p, g.last_n);
	g.cur = g.n - 1;
	if (!g.undo) {
		if (!grow(&g.undo_state, g.last_n)) return false;
		memcpy(g.undo_state.p, g.last.p, g.last_n);
		g.undo_n = g.last_n;
		g.undo_last = g.now;
	}
	g.held = true;
	return true;
}

/* The last moment before cell i's load or reset, or -1 */
static long before(int i) { return i > 0 && g.tape[i]->cut ? g.tape[i]->at - 1 : -1; }

rw_what rw_index_at(long at)
{
	const int c = g.n ? cell_of(at) : -1;
	int i, k;

	if (c < 0) return RW_NONE;
	/* A cell's last moment is the next one's first */
	for (k = c; k >= 0 && k >= c - 1; k--)
		for (i = 0; i < g.tape[k]->nix; i++)
			if (g.tape[k]->at + g.tape[k]->ix[i].off == at) return g.tape[k]->ix[i].what;
	return c + 1 < g.n && before(c + 1) == at ? g.tape[c + 1]->cut : RW_NONE;
}

long rw_index_from(long at, int dir)
{
	long best = -1;
	int i, k;

	for (i = 0; i < g.n; i++)
		for (k = -1; k < g.tape[i]->nix; k++) {
			const long m = k < 0 ? before(i) : g.tape[i]->at + g.tape[i]->ix[k].off;

			if (m < 0 || (dir < 0 ? m >= at : m <= at)) continue;
			if (best < 0 || (dir < 0 ? m > best : m < best)) best = m;
		}
	return best;
}

long rw_cut_between(long from, long to)
{
	int i;

	for (i = g.n - 1; i > 0; i--) {
		const long m = before(i);

		if (m >= 0 && m < from && m >= to) return m;
	}
	return -1;
}

rw_what rw_cut_after(long at)
{
	int i;

	for (i = 1; i < g.n; i++) if (before(i) >= at) return g.tape[i]->cut;
	return RW_NONE;
}

long rw_first(void) { return g.n ? g.tape[0]->at : 0; }
long rw_last(void) { return g.now; }

bool rw_show(long at, rw_pic *out)
{
	const pic *p = NULL;
	long when = 0;
	int i, k;

	if (!g.held) return false;
	for (i = cell_of(at); i >= 0 && !p; i--)
		for (k = g.tape[i]->npics - 1; k >= 0 && !p; k--)
			if (g.tape[i]->pics[k].data && g.tape[i]->at + g.tape[i]->pics[k].off <= at)
				p = &g.tape[i]->pics[k], when = g.tape[i]->at + p->off;
	for (i = 0; i < g.n && !p; i++)
		for (k = 0; k < g.tape[i]->npics && !p; k++)
			if (g.tape[i]->pics[k].data)
				p = &g.tape[i]->pics[k], when = g.tape[i]->at + p->off;
	if (!p) return false;
	if (p != g.shown_of) {
		const int n = p->w * p->h * p->bpp;

		g.shown_of = NULL;
		if (!grow(&g.shown, (size_t)n) ||
		    LZ4_decompress_safe((const char *)p->data, (char *)g.shown.p, p->z, n) != n)
			return false;
		g.shown_of = p;
	}
	*out = (rw_pic){ p->w, p->h, p->bpp, g.shown.p, when };
	return true;
}

/* The tape's end is cell `c` with `frames` of it, the machine as walked to */
static bool end_at(int c, int frames)
{
	g.last_n = g.tape[c]->n;
	if (!grow(&g.last, g.last_n)) return false;
	memcpy(g.last.p, g.walk.p, g.last_n);
	g.n = c + 1;
	g.now = g.tape[c]->at + frames;
	g.cut = false;
	g.cut_for = RW_NONE;
	g.pic_at = g.now - PIC_EVERY;
	/* The core is let run from here with what is held now, not with what the
	 * cell's next frame had */
	g.shown_of = NULL;
	return true;
}

void rw_follow(long at)
{
	if (!g.held) return;
	if (at < rw_first()) at = rw_first();
	if (at > g.now) at = g.now;
	if (!walk_to(cell_of(at))) g.broke = true;
}

long rw_kept(long at)
{
	if (!g.held) return at;
	if (at < rw_first()) at = rw_first();
	if (at > g.now) at = g.now;
	return g.tape[cell_of(at)]->at;
}

bool rw_land(long at, int *behind)
{
	int c, frames, i;
	bool ok;

	if (!g.held) return false;
	if (at < rw_first()) at = rw_first();
	if (at > g.now) at = g.now;
	c = cell_of(at);
	frames = (int)(at - g.tape[c]->at);
	ok = walk_to(c);
	g.held = false;
	if (!ok || !g.core.put(g.core.ctx, g.walk.p, g.tape[c]->n)) { g.broke = true; return false; }

	if (at < g.now) {
		if (g.undo && c >= g.join) {
			/* Inside what was played since: that is let go of */
			for (i = c + 1; i < g.n; i++) cell_free(g.tape[i]);
			pics_after(g.tape[c], frames);   /* counted below */
			names_after(g.tape[c], frames);
		} else {
			const int upto = g.undo ? g.join : g.n, more = upto - c;
			cell *part = cell_part(g.tape[c], frames);

			if (!part || !grown((void **)&g.fut, &g.capfut, g.nfut + more, sizeof *g.fut)) {
				cell_free(part);
				g.broke = true;
				return false;
			}
			for (i = upto; i < g.n; i++) cell_free(g.tape[i]);
			memmove(g.fut + more, g.fut, (size_t)g.nfut * sizeof *g.fut);
			memcpy(g.fut, g.tape + c, (size_t)more * sizeof *g.fut);
			g.nfut += more;
			g.tape[c] = part;
			g.undo = true;
			g.join = c;
		}
		g.tape[c]->frames = frames;
		g.tape[c]->nin = frames ? g.tape[c]->ends[frames - 1] : 0;
		g.undo_landed = at;
		g.undo_ends = at + (long)(RW_UNDO_SECONDS * g.fps);
		if (g.undo_last > at && g.undo_ends >= g.undo_last) g.undo_ends = g.undo_last - 1;
		if (!end_at(c, frames)) { g.broke = true; return false; }
		/* What is on the tape, counted again: pictures left it by the way */
		g.bytes = 0;
		for (i = 0; i < g.n; i++) g.bytes += cell_bytes(g.tape[i]);
		for (i = 0; i < g.nfut; i++) g.bytes += cell_bytes(g.fut[i]);
	}
	g.play = g.tape[c];
	g.play_at = g.play_end = 0;
	*behind = frames;
	return true;
}

bool rw_began(void)
{
	return g.last_n && g.core.put(g.core.ctx, g.last.p, g.last_n);
}

bool rw_return(void)
{
	g.held = false;
	return rw_began();
}

bool rw_peek(long at, int *behind)
{
	int c;

	if (!g.held) return false;
	if (at < rw_first()) at = rw_first();
	if (at > g.now) at = g.now;
	c = cell_of(at);
	if (!walk_to(c) || !g.core.put(g.core.ctx, g.walk.p, g.tape[c]->n)) { g.broke = true; return false; }
	g.play = g.tape[c];
	g.play_at = g.play_end = 0;
	*behind = (int)(at - g.tape[c]->at);
	return true;
}

/* ---- the practice mark ---- */

/* The names of marks go, from the tape and from what an undo brings back */
static void marks_drop(cell **of, int n)
{
	int i, k;

	for (i = 0; i < n; i++) {
		int left = 0;

		for (k = 0; k < of[i]->nix; k++)
			if (of[i]->ix[k].what != RW_MARK) of[i]->ix[left++] = of[i]->ix[k];
		of[i]->nix = left;
	}
}

bool rw_mark(long at)
{
	if (!g.held || at < rw_first() || at > g.now) return false;
	marks_drop(g.tape, g.n);
	marks_drop(g.fut, g.nfut);
	rw_index(at, RW_MARK);
	return rw_index_at(at) == RW_MARK;
}

bool rw_marked(long *at)
{
	int i, k;

	if (!rw_on()) return false;
	for (i = g.n - 1; i >= 0; i--)
		for (k = g.tape[i]->nix - 1; k >= 0; k--)
			if (g.tape[i]->ix[k].what == RW_MARK) {
				if (at) *at = g.tape[i]->at + g.tape[i]->ix[k].off;
				return true;
			}
	return false;
}

void rw_forget_undo(void)
{
	if (!g.on || g.held) return;
	settle();
	undo_drop();
}

bool rw_land_mark(int *behind)
{
	long at;

	if (!g.held || !rw_marked(&at)) return false;
	/* The hold's own beginning is what an undo is of */
	if (g.undo) {
		if (!grow(&g.undo_state, g.last_n)) return false;
		undo_drop();
		memcpy(g.undo_state.p, g.last.p, g.last_n);
		g.undo_n = g.last_n;
		g.undo_last = g.now;
	}
	if (!rw_land(at, behind)) return false;
	g.undo_ends = at + (long)(RW_UNDO_SECONDS * g.fps);
	return true;
}

void rw_replay(int i)
{
	g.playing = true;
	g.play_at = i ? g.play->ends[i - 1] : 0;
	g.play_end = g.play->ends[i];
}

bool rw_replaying(void) { return g.playing; }
/* Asked more than it was the first time: nothing is pressed */
int16_t rw_replay_input(void) { return g.play_at < g.play_end ? g.play->in[g.play_at++] : 0; }
void rw_replay_end(void) { g.playing = false; }

bool rw_can_undo(void)
{
	return rw_on() && g.undo && g.now <= g.undo_ends;
}

bool rw_undo(void)
{
	int i;

	if (!rw_can_undo()) return false;
	settle();
	g.held = false;
	if (!g.core.put(g.core.ctx, g.undo_state.p, g.undo_n) || !grow(&g.last, g.undo_n) ||
	    !grown((void **)&g.tape, &g.cap, g.join + g.nfut, sizeof *g.tape)) {
		g.broke = true;
		return false;
	}
	memcpy(g.last.p, g.undo_state.p, g.undo_n);
	g.last_n = g.undo_n;
	for (i = g.join; i < g.n; i++) cell_free(g.tape[i]);
	memcpy(g.tape + g.join, g.fut, (size_t)g.nfut * sizeof *g.tape);
	g.n = g.join + g.nfut;
	g.nfut = 0;
	g.undo = false;
	g.cut_for = RW_NONE;
	g.now = g.undo_last;
	g.pic_at = g.now - PIC_EVERY;
	g.shown_of = NULL;
	g.cut = false;
	return true;
}

typedef struct { uint8_t *p; size_t n, cap; bool bad; } sink;

static void put_in(sink *s, const void *p, size_t n)
{
	if (s->bad) return;
	if (s->n + n > s->cap) {
		const size_t cap = (s->n + n) * 3 / 2 + 4096;
		uint8_t *q = realloc(s->p, cap);

		if (!q) { s->bad = true; return; }
		s->p = q;
		s->cap = cap;
	}
	if (n) memcpy(s->p + s->n, p, n);
	s->n += n;
}

/* Before a cell's own bytes, and before them all */
typedef struct { uint32_t frames, nin, z, cut; uint64_t n, x; } cell_head;
typedef struct { uint32_t cells, spare; uint64_t last_n; double fps; } tape_head;

/* In a clip's cells, beside `cut`: cell.jump (a state's .rew has none) */
#define HEAD_JUMP 0x10000u

static void put_cell(sink *s, const cell *c, int frames, uint32_t z, uint32_t cut, uint64_t n, uint64_t x)
{
	const int nin = frames ? c->ends[frames - 1] : 0;
	const cell_head h = { (uint32_t)frames, (uint32_t)nin, z, cut, n, x };

	put_in(s, &h, sizeof h);
	put_in(s, c->ends, (size_t)frames * sizeof *c->ends);
	put_in(s, c->in, (size_t)nin * sizeof *c->in);
}

static uint8_t *pack(double seconds, bool jumps, size_t *n)
{
	sink s = { 0 };
	tape_head th;
	int from, i;

	if (!rw_on() || !g.n) return NULL;
	/* Held, its newest cell is the machine as the hold began already */
	if (g.tape[g.n - 1]->frames || (g.cut && !g.held)) {
		settle();
		if (!begin_cell()) return NULL;
	}
	settle();
	if (!rw_on()) return NULL;
	for (from = g.n - 1; from > 0 && g.tape[from]->at > g.now - (long)(seconds * g.fps); from--) ;
	if (from == g.n - 1) return NULL;
	th = (tape_head){ (uint32_t)(g.n - from), 0, g.last_n, g.fps };
	put_in(&s, &th, sizeof th);
	put_in(&s, g.last.p, g.last_n);
	for (i = from; i < g.n; i++) {
		const cell *c = g.tape[i];
		/* Nothing is before the first: what it changed is not wanted */
		const uint32_t z = i > from ? (uint32_t)c->z : 0;

		put_cell(&s, c, c->frames, z, (uint32_t)c->cut | (jumps && c->jump ? HEAD_JUMP : 0), c->n, c->x);
		put_in(&s, c->data, z);
	}
	if (s.bad) {
		free(s.p);
		return NULL;
	}
	*n = s.n;
	return s.p;
}

uint8_t *rw_pack(double seconds, size_t *n) { return pack(seconds, false, n); }
uint8_t *rw_pack_clip(double seconds, size_t *n) { return pack(seconds, true, n); }

static bool take_out(const uint8_t **p, size_t *left, void *to, size_t n)
{
	if (n > *left) return false;
	if (n) memcpy(to, *p, n);
	*p += n;
	*left -= n;
	return true;
}

bool rw_unpack(const uint8_t *p, size_t left)
{
	tape_head th;
	long at = 0;
	uint32_t i, k;

	if (!rw_on() || g.n || !take_out(&p, &left, &th, sizeof th)) return false;
	if (!th.cells || th.cells > (1u << 20) || !th.last_n || th.last_n > left || !grow(&g.last, th.last_n) ||
	    !grown((void **)&g.tape, &g.cap, (int)th.cells + 1, sizeof *g.tape))
		return false;
	(void)take_out(&p, &left, g.last.p, th.last_n);
	for (i = 0; i < th.cells; i++) {
		cell_head h;
		cell *c;
		int was = 0;

		if (!take_out(&p, &left, &h, sizeof h) || h.frames > (1u << 20) || h.nin > (1u << 24) || h.z > left ||
		    h.x > LZ4_MAX_INPUT_SIZE || h.n > h.x || (i && !h.z) || !(c = calloc(1, sizeof *c)))
			goto no;
		g.tape[g.n++] = c;
		*c = (cell){ .at = at, .cut = (rw_what)(h.cut & 0xffffu), .jump = h.cut & HEAD_JUMP, .n = h.n, .x = h.x, .z = (int)h.z, .ready = true,
		             .frames = (int)h.frames, .nin = (int)h.nin, .bare = h.frames > 1 };
		if (!(c->data = malloc(h.z + 1u)) ||
		    !grown((void **)&c->ends, &c->cends, c->frames + 1, sizeof *c->ends) ||
		    !grown((void **)&c->in, &c->cin, c->nin + 1, sizeof *c->in) ||
		    !take_out(&p, &left, c->ends, (size_t)c->frames * sizeof *c->ends) ||
		    !take_out(&p, &left, c->in, (size_t)c->nin * sizeof *c->in) ||
		    !take_out(&p, &left, c->data, h.z))
			goto no;
		for (k = 0; k < h.frames; k++) {
			if (c->ends[k] < was || c->ends[k] > c->nin) goto no;
			was = c->ends[k];
		}
		g.bytes += h.z;
		at += c->frames;
	}
	if (g.tape[g.n - 1]->frames || g.tape[g.n - 1]->n != th.last_n) goto no;
	g.last_n = th.last_n;
	if (g.st.state < g.last_n) g.st.state = g.last_n;
	g.now = at;
	g.pic_at = at - PIC_EVERY;
	return true;           /* and the next frame begins with a state of its own */
no:
	while (g.n) cell_free(g.tape[--g.n]);
	g.last_n = 0;
	g.bytes = 0;
	return false;
}

long rw_piece(const uint8_t *p, size_t left)
{
	tape_head th;
	long n = 0;
	uint32_t i;

	if (!take_out(&p, &left, &th, sizeof th) || th.last_n > left) return 0;
	p += th.last_n;
	left -= th.last_n;
	for (i = 0; i < th.cells; i++) {
		cell_head h;
		size_t body;

		if (!take_out(&p, &left, &h, sizeof h)) return 0;
		body = (size_t)h.frames * sizeof(int) + (size_t)h.nin * sizeof(int16_t) + h.z;
		if (body > left) return 0;
		p += body;
		left -= body;
		n += (long)h.frames;
	}
	return n;
}

uint8_t *rw_cut_out(long from, long to, size_t *n)
{
	const size_t sn = g.on ? g.core.size(g.core.ctx) : 0;
	uint8_t *now = NULL, *z = NULL;
	sink s = { 0 };
	int a, b, i, zn = 0;
	size_t x;
	tape_head th;

	if (!g.held || !sn || from >= to || from < rw_first() || to > g.now) return NULL;
	a = cell_of(from);
	b = cell_of(to - 1);
	if (!walk_to(b)) return NULL;
	x = sn > g.tape[b]->n ? sn : g.tape[b]->n;
	/* The machine as it stands, at `to`, and its change from cell b's */
	if (!(now = calloc(1, x)) || !g.core.take(g.core.ctx, now, sn) || !grow(&g.spare, x) ||
	    !(z = malloc((size_t)LZ4_compressBound((int)x))))
		goto no;
	memset(g.spare.p, 0, x);
	memcpy(g.spare.p, g.walk.p, g.tape[b]->n);
	change(g.spare.p, now, x);
	if ((zn = LZ4_compress_default((const char *)g.spare.p, (char *)z, (int)x, LZ4_compressBound((int)x))) <= 0) goto no;
	th = (tape_head){ (uint32_t)(b - a + 2), 0, sn, g.fps };
	put_in(&s, &th, sizeof th);
	put_in(&s, now, sn);
	for (i = a; i <= b; i++) {
		const cell *c = g.tape[i];
		const uint32_t cz = i > a ? (uint32_t)c->z : 0;

		put_cell(&s, c, i == b ? (int)(to - c->at) : c->frames, cz, (uint32_t)c->cut | (c->jump ? HEAD_JUMP : 0), c->n, c->x);
		put_in(&s, c->data, cz);
	}
	{
		const cell_head h = { 0, 0, (uint32_t)zn, 0, sn, x };

		put_in(&s, &h, sizeof h);
		put_in(&s, z, (size_t)zn);
	}
no:
	free(now);
	free(z);
	if (s.bad || !s.n) {
		free(s.p);
		return NULL;
	}
	*n = s.n;
	return s.p;
}

/* A cell of a thinner tape as it comes together: the state it begins with is
 * known by its change from the one before, `chg` */
typedef struct {
	bool     on;
	uint32_t cut;
	uint64_t n;
	block    chg;
	sink     ends, in;
	uint32_t frames;
} thin;

static bool thin_out(sink *s, thin *t, uint64_t before, bool first, block *z)
{
	const uint64_t x = t->n > before ? t->n : before;
	int zn = 0;

	if (!first) {
		if (!grow(z, (size_t)LZ4_compressBound((int)x))) return false;
		zn = LZ4_compress_default((const char *)t->chg.p, (char *)z->p, (int)x, (int)z->cap);
		if (zn <= 0) return false;
	}
	{
		const cell_head h = { t->frames, (uint32_t)(t->in.n / sizeof(int16_t)), (uint32_t)zn, t->cut, t->n, x };

		put_in(s, &h, sizeof h);
	}
	put_in(s, t->ends.p, t->ends.n);
	put_in(s, t->in.p, t->in.n);
	put_in(s, z->p, (size_t)zn);
	t->frames = 0;
	t->ends.n = t->in.n = 0;
	return !s->bad;
}

uint8_t *rw_thin(const uint8_t *p, size_t left, double every, size_t *n)
{
	tape_head th;
	sink s = { 0 };
	thin t = { 0 };
	block acc = { 0 }, one = { 0 }, z = { 0 };
	uint64_t before = 0, most = 0;
	uint32_t i, k, out = 0;
	const uint8_t *q;
	size_t ql;
	bool ok = false;

	if (!take_out(&p, &left, &th, sizeof th) || !th.cells || th.last_n > left) return NULL;
	put_in(&s, &th, sizeof th);
	put_in(&s, p, th.last_n);
	p += th.last_n;
	left -= th.last_n;
	/* The longest change, for every block at once */
	for (q = p, ql = left, i = 0; i < th.cells; i++) {
		cell_head h;
		size_t body;

		if (!take_out(&q, &ql, &h, sizeof h) || h.x > LZ4_MAX_INPUT_SIZE || h.n > h.x) goto done;
		body = (size_t)h.frames * sizeof(int) + (size_t)h.nin * sizeof(int16_t) + h.z;
		if (body > ql) goto done;
		q += body;
		ql -= body;
		if (h.x > most) most = h.x;
	}
	if (!grow(&acc, most) || !grow(&one, most) || !grow(&t.chg, most)) goto done;
	memset(acc.p, 0, most);
	memset(t.chg.p, 0, most);
	for (i = 0; i < th.cells; i++) {
		cell_head h;
		const uint8_t *ends, *in;
		uint32_t base;

		(void)take_out(&p, &left, &h, sizeof h);
		ends = p;
		in = ends + (size_t)h.frames * sizeof(int);
		if (i) {
			if (LZ4_decompress_safe((const char *)in + (size_t)h.nin * sizeof(int16_t), (char *)one.p, (int)h.z, (int)h.x) != (int)h.x) goto done;
			change(acc.p, one.p, h.x);
		}
		/* Never through a cut: the frames before one do not lead past it */
		if (!t.on || h.cut || t.frames >= every * th.fps || i + 1 == th.cells) {
			if (t.on && t.frames) {
				if (!thin_out(&s, &t, before, !out, &z)) goto done;
				before = t.n;
				out++;
				memcpy(t.chg.p, acc.p, most);
				t.cut = 0;
			} else {
				change(t.chg.p, acc.p, most);   /* one with no frame is none */
			}
			memset(acc.p, 0, most);
			t.on = true;
			t.cut |= h.cut;
			t.n = h.n;
		}
		base = (uint32_t)(t.in.n / sizeof(int16_t));
		for (k = 0; k < h.frames; k++) {
			int e;

			memcpy(&e, ends + (size_t)k * sizeof e, sizeof e);
			e += (int)base;
			put_in(&t.ends, &e, sizeof e);
		}
		put_in(&t.in, in, (size_t)h.nin * sizeof(int16_t));
		t.frames += h.frames;
		p = in + (size_t)h.nin * sizeof(int16_t) + h.z;
		left -= (size_t)(p - ends);
	}
	if (t.ends.bad || t.in.bad || t.frames || !out || !thin_out(&s, &t, before, false, &z)) goto done;
	th.cells = out + 1;
	memcpy(s.p, &th, sizeof th);
	ok = true;
done:
	free(acc.p);
	free(one.p);
	free(z.p);
	free(t.chg.p);
	free(t.ends.p);
	free(t.in.p);
	if (!ok) {
		free(s.p);
		return NULL;
	}
	*n = s.n;
	return s.p;
}

bool rw_peek_to(long at, int *behind)
{
	int c;

	if (!g.held || !g.n || at <= rw_first() || at > g.now) return false;
	c = cell_of(at - 1);
	if (!walk_to(c) || !g.core.put(g.core.ctx, g.walk.p, g.tape[c]->n)) { g.broke = true; return false; }
	g.play = g.tape[c];
	g.play_at = g.play_end = 0;
	*behind = (int)(at - g.tape[c]->at);
	return true;
}

long rw_bare(long at)
{
	int c;

	if (!g.held || !g.n) return -1;
	c = cell_of(at);
	/* Its own first moment is the end of the one before */
	if (c > 0 && at == g.tape[c]->at) c--;
	return g.tape[c]->bare ? g.tape[c]->at + 1 : -1;
}

static void paste(int i, long at, const void *px, int w, int h, size_t pitch, int bpp)
{
	cell *c = g.tape[i];
	pic p = { .off = (int)(at - c->at), .w = w, .h = h, .bpp = bpp };
	uint8_t *b;
	int y, k;

	settle();
	c->bare = false;
	for (k = c->npics; k > 0 && c->pics[k - 1].off > p.off; k--) ;
	if (!px || w <= 0 || h <= 0 || g.bytes > g.room || (k > 0 && c->pics[k - 1].off == p.off)) return;
	if (!(b = malloc((size_t)w * (size_t)h * (size_t)bpp))) return;
	for (y = 0; y < h; y++) memcpy(b + (size_t)y * (size_t)(w * bpp), (const uint8_t *)px + (size_t)y * pitch, (size_t)(w * bpp));
	g.shown_of = NULL;             /* the list may move */
	if (grown((void **)&c->pics, &c->cpics, c->npics + 1, sizeof *c->pics) && pack_pic(&p, b)) {
		memmove(c->pics + k + 1, c->pics + k, (size_t)(c->npics++ - k) * sizeof *c->pics);
		c->pics[k] = p;
		g.bytes += (size_t)p.z;
	}
	free(b);
}

bool rw_cell(long at, int *frames)
{
	int i;

	*frames = 0;
	if (!g.held) return false;
	for (i = 0; i < g.n && !(g.tape[i]->at == at && g.tape[i]->frames); i++) ;
	if (i == g.n) return false;
	if (!walk_to(i) || !g.core.put(g.core.ctx, g.walk.p, g.tape[i]->n)) { g.broke = true; return false; }
	g.play = g.tape[i];
	g.play_at = g.play_end = 0;
	*frames = g.tape[i]->frames;
	return true;
}

void rw_picture(long at, const void *px, int w, int h, size_t pitch, int bpp)
{
	/* The end of a cell is its own, not the next one's start */
	paste(cell_of(at - 1), at, px, w, h, pitch, bpp);
}

void rw_paste(long at, const void *px, int w, int h, size_t pitch, int bpp)
{
	paste(cell_of(at), at, px, w, h, pitch, bpp);
}

void rw_figures(rw_stats *out)
{
	if (g.on) settle();
	*out = g.st;
	out->cells = g.n;
	out->moments = g.n ? g.now - g.tape[0]->at : 0;
	out->bytes = g.bytes;
	out->take_ms = g.st.states ? g.take_sum / (double)g.st.states : 0.0;
	out->pack_ms = g.packed ? g.pack_sum / (double)g.packed : 0.0;
}
