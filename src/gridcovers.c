/* SPDX-License-Identifier: GPL-3.0-only */
/* The Grid's covers at a cell's size: see gridcovers.h */
#include "gridcovers.h"

#include "albumgrid.h"
#include "apps_screen.h"
#include "card2_shelf.h"
#include "card2grey.h"
#include "cartlabel.h"
#include "gridrule.h"
#include "look.h"
#include "panel.h"
#include "shelf_draw.h"
#include "shelfbuild.h"
#include "shots_screen.h"
#include "snapshelf.h"
#include "theme.h"

#include <stdlib.h>
#include <string.h>

/* Asked for at a time: more than two workers take in a frame, and few enough
 * that the ones a turn leaves behind are taken back unread */
#define ASKS 12
/* The shelf's own pictures kept round the cursor: what the cover row shows of
 * its neighbors (games_half) */
#define FULL_HALF 3

typedef unsigned long long key64;

typedef struct {
	key64        key;           /* the game; 0, an empty place */
	int          id;            /* its ask's, texload's idx: another each ask of another picture */
	SDL_Texture *tex;
	int          w, h;
	float        cb;
	gg_art       art;
	/* What it was made as, and what its ask under way is for */
	unsigned     gen, ask_gen;
	int          cw, ch, ask_cw, ask_ch;
	int          look;          /* a card's theme and look; -1 for a picture */
	bool         grey, ask_grey, none;
	size_t       bytes;
	unsigned     used;          /* the tend that last wanted it */
	int          next;          /* in its bucket, -1 the last */
} cell;

#define BUCKETS 1024
static struct {
	cell    *c;
	int      n, cap, bucket[BUCKETS];
	bool     ready;
	int      ids;
	unsigned tend;
	size_t   bytes, most;
	/* The window's last way, for the rows ahead */
	int      top, dir;
	const void *shelf;
	/* What the last tend looked at, and that it found nothing to ask for:
	 * the next frame of the same looks at no game again */
	struct { const void *items; uint32_t opened; unsigned gen, loads; int n, top, dir, cw, ch, look, focus; bool near; } at;
	bool     all;
	/* A shelf's grid as it would open (gridcovers_ahead) */
	struct { const void *items; int n, cursor, zoom; gg_motion m; } open;
} G;

static int bucket_of(key64 k) { return (int)((k ^ (k >> 32)) % BUCKETS); }

static void begin(void)
{
	if (G.ready) return;
	for (int b = 0; b < BUCKETS; b++) G.bucket[b] = -1;
	G.ready = true;
}

static cell *find(key64 k)
{
	begin();
	for (int i = G.bucket[bucket_of(k)]; i >= 0; i = G.c[i].next)
		if (G.c[i].key == k) return &G.c[i];
	return NULL;
}

static void unlink_cell(int i)
{
	int *at = &G.bucket[bucket_of(G.c[i].key)];

	while (*at != i) at = &G.c[*at].next;
	*at = G.c[i].next;
}

static void let_picture(cell *c)
{
	/* a card's ground is its texture and its art's too: once */
	gg_art_free(&c->art);
	if (c->tex) SDL_DestroyTexture(c->tex);
	c->tex = NULL;
	G.bytes -= c->bytes;
	c->bytes = 0;
}

static int by_id(int id)
{
	for (int i = 0; i < G.n; i++)
		if (G.c[i].id == id) return i;
	return -1;
}

/* Place `i` empty again, the last one moved into it */
static void let_go(int i)
{
	let_picture(&G.c[i]);
	unlink_cell(i);
	if (i != --G.n) {
		unlink_cell(G.n);
		G.c[i] = G.c[G.n];
		G.c[i].next = G.bucket[bucket_of(G.c[i].key)];
		G.bucket[bucket_of(G.c[i].key)] = i;
	}
}

