/* SPDX-License-Identifier: GPL-3.0-only */
/* The grid's rule, pure: see gridrule.h. tools/gridrule-check.c holds it. */
#include "gridrule.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int group_of(float a)
{
	return a < GG_PORTRAIT_UNDER ? 0 : a <= GG_SQUARE_TO ? 1 : 2;
}

static int by_value(const void *x, const void *y)
{
	float a = *(const float *)x, b = *(const float *)y;

	return a < b ? -1 : a > b;
}

float gg_shape(const float *art, int n, int cutouts)
{
	float in[256];
	int count[3] = { 0, 0, 0 }, m, g, k;

	if (n <= 0) return cutouts > 0 ? GG_SHAPE_CUTOUTS : GG_SHAPE_NONE;
	if (n > 256) n = 256;
	for (k = 0; k < n; k++) count[group_of(art[k])]++;
	for (g = 0; g < 3; g++) {
		if (count[g] * 2 < n) continue;
		for (m = 0, k = 0; k < n; k++)
			if (group_of(art[k]) == g) in[m++] = art[k];
		qsort(in, (size_t)m, sizeof *in, by_value);
		return fminf(2.0f, fmaxf(.5f, in[m / 2]));
	}
	return 1.0f;
}

gg_geom gg_layout(int left, int top, int w, int h, int rows, float shape, int gap, int least)
{
	float chmax, best = 1e9f, cw, ch;
	int pick = 0, c;
	gg_geom g;

	if (rows < GG_ROWS) rows = GG_ROWS;
	if (rows > GG_ROWS_MAX) rows = GG_ROWS_MAX;
	chmax = (float)(h - (rows - 1) * gap) / rows;
	if (shape <= 0) shape = GG_SHAPE_NONE;
	for (c = 2; c <= 9; c++) {
		float off;

		cw = (float)(w - (c - 1) * gap) / c;
		ch = fminf(cw / shape, chmax);
		off = fabsf(logf(cw / ch / shape));
		if (rows * c < least) continue;
		if (cw / ch <= shape * GG_NEAR) { pick = c; break; }
		if (off < best) { best = off; pick = c; }
	}
	cw = (float)(w - (pick - 1) * gap) / pick;
	ch = fminf(cw / shape, chmax);
	g = (gg_geom){ left, top, pick, rows, (int)floorf(cw), (int)floorf(ch), gap };
	g.y = top + (h - (rows * g.ch + (rows - 1) * gap)) / 2;
	return g;
}

int gg_page(int cursor, int n, int page, int dir, bool fresh)
{
	if (n <= 0) return 0;
	if (cursor < 0) cursor = 0;
	if (cursor > n - 1) cursor = n - 1;
	if (page < 1) page = 1;
	if (dir > 0) return cursor >= n - 1 ? (fresh ? 0 : cursor) : cursor + page < n ? cursor + page : n - 1;
	if (dir < 0) return cursor <= 0 ? (fresh ? n - 1 : cursor) : cursor - page >= 0 ? cursor - page : 0;
	return cursor;
}

static int round_row(int row, int nrows)
{
	return (row % nrows + nrows) % nrows;
}

/* How far round the ends the rows are kept, before the window and after it:
 * a page (`win` rows), and one more round an end the window is at, since
 * only there a press comes round, and its glide in shows a sliver of the row
 * past the page it lands on */
static void reach(int top, int win, int nrows, int *before, int *after)
{
	/* The smallest cover size already holds up to four rows. Keep one
	 * neighbouring row in each direction instead of caching three pages. */
	if (win == GG_ROWS_MAX) { *before = *after = 1; return; }
	*before = win + (top <= 0);
	*after = win + (top + win >= nrows);
}

static int window_rows(int win)
{
	return win < 1 ? 1 : win > GG_ROWS_MAX ? GG_ROWS_MAX : win;
}

bool gg_row_kept(int row, int top, int win, int nrows)
{
	int after, before, rb, ra;

	win = window_rows(win);
	if (nrows <= 0 || row < 0 || row >= nrows) return false;
	if (row >= top && row < top + win) return true;
	reach(top, win, nrows, &rb, &ra);
	after = round_row(row - (top + win - 1), nrows);
	before = round_row(top - row, nrows);
	return (after >= 1 && after <= ra) || (before >= 1 && before <= rb);
}