static cell *add(key64 k)
{
	cell *c;

	if (G.n == G.cap) {
		const int cap = G.cap ? 2 * G.cap : 128;
		cell *more = realloc(G.c, (size_t)cap * sizeof *more);

		if (!more) return NULL;
		G.c = more;
		G.cap = cap;
	}
	c = &G.c[G.n];
	*c = (cell){ .key = k, .look = -1, .next = G.bucket[bucket_of(k)] };
	G.bucket[bucket_of(k)] = G.n++;
	return c;
}

static key64 mix(key64 h, const char *s)
{
	for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ull;
	return (h ^ 0xff) * 1099511628211ull;   /* where one name ends */
}

/* Entry i of shelf `s`, its key: 0 for one the shelf's own textures draw */
static key64 key_of(app *a, int s, int i)
{
	const sysview *v = &a->view[s];
	const game_entry *g;
	const system_cfg *sc;
	char own[LIB_PATH * 2];
	int o;
	key64 h;

	if (i < 0 || i >= v->list.count) return 0;
	g = sv_game(v, i);
	o = shelf_owner(a, s, i);
	sc = &a->sys.systems[o];
	if (g->folder || is_apps(sc) || own_cover_path(a, o, g, theme_index(), own, sizeof own)) return 0;
	h = mix(mix(mix(14695981039346656037ull, game_roms_root(sc, g)), game_folder(sc, g)), g->file);
	return h ? h : 1;
}

static int card_look(void) { return theme_index() * 4096 + look_id(); }

/* Near enough the size of the cell it is for: a hair larger is the draw's to
 * make, and one much larger is memory */
static bool fits(int made, int now) { return now <= made + made / 32 + 1 && 2 * now >= made; }

static bool current(const cell *c, int cw, int ch, bool grey)
{
	return c->tex && c->gen == snapshelf_media_gen() && c->grey == grey && fits(c->cw, cw) &&
	       fits(c->ch, ch) && (c->look < 0 || c->look == card_look());
}

/* No worker could make it from what the card has: the shelf's own way does */
static bool failed(const cell *c) { return c && c->none && c->ask_gen == snapshelf_media_gen(); }

bool gridcovers_on(const app *a, int s)
{
	return texload_running() && !is_mp4(&a->sys.systems[s]) && !is_apps(&a->sys.systems[s]) &&
	       !(g_recents_screen && s == shelf_recents_at(a));
}

SDL_Texture *gridcovers_peek(void *ctx, int i, int *w, int *h, float *cb)
{
	app *a = ctx;
	const key64 k = key_of(a, a->sys_cursor, i);
	const sysview *v = &a->view[a->sys_cursor];
	const cell *c = k ? find(k) : NULL;

	if (c && c->tex) {
		*w = c->w;
		*h = c->h;
		if (cb) *cb = c->cb;
		return c->tex;
	}
	if ((k && !failed(c)) || i < 0 || i >= v->list.count || !v->tex || !v->tex[i]) return NULL;
	*w = v->tw[i];
	*h = v->th[i];
	if (cb) *cb = v->cb[i];
	return v->tex[i];
}

SDL_Texture *gridcovers_tex(void *ctx, int i, int *w, int *h, float *cb)
{
	app *a = ctx;
	const key64 k = key_of(a, a->sys_cursor, i);
	const cell *c = k ? find(k) : NULL;
	SDL_Texture *t;

	/* an entry of another kind, or a card no worker could make */
	if (!k || failed(c)) return game_get_tex(a, i, w, h, cb);
	if ((t = gridcovers_peek(ctx, i, w, h, cb))) return t;
	/* the shelf's own, while it is in hand from another view */
	{
		const sysview *v = &a->view[a->sys_cursor];

		if (v->tex && v->tex[i]) {
			*w = v->tw[i];
			*h = v->th[i];
			if (cb) *cb = v->cb[i];
			return v->tex[i];
		}
	}
	*w = *h = 0;
	if (cb) *cb = 1.0f;
	return NULL;
}