int gg_rows_ahead(int top, int win, int nrows, int *rows, int max)
{
	int near[2 * (GG_ROWS_MAX + 1)], n = 0, rb, ra;

	win = window_rows(win);
	if (nrows <= win || max <= 0) return 0;
	reach(top, win, nrows, &rb, &ra);
	/* nearest first, the row under the window before the one over it */
	for (int d = 1; d <= win + 1; d++) {
		int cand[2] = { round_row(top + win - 1 + d, nrows), round_row(top - d, nrows) };
		bool in[2] = { d <= ra, d <= rb };

		for (int k = 0; k < 2; k++) {
			bool seen = !in[k] || (cand[k] >= top && cand[k] < top + win);

			for (int j = 0; j < n && !seen; j++) seen = near[j] == cand[k];
			if (!seen) near[n++] = cand[k];
		}
	}
	if (n > max) n = max;
	for (int j = 0; j < n; j++) rows[j] = near[n - 1 - j];
	return n;
}

gg_walk gg_walk_from(int top, int win, int nrows, int dir)
{
	win = window_rows(win);
	if (win > nrows) win = nrows < 0 ? 0 : nrows;
	if (top > nrows - win) top = nrows - win;
	if (top < 0) top = 0;
	return (gg_walk){ top, win, nrows, dir, 0, 0, 0 };
}

int gg_walk_next(gg_walk *w)
{
	bool ahead;

	if (w->said >= w->nrows) return -1;
	if (w->said < w->win) {
		const int k = w->said++;

		return w->dir > 0 ? w->top + w->win - 1 - k : w->top + k;
	}
	w->said++;
	ahead = w->dir ? w->ahead < 2 * (w->behind + 1) : w->ahead <= w->behind;
	if (ahead) w->ahead++;
	else w->behind++;
	/* `ahead` is down the shelf, but on the way up */
	return ahead == (w->dir >= 0) ? round_row(w->top + w->win - 1 + (w->dir >= 0 ? w->ahead : w->behind), w->nrows)
	                              : round_row(w->top - (w->dir >= 0 ? w->behind : w->ahead), w->nrows);
}

int gg_cell_side(int w, int h, int cw, int ch)
{
	float rel, f;
	int side = w > h ? w : h;

	if (w <= 0 || h <= 0 || cw <= 0 || ch <= 0) return side;
	rel = (float)w / h / ((float)cw / ch);
	f = rel > 1 / GG_NEAR && rel < GG_NEAR ? fmaxf((float)cw / w, (float)ch / h)
	                                       : fminf((float)cw / w, (float)ch / h);
	return f >= 1 ? side : (int)ceilf(side * f);
}

/* One row of `src` into `nw` means, in 1/256 of a pixel: color by alpha */
static void shrink_row(const Uint32 *src, int w, int nw, Uint32 *sum)
{
	/* where each new pixel ends, in 1/256 of an old one */
	Uint32 at = 0;
	int x = 0;

	for (int n = 0; n < nw; n++) {
		const Uint32 end = (Uint32)((Uint64)(n + 1) * (Uint32)w * 256 / (Uint32)nw);
		Uint32 a = 0, r = 0, g = 0, b = 0;

		while (at < end) {
			const Uint32 cell = ((Uint32)x + 1) * 256, to = cell < end ? cell : end, k = to - at;
			const Uint32 p = src[x], pa = p >> 24;

			a += k * pa;
			r += k * pa * ((p >> 16) & 255) / 255;
			g += k * pa * ((p >> 8) & 255) / 255;
			b += k * pa * (p & 255) / 255;
			at = to;
			if (at == cell) x++;
		}
		sum[n * 4] = a; sum[n * 4 + 1] = r; sum[n * 4 + 2] = g; sum[n * 4 + 3] = b;
	}
}

SDL_Surface *gg_cell_shrink(SDL_Surface *src, int side)
{
	SDL_Surface *out;
	Uint32 *row;
	Uint64 *acc;
	int w, h, nw, nh, y = 0;
	Uint32 at = 0;

	if (!src || src->format->format != SDL_PIXELFORMAT_ARGB8888) return src;
	w = src->w;
	h = src->h;
	if (side < 1 || (w <= side && h <= side)) return src;
	nw = w >= h ? side : (int)lroundf((float)w * side / h);
	nh = w >= h ? (int)lroundf((float)h * side / w) : side;
	if (nw < 1) nw = 1;
	if (nh < 1) nh = 1;
	out = SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, SDL_PIXELFORMAT_ARGB8888);
	row = malloc((size_t)nw * 4 * sizeof *row);
	acc = malloc((size_t)nw * 4 * sizeof *acc);
	if (!out || !row || !acc) {
		SDL_FreeSurface(out);
		SDL_FreeSurface(src);
		free(row);
		free(acc);
		return NULL;
	}
	shrink_row(src->pixels, w, nw, row);
	for (int n = 0; n < nh; n++) {
		const Uint32 from = at, end = (Uint32)((Uint64)(n + 1) * (Uint32)h * 256 / (Uint32)nh);
		Uint32 *dst = (Uint32 *)((Uint8 *)out->pixels + (size_t)n * out->pitch);

		memset(acc, 0, (size_t)nw * 4 * sizeof *acc);
		while (at < end) {
			const Uint32 cell = ((Uint32)y + 1) * 256, to = cell < end ? cell : end, k = to - at;

			for (int i = 0; i < nw * 4; i++) acc[i] += (Uint64)k * row[i];
			at = to;
			if (at == cell && ++y < h)
				shrink_row((const Uint32 *)((const Uint8 *)src->pixels + (size_t)y * src->pitch), w, nw, row);
		}
		for (int x = 0; x < nw; x++) {
			const Uint32 x0 = (Uint32)((Uint64)x * (Uint32)w * 256 / (Uint32)nw);
			const Uint32 x1 = (Uint32)((Uint64)(x + 1) * (Uint32)w * 256 / (Uint32)nw);
			const Uint64 area = (Uint64)(x1 - x0) * (end - from), a = acc[x * 4];

			/* the means rounded; the color of what shows alone */
			if (!a) { dst[x] = 0; continue; }
			dst[x] = (Uint32)((a + area / 2) / area) << 24;
			for (int c = 1; c < 4; c++) {
				Uint64 v = (acc[x * 4 + c] * 255 + a / 2) / a;

				dst[x] |= (Uint32)(v > 255 ? 255 : v) << (24 - 8 * c);
			}
		}
	}
	free(row);
	free(acc);
	SDL_FreeSurface(src);
	return out;
}

unsigned gg_key(const char *file)
{
	unsigned h = 2166136261u;

	for (const unsigned char *p = (const unsigned char *)(file ? file : ""); *p; p++)
		h = (h ^ *p) * 16777619u;
	return h;
}

static Uint32 px_at(const SDL_Surface *s, int x, int y)
{
	return *(const Uint32 *)((const Uint8 *)s->pixels + y * s->pitch + x * 4);
}

/* The home's steps: a still and how many rows it takes */
static const struct { int still, rows; } gh_step[GH_STEPS] = {
	{ 256, 1 }, { 176, 2 }, { 128, 2 }, { GH_STILL_FULL, 2 },
};

/* How many cells of step k's still fit across */
static int gh_fit(int k, int w, int gap)
{
	const int fit = (w + gap) / (gh_step[k].still + GH_CELL_SIDE + gap);

	return fit < 1 ? 1 : fit;
}

/* The step the grid takes for `n` systems; GH_STEPS, the full grid */
static int gh_auto(int n, int w, int gap)
{
	int k = 0;

	while (k < GH_STEPS && gh_fit(k, w, gap) * gh_step[k].rows < n) k++;
	return k;
}

gh_geom gh_layout(int n, int left, int top, int w, int h, int gap)
{
	return gh_layout_at(n, left, top, w, h, gap, 0);
}