gg_art *gridcovers_art(void *ctx, int i)
{
	app *a = ctx;
	sysview *v = &a->view[a->sys_cursor];
	const key64 k = key_of(a, a->sys_cursor, i);
	cell *c = k ? find(k) : NULL;

	if (c && c->tex) return &c->art;
	if (i < 0 || i >= v->list.count || !v->tex) return NULL;
	return gg_art_of(&v->gart, i, v->tex[i], gg_key(sv_game(v, i)->file));
}

static size_t tex_bytes(SDL_Texture *t)
{
	int w = 0, h = 0;

	return t && !SDL_QueryTexture(t, NULL, NULL, &w, &h) ? (size_t)w * (size_t)h * 4 : 0;
}

/* Its bytes counted again: the name's card is made by the draw */
static void weigh(cell *c)
{
	const size_t now = tex_bytes(c->tex) + (c->art.blur == c->tex ? 0 : tex_bytes(c->art.blur)) +
	                   tex_bytes(c->art.card);

	G.bytes += now - c->bytes;
	c->bytes = now;
	if (G.bytes > G.most) G.most = G.bytes;
}

/* Entry i asked of the workers for a cell of `cw` x `ch` */
static void ask(app *a, int s, int i, key64 k, int cw, int ch)
{
	const game_entry *g = sv_game(&a->view[s], i);
	const int o = shelf_owner(a, s, i);
	const bool grey = card2_shelf_grey(g);
	const unsigned gen = snapshelf_media_gen();
	char art[LIB_PATH * 3], es[LIB_PATH * 3];
	ui_card_order card;
	cell *c = find(k);

	if (!c && !(c = add(k))) return;
	c->used = G.tend;
	/* Asked as another picture before: that one is not taken when it comes */
	if (!c->id || c->ask_gen != gen || c->ask_cw != cw || c->ask_ch != ch || c->ask_grey != grey) {
		c->id = ++G.ids;
		c->ask_gen = gen;
		c->ask_cw = cw;
		c->ask_ch = ch;
		c->ask_grey = grey;
	}
	game_cover_order(a, o, g, art, sizeof art, es, sizeof es, &card);
	texload_want_cell(GRIDCOVERS_SYS, c->id, art, es, &card, cw, ch);
}

/* The shelf's own pictures of the focused game and its neighbors, the
 * focused one read first; the others of its kind let go */
static bool full_near(app *a, sysview *v, bool want)
{
	const int n = v->list.count;
	bool all = true;

	for (int i = 0; i < n; i++) {
		int d = abs(i - v->cursor);

		if (d > n / 2) d = n - d;
		if (!v->tex[i] || d <= FULL_HALF || !key_of(a, a->sys_cursor, i)) continue;
		SDL_DestroyTexture(v->tex[i]);
		v->tex[i] = NULL;
		gg_drop(&v->gart, i);
	}
	for (int d = FULL_HALF; want && d >= 0; d--)
		for (int side = -1; side <= (d ? 1 : -1); side += 2) {
			const int i = ((v->cursor + side * d) % n + n) % n;
			int w, h;

			if (!game_card_wanted(v, i) || !key_of(a, a->sys_cursor, i)) continue;
			all = false;
			game_get_tex(a, i, &w, &h, NULL);
		}
	return all;
}

/* The longest unused let go until what is held fits */
static void fit_room(size_t room)
{
	while (G.bytes > room) {
		int old = -1;

		for (int i = 0; i < G.n; i++)
			if (G.c[i].used != G.tend && (old < 0 || G.tend - G.c[i].used > G.tend - G.c[old].used)) old = i;
		if (old < 0) return;
		let_go(old);
	}
}

/* gridcovers_tend for the grid as `m` has it */
static void tend(app *a, sysview *v, const gg_motion *m, bool still, bool near)
{
	const int cols = gg_cols(m), win = gg_rows(m), s = a->sys_cursor, n = v->list.count;
	const int top = (int)lroundf(m->top_to), drawn = (int)floorf(m->top_drawn);
	struct { int i; key64 k; } want[ASKS];
	int nwant = 0, cw, ch, row, rows = 0;
	size_t held = 0, each;
	bool short_of = false, full;
	gg_walk w;

	if (cols <= 0 || n <= 0 || !v->tex || !m->set) return;
	begin();
	if (G.shelf != v) { G.shelf = v; G.top = top; G.dir = 0; }
	if (top != G.top) G.dir = top > G.top ? 1 : -1;
	if (still) G.dir = 0;
	G.top = top;
	gg_cell(m, &cw, &ch);
	if (G.all && G.at.items == v->list.items && G.at.opened == m->opened && G.at.gen == snapshelf_media_gen() &&
	    G.at.loads == texload_gen() && G.at.n == n && G.at.top == top && G.at.dir == G.dir && G.at.cw == cw &&
	    G.at.ch == ch && G.at.look == card_look() && G.at.focus == (still ? v->cursor : -1) && G.at.near == near)
		return;
	G.at.items = v->list.items;
	G.at.opened = m->opened;
	G.at.gen = snapshelf_media_gen();
	/* a shelf sorted in place is the same list, other games in its rows */
	G.at.loads = texload_gen();
	G.at.n = n;
	G.at.top = top;
	G.at.dir = G.dir;
	G.at.cw = cw;
	G.at.ch = ch;
	G.at.look = card_look();
	G.at.focus = still ? v->cursor : -1;
	G.at.near = near;
	G.tend++;
	each = (size_t)cw * (size_t)ch * 4;

	/* what the glide still shows stays, wherever it goes */
	for (int i = drawn * cols; i < (drawn + win + 1) * cols && i < n; i++) {
		const key64 k = i >= 0 ? key_of(a, s, i) : 0;
		cell *c = k ? find(k) : NULL;

		if (c) c->used = G.tend;
	}
	w = gg_walk_from(top, win, (n + cols - 1) / cols, G.dir);
	while (held < GRIDCOVERS_BYTES && (row = gg_walk_next(&w)) >= 0) {
		/* past a page, only with everything nearer in hand */
		if (rows++ == 3 * win && (near || (still && nwant))) break;
		for (int i = row * cols; i < (row + 1) * cols && i < n; i++) {
			const key64 k = key_of(a, s, i);
			cell *c = k ? find(k) : NULL;

			if (!k) {
				/* the shelf's own way, its window and a page either side */
				if (nwant < ASKS && game_card_wanted(v, i) && gg_row_kept(row, top, win, w.nrows)) {
					want[nwant].i = i;
					want[nwant++].k = 0;
				}
				continue;
			}
			if (c) {
				c->used = G.tend;
				if (c->tex) weigh(c);
			}
			held += c && c->tex ? c->bytes : each;
			if (failed(c) || (c && current(c, cw, ch, card2_shelf_grey(sv_game(v, i))))) continue;
			if (rows <= win) short_of = true;
			if (nwant < ASKS) { want[nwant].i = i; want[nwant++].k = k; }
		}
		if (nwant == ASKS) break;
	}
	fit_room(GRIDCOVERS_BYTES);
	/* Taken back and asked again in this frame's order, the soonest last:
	 * the workers take the newest ask first */
	texload_unwant(GRIDCOVERS_SYS);
	full = full_near(a, v, still && !short_of);
	G.all = !nwant && (full || !still);
	for (int k = nwant - 1; k >= 0; k--) {
		int tw, th;

		if (!want[k].k) game_get_tex(a, want[k].i, &tw, &th, NULL);
		else if (full || short_of || !still) ask(a, s, want[k].i, want[k].k, cw, ch);
	}
}

void gridcovers_tend(app *a, sysview *v, bool still, bool near)
{
	tend(a, v, &v->gm, still, near);
}