gh_geom gh_layout_at(int n, int left, int top, int w, int h, int gap, int zoom)
{
	gh_geom g = { 0 };
	int k, used, bh, bw, room;

	if (n < 1) n = 1;
	g.n = n;
	g.gap = gap;
	k = zoom < 1 || zoom > GH_ZOOMS ? gh_auto(n, w, gap) : zoom - 1;
	/* more of the smallest than its two rows hold: the full grid */
	if (k == GH_STEPS - 1 && gh_fit(k, w, gap) * gh_step[k].rows < n) k = GH_STEPS;
	g.still = k == GH_STEPS ? GH_STILL_FULL : gh_step[k].still;
	g.name = g.still >= 256 ? GH_NAME_META : g.still >= 176 ? GH_NAME_SUPPORT : GH_NAME_CHROME;
	g.box = g.name == GH_NAME_META ? 40 : g.name == GH_NAME_SUPPORT ? 36 : 28;
	g.ch = g.still + GH_NAME_GAP + g.box;
	room = (h + gap) / (g.ch + gap);
	if (k < GH_STEPS) {
		const int fit = gh_fit(k, w, gap);

		g.cw = g.still + GH_CELL_SIDE;
		g.rows = (n + fit - 1) / fit;
		if (room < 1) room = 1;
		if (g.rows <= room) {
			g.cols = (n + g.rows - 1) / g.rows;
			g.win = g.rows;
		} else {
			g.cols = fit;
			g.win = room;
		}
	} else {
		g.cols = (w + gap) / (GH_CELL_MIN + gap);
		if (g.cols < 3) g.cols = 3;
		g.cw = (w - (g.cols - 1) * gap) / g.cols;
		g.rows = (n + g.cols - 1) / g.cols;
		/* The full grid's window: GH_WIN_FULL rows, more where the room holds
		 * more (a taller canvas's), never fewer */
		g.win = room < GH_WIN_FULL ? GH_WIN_FULL : room;
	}
	used = g.win;
	bh = used * g.ch + (used - 1) * gap;
	bw = g.cols * g.cw + (g.cols - 1) * gap;
	g.x = left + (w - bw) / 2;
	g.y = top + (h - bh) / 2;
	return g;
}

int gh_zoom_step(int n, int w, int gap, int zoom, int dir)
{
	int own = gh_auto(n < 1 ? 1 : n, w, gap) + 1, next;

	if (own > GH_ZOOMS) own = GH_ZOOMS;
	next = (zoom < 1 || zoom > GH_ZOOMS ? own : zoom) + dir;
	if (next < 1 || next > GH_ZOOMS) return -1;
	return next == own ? 0 : next;
}

void gh_cell(const gh_geom *g, int i, int *x, int *y)
{
	int row = i / g->cols, col = i % g->cols, in = g->cols;

	if (row == g->rows - 1) in = g->n - row * g->cols;
	*x = g->x + (g->cols - in) * (g->cw + g->gap) / 2 + col * (g->cw + g->gap);
	*y = g->y + row * (g->ch + g->gap);
}

int gh_row_step(const gh_geom *g, int cursor, int dir, int anchor)
{
	int row = cursor / g->cols + (dir < 0 ? -1 : 1), best = -1, near = 0;

	if (row < 0 || row >= g->rows) return -1;
	for (int i = row * g->cols; i < g->n && i < (row + 1) * g->cols; i++) {
		int x, y, d;

		gh_cell(g, i, &x, &y);
		d = abs(x + g->cw / 2 - anchor);
		/* within a unit is as near: a short row's half-cell offset
		 * rounds down, and the first of two still wins */
		if (best < 0 || d + 1 < near) { best = i; near = d; }
	}
	return best;
}

bool gg_cutout(const SDL_Surface *s)
{
	enum { N = 32 };
	int clear = 0, edge = 0, all = 0, x, y;

	if (!s || s->w <= 0 || s->h <= 0 || s->format->format != SDL_PIXELFORMAT_ARGB8888) return false;
	for (y = 0; y < N; y++)
		for (x = 0; x < N; x++) {
			int sx = (int)((x + .5f) * s->w / N), sy = (int)((y + .5f) * s->h / N);
			bool see = (px_at(s, sx, sy) >> 24) < 128;

			all += see;
			if (x > 1 && y > 1 && x < N - 2 && y < N - 2) continue;
			edge++;
			clear += see;
		}
	return clear * 4 > edge || all * 6 > N * N;
}