void gridcovers_ahead(app *a)
{
	const int s = a->sys_cursor;
	sysview *v = &a->view[s];
	const int n = v->list.count, zoom = shots_shelf(a, s) ? 0 : a->grid_zoom - ALB_ZOOM_SHIPS;

	if (!v->grid || !n || !gridcovers_on(a, s)) return;
	if (v->gm.set && v->gm.count == n && v->gm.cursor == v->cursor) {
		tend(a, v, &v->gm, false, true);
		return;
	}
	if (G.open.items != v->list.items || G.open.n != n || G.open.cursor != v->cursor || G.open.zoom != zoom) {
		G.open.items = v->list.items;
		G.open.n = n;
		G.open.cursor = v->cursor;
		G.open.zoom = zoom;
		gg_open(&G.open.m, grid_shape_load(a, s), zoom, v->cursor, n);
		G.open.m.top_drawn = G.open.m.top_to;
	}
	tend(a, v, &G.open.m, false, true);
}

bool gridcovers_put(app *a, texload_got *g)
{
	cell *c;
	SDL_Surface *surf = g->surf;
	int i;

	if (g->sys != GRIDCOVERS_SYS) return false;
	if ((i = by_id(g->idx)) < 0 || !surf) {
		/* No file and no card: the shelf's own way makes it on the frame */
		if (i >= 0) { let_picture(&G.c[i]); G.c[i].none = true; }
		if (surf) SDL_FreeSurface(surf);
		return true;
	}
	/* Its room first: a frame can bring many */
	let_picture(&G.c[i]);
	fit_room(GRIDCOVERS_BYTES - (size_t)surf->pitch * (size_t)surf->h);
	if ((i = by_id(g->idx)) < 0) {
		/* asked for a row that is far off now */
		SDL_FreeSurface(surf);
		return true;
	}
	c = &G.c[i];
	c->none = false;
	if (c->ask_grey) card2_grey_surface(surf);
	c->tex = SDL_CreateTextureFromSurface(a->r, surf);
	cart_label_sharp(c->tex, surf);
	if (c->tex) {
		const float rel = (float)surf->w / surf->h / ((float)c->ask_cw / c->ask_ch);

		c->w = surf->w;
		c->h = surf->h;
		c->cb = g->card ? 1.0f : content_bottom(surf);
		c->cw = c->ask_cw;
		c->ch = c->ask_ch;
		c->gen = c->ask_gen;
		c->grey = c->ask_grey;
		c->look = g->card ? card_look() : -1;
		if (g->card) {
			c->art = (gg_art){ .of = c->tex, .blur = c->tex, .generated = true };
			SDL_SetTextureScaleMode(c->tex, SDL_ScaleModeLinear);
			SDL_SetTextureBlendMode(c->tex, SDL_BLENDMODE_NONE);
		} else {
			/* its colors behind it only where some of the cell shows */
			gg_art_make(&c->art, a->r, c->tex, 0, surf, false,
			            c->cb < 1 || rel <= 1 / GG_NEAR || rel >= GG_NEAR);
		}
		weigh(c);
	}
	SDL_FreeSurface(surf);
	return true;
}

void gridcovers_changed_one(app *a, int s, int i)
{
	const key64 k = key_of(a, s, i);
	cell *c = k ? find(k) : NULL;

	if (c) c->gen--;
	G.all = false;
}

void gridcovers_rest(app *a, const sysview *v)
{
	texload_unwant(GRIDCOVERS_SYS);
	G.all = false;
	G.tend++;
	if (v && v->grid && v->gm.set) {
		const int cols = gg_cols(&v->gm), top = (int)lroundf(v->gm.top_to);

		for (int i = top * cols; i < (top + gg_rows(&v->gm)) * cols && i < v->list.count; i++) {
			const key64 k = key_of(a, a->sys_cursor, i);
			cell *c = k ? find(k) : NULL;

			if (c) c->used = G.tend;
		}
	}
	for (int i = G.n - 1; i >= 0; i--)
		if (G.c[i].used != G.tend) let_go(i);
}

void gridcovers_free(void)
{
	for (int i = 0; i < G.n; i++) let_picture(&G.c[i]);
	free(G.c);
	G.c = NULL;
	G.n = G.cap = 0;
	G.ready = G.all = false;
	G.open.items = NULL;
}

size_t gridcovers_bytes(size_t *most)
{
	if (most) *most = G.most;
	return G.bytes;
}
