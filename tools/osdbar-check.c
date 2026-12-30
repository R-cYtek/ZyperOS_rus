/* The volume and brightness bar: what src/osdbar.c draws, without a screen.
 *
 * Three programs show this one drawing - the launcher, Diatom over a game, and
 * portkeys over a port - and only the first can be looked at off the device.
 * So what makes the bar mean what it says is held here instead: a segment lit
 * for every step up to the level and no further, at both scales it is drawn
 * at; nothing drawn outside the buffer's margin, which the panel's cursor
 * layer would show as a box; the colors where they belong, read from the
 * design tokens (src/design.h) in BOTH themes, so a theme that is a wrong
 * index or a color left as a literal shows; the rim as wide as DESIGN.md's
 * frame; a fade step, which only converts the bar painted before it, the
 * same pixels as the bar painted fresh, and any other change painted again;
 * and its life, in and held and out, at the moments the hosts ask about.
 * And with Corners: Square the pill's own ends (square_ends), and the color
 * of its boost in each accent, tone and theme (boost_colors).
 * And the holds that fill the same pill (holds): SELECT's as MENU, with
 * MENU's key on its left as a mark or a word, and Hold to Unlock's, with an
 * open padlock, their segments over the hold's twentieths; and the motor's
 * tap every hold pill gives as it is full (hold_taps).
 *
 *   osdbar-check                checks
 *   osdbar-check --pam DIR      also writes the bars it drew as PAM images
 *
 * Links src/osdbar.c and NOT SDL. */
#include "../src/design.h"
#include "../src/boost.h"
#include "../src/look.h"
#include "../src/osdbar.h"
#include "../src/osdbar_marks.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static const char *pam_dir;

static void dump(const char *name, const uint32_t *px, int w, int h)
{
	char path[512];
	FILE *f;
	int i;

	if (!pam_dir) return;
	snprintf(path, sizeof path, "%s/%s.pam", pam_dir, name);
	if (!(f = fopen(path, "wb"))) return;
	fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
	for (i = 0; i < w * h; i++) {
		unsigned char p[4] = { px[i] >> 16 & 255, px[i] >> 8 & 255, px[i] & 255, px[i] >> 24 };
		fwrite(p, 1, 4, f);
	}
	fclose(f);
}

/* The pill's geometry as src/osdbar.c lays it out, to find a segment's middle:
 * 452 wide, centered in the buffer, which is wider for the boost's cells */
#define PILL_L ((OSDBAR_W - 452) / 2.0f)
#define SEG_X0 (PILL_L + 84.0f)
#define SEG_X1 (PILL_L + 452.0f - 30.0f)
#define MID_Y  (12.0f + 32.0f)

static uint32_t at(const uint32_t *px, int w, float scale, float ux, float uy)
{
	return px[(int)(uy * scale) * w + (int)(ux * scale)];
}

static int is_color(uint32_t p, int r, int g, int b)
{
	return abs((int)(p >> 16 & 255) - r) < 6 && abs((int)(p >> 8 & 255) - g) < 6 &&
	       abs((int)(p & 255) - b) < 6 && (p >> 24) > 250;
}

static const char *tag(int theme)
{
	return theme == DS_LIGHT ? "light" : "dark";
}

static int is_rgb(uint32_t p, ds_rgb c)
{
	return is_color(p, c.r, c.g, c.b);
}

/* Two sprites of 16 rows are the same drawing (each file that includes the
 * header has its own copy of them) */
static int same_rows(const char *const *a, const char *const *b)
{
	int j;

	if (!a || !b) return 0;
	for (j = 0; j < 16; j++)
		if (strcmp(a[j], b[j])) return 0;
	return 1;
}

/* The look's mark is `want`, cell for cell in `c`: rows `r0` to `r1` */
static int mark_is(const uint32_t *px, int w, const osdbar_look *l, float scale, const char *const *want,
                   ds_rgb c, int r0, int r1)
{
	const int p = osdbar_cell(scale);
	int mx, my, i, j;

	if (!same_rows(osdbar_mark_px(l, scale, &mx, &my), want)) return 0;
	for (j = r0; j <= r1; j++)
		for (i = 0; i < 16; i++)
			if ((want[j][i] == 'X') != is_rgb(px[(my + j * p) * w + mx + i * p], c)) return 0;
	return 1;
}

/* The middle pixel of step `i` of a look, where the bar says it is */
static uint32_t step_mid(const uint32_t *px, int w, const osdbar_look *l, float scale, int i)
{
	int x, y, sw, sh;

	osdbar_step_px(l, scale, i, &x, &y, &sw, &sh);
	return px[(y + sh / 2) * w + x + sw / 2];
}

/* The bar as pixel art (DESIGN.md 11.6): a cell is whole pixels at every
 * scale; the pill is whole cells, centered, its two ends the same steps and
 * its middle rows reaching its box; every cell of it is one flat color, so
 * the whole buffer holds a handful of colors and no soft edge; the steps
 * are all one size with one gap, square to their corners; and the level's
 * mark is its sprite of design/pixel/marks, cell for cell. */
static void pixel_art(int theme, float scale, int kind, int level, int max)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	static uint32_t seen[64];
	const ds_theme *th = &DS_THEME[theme];
	const ds_rgb on = kind == OSDBAR_BRIGHT ? th->light : th->accent_ink;
	const int p = osdbar_cell(scale);
	const char *const *rows, *const *want;
	char what[200], name[80];
	osdbar_look l;
	int w, h, x, y, pw, ph, mx, my, i, j, n = 0, flat = 1, steps = 1, ends = 1, mark = 1;
	int sx0, sy0, sw0, sh0, pitch = 0, last = -1, first_inset = 0, mid_inset = 0;

	osdbar_size(scale, &w, &h);
	osdbar_look_plain(&l, kind, level, max);
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s %s %d of %d at %.3f", tag(theme),
	         kind == OSDBAR_BRIGHT ? "brightness" : "volume", level, max, scale);
	osdbar_pill_px(&l, scale, &x, &y, &pw, &ph);
	rows = osdbar_mark_px(&l, scale, &mx, &my);
	osdbar_step_px(&l, scale, 0, &sx0, &sy0, &sw0, &sh0);

	snprintf(what, sizeof what, "%s: a cell is %d whole pixels, the pill whole cells, in the buffer", name, p);
	ck(p >= 1 && pw % p == 0 && ph % p == 0 && x > 0 && y > 0 && x + pw < w && y + ph < h, what);
	snprintf(what, sizeof what, "%s: the pill centered, and its size the design's within a cell", name);
	ck(abs(2 * x + pw - w) <= p + 1 && fabsf(pw / scale - 452) <= p / scale && fabsf(ph / scale - 64) <= p / scale, what);

	/* a handful of colors: no edge is soft */
	for (i = 0; i < w * h; i++) {
		for (j = 0; j < n && seen[j] != px[i]; j++) ;
		if (j == n && n < 64) seen[n++] = px[i];
	}
	snprintf(what, sizeof what, "%s: %d colors in the whole buffer, no soft edge", name, n);
	ck(n <= 10, what);

	/* every cell of the pill one color, outside the steps' and the mark's
	 * own boxes, which are whole pixels on their own place */
	for (j = 0; j < ph / p; j++)
		for (i = 0; i < pw / p; i++) {
			const int cx = x + i * p, cy = y + j * p;
			int u, v;

			if (cx + p > sx0 && cy + p > sy0 && cy < sy0 + sh0) continue;
			if (cx + p > mx && cx < mx + 16 * p && cy + p > my && cy < my + 16 * p) continue;
			for (v = 0; v < p; v++)
				for (u = 0; u < p; u++)
					if (px[(cy + v) * w + cx + u] != px[cy * w + cx]) flat = 0;
		}
	snprintf(what, sizeof what, "%s: every cell of the pill is one flat color", name);
	ck(flat, what);

	/* the ends: each row's cells cut at the left are the cells cut at the
	 * right, fewer on each row toward the middle, none there, and the top
	 * half the bottom's mirror */
	for (j = 0; j < ph / p; j++) {
		int left = 0, right = 0;

		while (left < pw / p && (px[(y + j * p) * w + x + left * p] >> 24) < 200) left++;
		while (right < pw / p && (px[(y + j * p) * w + x + pw - 1 - right * p] >> 24) < 200) right++;
		if (left != right) ends = 0;
		/* the shadow stands under the lower half's cut cells: read above the middle only */
		if (j < ph / p / 2) {
			if (last >= 0 && left > last) ends = 0;
			if (j == 0) first_inset = left;
			last = left;
			mid_inset = left;
		}
	}
	snprintf(what, sizeof what, "%s: stepped ends, the same both sides (%d cells cut on the top row, %d at the middle)",
	         name, first_inset, mid_inset);
	ck(ends && first_inset >= 3 && mid_inset == 0, what);

	/* the steps: one size, one gap, lit up to the level, square to the corners */
	for (i = 0; i < max; i++) {
		const ds_rgb c = i < level ? on : th->track;
		int sx, sy, sw, sh;

		osdbar_step_px(&l, scale, i, &sx, &sy, &sw, &sh);
		if (i == 1) pitch = sx - sx0;
		if (sw != sw0 || sh != sh0 || sy != sy0 || sw < 1 || (i > 1 && sx - sx0 != i * pitch) ||
		    (i == 1 && pitch <= sw0))
			steps = 0;
		if (!is_rgb(px[sy * w + sx], c) || !is_rgb(px[sy * w + sx + sw - 1], c) ||
		    !is_rgb(px[(sy + sh - 1) * w + sx], c) || !is_rgb(px[(sy + sh - 1) * w + sx + sw - 1], c))
			steps = 0;
		/* and the pixel before it and the pixel after it are not the step's */
		if (is_rgb(px[sy * w + sx - 1], c) || is_rgb(px[sy * w + sx + sw], c)) steps = 0;
	}
	snprintf(what, sizeof what, "%s: %d steps of %d x %d pixels, square to their corners", name, max, sw0, sh0);
	ck(steps && (2 * sy0 + sh0) == (2 * y + ph), what);

	/* the mark: its step's sprite, cell for cell */
	want = kind == OSDBAR_BRIGHT
	       ? (level * 100 < max * 34 ? PIXEL_MARKS_SUN_0 : level * 100 < max * 67 ? PIXEL_MARKS_SUN_1 : PIXEL_MARKS_SUN_2)
	       : level == 0 ? PIXEL_MARKS_SPEAKER_OFF
	       : (level * 100 < max * 34 ? PIXEL_MARKS_SPEAKER_0 : level * 100 < max * 64 ? PIXEL_MARKS_SPEAKER_1
	          : level < max ? PIXEL_MARKS_SPEAKER_2 : PIXEL_MARKS_SPEAKER_3);
	snprintf(what, sizeof what, "%s: the mark is the sprite of its step", name);
	ck(same_rows(rows, want), what);
	for (j = 0; rows && j < 16; j++)
		for (i = 0; i < 16; i++) {
			const uint32_t a = px[(my + j * p) * w + mx + i * p], b = px[(my + j * p + p - 1) * w + mx + i * p + p - 1];

			if (a != b) mark = 0;
			if ((want[j][i] == 'X') != is_rgb(a, on)) mark = 0;
		}
	snprintf(what, sizeof what, "%s: drawn cell for cell in its color, 16 x 16 cells of %d pixels", name, p);
	ck(mark && (2 * my + 16 * p == 2 * y + ph || 2 * my + 16 * p == 2 * y + ph - 1), what);
}

/* A level for a tile of the Quick Settings sheet: the same mark and steps,
 * nothing else when bare */
static void tile(int theme, float scale)
{
	static uint32_t px[900 * 64];
	const ds_theme *th = &DS_THEME[theme];
	const int w = (int)(896 * scale), h = (int)(64 * scale), p = osdbar_cell(scale);
	char what[160];
	int x, y, lit = 0, runs = 0, in = 0, clear = 1, mark = 1;

	osdbar_look l;

	osdbar_look_plain(&l, OSDBAR_BRIGHT, 6, 11);
	osdbar_render_tile(px, w, h, w, scale, theme, &l, NULL, true, false);
	for (x = 16 * p; x < w; x++) {
		const int on = is_rgb(px[(h / 2) * w + x], th->light);

		if (on && !in) runs++;
		in = on;
	}
	lit = runs;
	for (x = 0; x < w; x++)
		if (px[x] >> 24 || px[(h - 1) * w + x] >> 24) clear = 0;
	for (y = 0; y < 16; y++)
		for (x = 0; x < 16; x++)
			if ((PIXEL_MARKS_SUN_1[y][x] == 'X') != is_rgb(px[((h - 16 * p) / 2 + y * p) * w + x * p], th->light))
				mark = 0;
	snprintf(what, sizeof what, "%s tile at %.3f: 6 of 11 steps lit in the light (%d), the sun of its step, clear around", tag(theme), scale, lit);
	ck(lit == 6 && clear && mark, what);
	osdbar_look_plain(&l, OSDBAR_VOLUME, 20, 20);
	osdbar_render_tile(px, w, h, w, scale, theme, &l, NULL, false, false);
	{
		char name[64];

		snprintf(name, sizeof name, "%s-tile-volume-20-at-%.3f", tag(theme), scale);
		dump(name, px, w, h);
	}
	snprintf(what, sizeof what, "%s tile at %.3f: not bare, the surface behind it", tag(theme), scale);
	ck(is_rgb(px[0], th->surface) && is_rgb(px[(h - 1) * w + w - 1], th->surface), what);
}

/* One row of a tile read as boxes: where each run of drawn pixels past the
 * mark starts and ends. A run is of one kind of thing: the steps' color, or
 * the boost's, or the tick's. */
typedef struct { int n, x0[40], x1[40]; } runs;

static runs runs_of(const uint32_t *px, int w, int y, int from)
{
	runs r = { 0 };
	int x, in = 0;

	for (x = from; x < w; x++) {
		const int on = (px[y * w + x] >> 24) != 0;

		if (on && !in && r.n < 40) r.x0[r.n] = x;
		if (!on && in && r.n < 40) r.x1[r.n++] = x;
		in = on;
	}
	if (in && r.n < 40) r.x1[r.n++] = w;
	return r;
}

/* The boost in a tile: the steps draw in and its cells stand at the end, on
 * every handheld's canvas, the level under the cursor or not; a tile with
 * cells that show nothing is the tile of a handheld with none. */
static void tile_boost(int theme, float scale, int units, int kind, int max, int ncells, int filled, bool lit)
{
	static uint32_t px[1600 * 64], none[1600 * 64];
	const ds_theme *th = &DS_THEME[theme];
	const ds_rgb *ink = lit ? &th->on_accent : NULL;
	const ds_rgb steps = lit ? th->on_accent : kind == OSDBAR_BRIGHT ? th->light : th->accent_ink;
	const int w = (int)(units * scale), h = (int)(64 * scale), p = osdbar_cell(scale), mark = 17 * p;
	const int sg = (int)lroundf(4 * scale) < 1 ? 1 : (int)lroundf(4 * scale);
	char name[96], what[200];
	osdbar_look l;
	runs a, b;
	int i, ok, wide, tick, mid = h / 2;

	snprintf(name, sizeof name, "%s tile %d at %.3f, %s%s, boost %d of %d", tag(theme), units, scale,
	         kind == OSDBAR_BRIGHT ? "brightness" : "volume", lit ? " under the cursor" : "", filled, ncells);
	osdbar_look_plain(&l, kind, max, max);
	osdbar_render_tile(none, w, h, w, scale, theme, &l, ink, true, false);
	b = runs_of(none, w, mid, mark);
	l.ncells = ncells;
	osdbar_render_tile(px, w, h, w, scale, theme, &l, ink, true, false);
	snprintf(what, sizeof what, "%s: closed, the tile of a handheld with no boost, to the pixel", name);
	ck(!memcmp(px, none, (size_t)w * h * sizeof *px) && b.n == max, what);

	l.grow = l.morph = l.tick = 1;
	for (i = 0; i < ncells; i++) l.fill[i] = i < filled ? 1 : 0;
	osdbar_render_tile(px, w, h, w, scale, theme, &l, ink, true, false);
	a = runs_of(px, w, mid, mark);
	/* the steps, all of them, of one width and closer than before */
	ok = a.n > max + 1;
	wide = ok ? a.x1[0] - a.x0[0] : 0;
	for (i = 0; ok && i < max; i++) {
		if (a.x1[i] - a.x0[i] != wide || !is_rgb(px[mid * w + a.x0[i]], steps)) ok = 0;
		if (i && a.x0[i] - a.x1[i - 1] != sg) ok = 0;
	}
	snprintf(what, sizeof what, "%s: all %d steps, one width (%d), narrower than closed (%d)", name, max, wide, b.x1[0] - b.x0[0]);
	ck(ok && wide > 0 && wide < b.x1[0] - b.x0[0] && a.x0[0] == mark, what);
	/* then the tick, and past it the cells to the tile's end */
	tick = ok ? a.x1[max] - a.x0[max] : 0;
	snprintf(what, sizeof what, "%s: a thin mark at the top (%d), before the cells", name, tick);
	ck(tick == p, what);
	if (ok) {
		int x = a.x0[max + 1], cell = (w - x + sg) / ncells - sg, good = cell >= (units > 600 ? 3 * p : 3), k;

		for (k = 0; k < ncells; k++, x += cell + sg) {
			const uint32_t in = px[mid * w + x + cell / 2], edge = px[mid * w + x];
			const int side = px[mid * w + x - 1] >> 24;

			if (side) good = 0;
			if (lit) {
				if (!is_rgb(edge, *ink) && (edge >> 24) != OSDBAR_THIN) good = 0;
				if ((edge >> 24) != (k < filled ? 255u : OSDBAR_THIN)) good = 0;
				if (k < filled ? !is_rgb(in, th->warning) : in != 0) good = 0;
				/* the warning, not its frame, is what a cell shows: half of it and
				 * more, on the row's half too (Game Volume beside it) */
				if (k < filled) {
					int red = 0, c;

					for (c = 0; c < cell; c++) red += is_rgb(px[mid * w + x + c], th->warning);
					if (red * 2 < cell) good = 0;
				}
			} else if (is_rgb(in, th->warning) != (k < filled) || !(in >> 24)) good = 0;
		}
		snprintf(what, sizeof what, "%s: %d cells of %d, %d full, the last at the end (%d left of %d)", name, ncells, cell,
		         filled, w - (x - sg), w);
		ck(good && w - (x - sg) >= 0 && w - (x - sg) < ncells, what);
	}
	/* the mark's own part, with a cell filled */
	for (i = 0, ok = 0; i < mark * h; i++)
		if (is_rgb(px[(i / mark) * w + i % mark], th->warning)) ok = 1;
	snprintf(what, sizeof what, "%s: the mark %s the boost's part", name, filled ? "has" : "has none of");
	ck(ok == (filled > 0), what);
}

/* The levels' pictures at the four screens' scales: the volume's six cells,
 * its four on a handheld with fewer, the brightness's three; on a whole row
 * and on the half of one that Volume has while a song plays over a game */
static void tile_boosts(int theme)
{
	static const struct { float scale; int units; } at[] = {
		{ 1.0f, 830 }, { 0.625f, 830 }, { 0.703125f, 830 }, { 0.9375f, 1430 },
		/* half a row */
		{ 1.0f, 370 }, { 0.625f, 370 }, { 0.703125f, 370 }, { 0.9375f, 670 },
	};
	size_t i;
	int lit, n;

	for (i = 0; i < sizeof at / sizeof at[0]; i++)
		for (lit = 0; lit < 2; lit++) {
			for (n = 0; n <= 3; n++) tile_boost(theme, at[i].scale, at[i].units, OSDBAR_BRIGHT, 11, 3, n, lit);
			for (n = 0; n <= 6; n++) tile_boost(theme, at[i].scale, at[i].units, OSDBAR_VOLUME, 20, 6, n, lit);
			for (n = 0; n <= 4; n++) tile_boost(theme, at[i].scale, at[i].units, OSDBAR_VOLUME, 20, 4, n, lit);
		}
}

/* The motion, a frame each 4 ms: a key held past the top until the boost
 * opens, cells filled, emptied and folded. Every step is there in every
 * frame, nothing leaves the tile, and no edge goes further in a frame than
 * the whole way takes in one of its fastest. The frame it opens in has the
 * steps of the one before: the full charging cell is the first cell, and the
 * room it takes is not given back and taken again */
static void tile_moves(float scale, int kind, int max, int ncells)
{
	static uint32_t px[830 * 64];
	const int w = (int)(830 * scale), h = (int)(64 * scale), mark = 17 * osdbar_cell(scale), mid = h / 2;
	boost_bar b;
	osdbar_look l;
	char what[160];
	int last = -1, most = 0, bad = 0, opened = 0, away = 0, x = 0, i, jump = -1, charged = 0;
	uint32_t now;

	boost_init(&b, max, max, ncells, 0);
	boost_look(&b, kind, BOOST_OPEN, 1000, &l);
	osdbar_render_tile(px, w, h, w, scale, DS_DARK, &l, NULL, true, false);
	away = runs_of(px, w, mid, mark).x1[max - 1];
	b.taps = 1;
	b.tap_at = b.ceil_at = 1000;
	b.holding = true;
	for (now = 1000; now < 6000; now += 4) {
		bool opens = false;
		runs r;

		if (now < 2400 && (boost_tick(&b, true, BOOST_OPEN, now) & BOOST_OPENED)) opened++, opens = true;
		if (now == 2400) boost_release(&b, now);
		if (now == 2600 || now == 2700) boost_key(&b, +1, false, BOOST_OPEN, now);
		if (now >= 3000 && now < 4600 && (now - 3000) % 400 == 0) boost_key(&b, -1, false, BOOST_OPEN, now);
		boost_look(&b, kind, BOOST_OPEN, now, &l);
		osdbar_render_tile(px, w, h, w, scale, DS_DARK, &l, NULL, true, false);
		r = runs_of(px, w, mid, mark);
		if (r.n < max) { bad++; continue; }
		for (i = 0; i < max; i++)
			if (r.x1[i] <= r.x0[i] || (i && r.x0[i] <= r.x1[i - 1])) bad++;
		x = r.x1[max - 1];
		if (opens) jump = abs(x - last), charged = away - last;
		if (last >= 0 && abs(x - last) > most) most = abs(x - last);
		last = x;
	}
	snprintf(what, sizeof what, "the %s's tile at %.3f as its boost opens, fills and folds: %d frames with a step gone",
	         kind == OSDBAR_BRIGHT ? "brightness" : "volume", scale, bad);
	ck(!bad && opened == 1, what);
	snprintf(what, sizeof what, "  its steps' end goes no more than an eighth of the tile in 4 ms (%d of %d pixels)", most, w);
	ck(most > 0 && most * 8 < w, what);
	snprintf(what, sizeof what, "  and stands still in the frame it opens in (%d pixels; the charging cell took %d)", jump, charged);
	ck(!jump && charged > 0, what);
	snprintf(what, sizeof what, "  and is where it was after it (%d, %d)", x, away);
	ck(x == away && b.level == max - 1 && !b.open, what);
}

/* A lit segment is the theme's accent-ink for volume and its light for
 * brightness, an unlit one its track: the colors are the function's, not the
 * system's, so one control does not change color as it is scrolled past. */
static void segments(int theme, float scale, int kind, int level, int max)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	ds_rgb on = kind == OSDBAR_BRIGHT ? th->light : th->accent_ink;
	char what[160], name[64];
	int w, h, i, x, y, edge_empty = 1;
	osdbar_look l;

	osdbar_look_plain(&l, kind, level, max);
	osdbar_size(scale, &w, &h);
	osdbar_render(px, w, h, w, scale, theme, kind, level, max, 1.0f, false);
	snprintf(name, sizeof name, "%s-%s-%d-of-%d-at-%.3f", tag(theme),
	         kind == OSDBAR_BRIGHT ? "bright" : "volume", level, max, scale);
	dump(name, px, w, h);
	for (i = 0; i < max; i++) {
		uint32_t p = step_mid(px, w, &l, scale, i);
		snprintf(what, sizeof what, "%s: segment %d %s", name, i + 1, i < level ? "lit" : "dark");
		ck(is_rgb(p, i < level ? on : th->track), what);
	}
	/* The outermost ring of pixels: the margin is there so nothing reaches it */
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			if ((x == 0 || y == 0 || x == w - 1 || y == h - 1) && (px[y * w + x] >> 24) > 2)
				edge_empty = 0;
	snprintf(what, sizeof what, "%s: nothing at the buffer's edge", name);
	ck(edge_empty, what);
}

/* The mute switch down (osdbar_look's muted): the volume's bar has no step
 * and no boost, whatever the level, the speaker crossed in text-soft with no
 * wave, and the pill only as wide as the mark and the host's word with the
 * bar's own end padding, centered, as tall and as high: 84 with no word (a
 * host with no font, Diatom), 84 + word + 30 with one. Brightness ignores it. */
static float body_edge(const uint32_t *px, int w, float scale, int dir)
{
	/* the pill body's outermost column with more than half its alpha on
	 * the middle row, from the left (dir 1) or the right (-1), in units */
	int x = dir > 0 ? 0 : w - 1, y = (int)(MID_Y * scale);

	for (; x >= 0 && x < w; x += dir)
		if ((px[y * w + x] >> 24) > 128) return (x + 0.5f) / scale;
	return -1;
}

static void muted(int theme, float scale)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H], plain[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	const float cx = OSDBAR_W / 2.0f, unit = 1.5f / scale;
	char what[160], name[64];
	osdbar_look l;
	int w, h, k;

	osdbar_size(scale, &w, &h);
	for (k = 0; k < 2; k++) {
		const float ww = k ? 120.0f : 0.0f, want = k ? 84 + 120 + 30 : 84;
		float left, right, x0;

		osdbar_look_plain(&l, OSDBAR_VOLUME, 13, 20);
		l.ncells = 3;
		l.fill[0] = l.fill[1] = 1;
		l.grow = 1;
		l.muted = true;
		l.word_w = ww;
		osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(name, sizeof name, "%s-volume-muted-%s-at-%.3f", tag(theme),
		         k ? "word" : "mark", scale);
		dump(name, px, w, h);
		left = body_edge(px, w, scale, 1);
		right = body_edge(px, w, scale, -1);
		x0 = cx - want / 2;
		snprintf(what, sizeof what, "%s: the pill %.0f wide, hugging what it holds (%.1f to %.1f)",
		         name, want, left, right);
		ck(osdbar_pill_w(&l) == want && fabsf(left - x0) <= unit && fabsf(right - (cx + want / 2)) <= unit, what);
		snprintf(what, sizeof what, "%s: centered", name);
		ck(fabsf((left + right) / 2 - cx) <= unit, what);
		snprintf(what, sizeof what, "%s: the word starts after the mark's room", name);
		ck(fabsf(osdbar_word_x(&l) - (x0 + 84)) < 0.01f, what);
		snprintf(what, sizeof what, "%s: as tall as the bar", name);
		ck((at(px, w, scale, cx, 12 + 2) >> 24) > 128 && (at(px, w, scale, cx, 12 + 62) >> 24) > 128 &&
		   (at(px, w, scale, cx, 12 - 2) >> 24) < 40, what);
		{
			int mx, my, i, j, ok = 1;
			const int p = osdbar_cell(scale);
			const char *const *rows = osdbar_mark_px(&l, scale, &mx, &my);

			for (j = 0; j < 16; j++)
				for (i = 0; i < 16; i++)
					if ((PIXEL_MARKS_SPEAKER_OFF[j][i] == 'X') != is_rgb(px[(my + j * p) * w + mx + i * p], th->text_soft))
						ok = 0;
			snprintf(what, sizeof what, "%s: the crossed speaker's sprite, in text-soft", name);
			ck(same_rows(rows, PIXEL_MARKS_SPEAKER_OFF) && ok, what);
		}
		snprintf(what, sizeof what, "%s: no step, no word painted, past the mark", name);
		ck(!is_rgb(at(px, w, scale, x0 + 84 + 4, MID_Y), th->accent_ink) &&
		   !is_rgb(at(px, w, scale, x0 + 84 + 4, MID_Y), th->track), what);
	}
	snprintf(what, sizeof what, "%s: the word's room is the steps'", tag(theme));
	ck(OSDBAR_WORD_X0 == (int)SEG_X0 && OSDBAR_WORD_X1 == (int)SEG_X1 && OSDBAR_WORD_CY == (int)MID_Y, what);
	l.word_w = 5000;
	ck(osdbar_pill_w(&l) == 452, "a word wider than the steps' room is held to it: the bar's 452");
	osdbar_look_plain(&l, OSDBAR_VOLUME, 13, 20);
	ck(osdbar_pill_w(&l) == 452, "not muted: 452");
	/* brightness has no mute: the same bar as without it */
	osdbar_look_plain(&l, OSDBAR_BRIGHT, 6, 11);
	osdbar_render_look(plain, w, h, w, scale, theme, &l, 1.0f, false);
	l.muted = true;
	l.word_w = 100;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s: brightness the same muted or not", tag(theme));
	ck(!memcmp(px, plain, (size_t)w * h * sizeof px[0]) && osdbar_pill_w(&l) == 452, what);
}

/* Near enough to a color to be it: antialiasing and the shadow showing
 * through the body's 7% move a channel by a few steps, not six. */
static int near_rgb(uint32_t p, ds_rgb c)
{
	return abs((int)(p >> 16 & 255) - c.r) < 6 && abs((int)(p >> 8 & 255) - c.g) < 6 &&
	       abs((int)(p & 255) - c.b) < 6;
}

/* The pill itself: its body the theme's surface at 93% (a little more where
 * the shadow shows through it), its rim the theme's edge, and the shadow
 * under it the theme's own opacity - 40% in Salt & Pepper, 18% in Beard,
 * where a shadow is the only lift a light ground gives. The shadow is read
 * 1.5 units under the pill, where the body has ended and the shadow's own
 * lower edge, 4 units lower and 8 units soft, is still 81% there. */
static void pill(int theme, float scale)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	char what[160];
	int w, h;
	uint32_t body, shadow;
	float shows = 0.07f * th->bar_shadow / 255.0f;   /* the shadow through the body */

	osdbar_size(scale, &w, &h);
	osdbar_render(px, w, h, w, scale, theme, OSDBAR_VOLUME, 10, 20, 1.0f, false);

	body = at(px, w, scale, SEG_X0 + 50, 12.0f + 8.0f);
	snprintf(what, sizeof what, "%s at %.3f: the body is the surface", tag(theme), scale);
	ck(near_rgb(body, th->surface), what);
	snprintf(what, sizeof what, "%s at %.3f: 93%% opaque, plus what the shadow adds through it", tag(theme), scale);
	ck(abs((int)(body >> 24) - (int)((0.93f + shows) * 255 + 0.5f)) <= 2, what);

	{
		osdbar_look l;
		int bx, by, bw, bh;

		osdbar_look_plain(&l, OSDBAR_VOLUME, 10, 20);
		osdbar_pill_px(&l, scale, &bx, &by, &bw, &bh);
		shadow = px[(by + bh) * w + bx + bw / 2];
		snprintf(what, sizeof what, "%s at %.3f: the shadow is the theme's opacity, flat, a cell under the pill", tag(theme), scale);
		ck(abs((int)(shadow >> 24) - (int)th->bar_shadow) <= 1 &&
		   px[(by + bh + osdbar_cell(scale) * 3) * w + bx + bw / 2] >> 24 == 0, what);
	}

	if (scale == 1.0f) {
		uint32_t rim = at(px, w, scale, SEG_X0 + 50, 12.0f + 1.0f);
		/* The frame is DESIGN.md 3.2's: edge is the DS_FRAME-unit line
		 * around a surface. The pixel row DS_FRAME - 1 units in (its middle
		 * 2.5 in) is still the edge, the one a unit past it the surface */
		uint32_t rim_in = at(px, w, scale, SEG_X0 + 50, 12.0f + DS_FRAME - 1.0f);
		uint32_t past = at(px, w, scale, SEG_X0 + 50, 12.0f + DS_FRAME + 1.0f);
		snprintf(what, sizeof what, "%s: the rim is the edge", tag(theme));
		ck(near_rgb(rim, th->edge), what);
		snprintf(what, sizeof what, "%s: the rim is DS_FRAME (%d) units wide", tag(theme), DS_FRAME);
		ck(near_rgb(rim_in, th->edge) && near_rgb(past, th->surface), what);
	}
}

/* The holds (src/osdbar.h's OSDBAR_HOLD_STEPS): POWER's, SELECT's as the
 * MENU Button and Hold to Unlock fill the same pill, twenty segments in
 * accent-ink (the player's accent as a mark, as the volume's) over track,
 * the levels' boost no part of them. Their marks where the speaker is:
 * all in accent-ink: POWER's; SELECT's, MENU's key as running text draws it
 * (its ring and the three dots down its middle; or its word, the pill as
 * much wider as the word needs and the steps after it); and the unlock's,
 * the lock screen's padlock shut. Done: MENU's check past the last segment,
 * the pill grown both ways to hold it, and the padlock open, its shackle up
 * with its right leg out of the body. */
static void holds(int theme, float scale)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H], other[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	const float sw = (SEG_X1 - SEG_X0 - 4.0f * 19) / 20;
	char what[200], name[80];
	osdbar_look l;
	int w, h, i;

	osdbar_size(scale, &w, &h);
	/* MENU's three lines: 9 of 20 lit, so the first line drawn whole and the
	 * second a third of the way (each over a third of the hold), the third
	 * not yet */
	osdbar_look_menu(&l, 9, OSDBAR_HOLD_STEPS);
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-menu-lines-9-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	for (i = 0; i < OSDBAR_HOLD_STEPS; i++) {
		snprintf(what, sizeof what, "%s: segment %d %s", name, i + 1, i < 9 ? "lit" : "dark");
		ck(is_rgb(step_mid(px, w, &l, scale, i), i < 9 ? th->accent_ink : th->track),
		   what);
	}
	{
		int mx, my;
		const int p = osdbar_cell(scale);

		osdbar_mark_px(&l, scale, &mx, &my);
		snprintf(what, sizeof what, "%s: the top line drawn across, the middle one begun, the bottom one not", name);
		ck(mark_is(px, w, &l, scale, PIXEL_MARKS_MENU_LINES, th->accent_ink, 0, 5) &&
		   is_rgb(px[(my + 7 * p) * w + mx + 2 * p], th->accent_ink) &&
		   near_rgb(px[(my + 7 * p) * w + mx + 13 * p], th->surface) &&
		   near_rgb(px[(my + 11 * p) * w + mx + 2 * p], th->surface), what);
	}
	osdbar_look_menu(&l, 20, OSDBAR_HOLD_STEPS);
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s-menu-lines-20: the three lines whole, the sprite", tag(theme));
	ck(mark_is(px, w, &l, scale, PIXEL_MARKS_MENU_LINES, th->accent_ink, 0, 15), what);
	/* Full and done: the check in accent-ink past the last segment, the
	 * pill grown both ways by the boost's gap and an inset; half done,
	 * half of it */
	{
		const float grow = DS_BOOST_GAP + DS_INSET;
		const float x0 = OSDBAR_W / 2.0f - (452 + grow) / 2, seg_end = x0 + 84 + 20 * sw + 19 * 4;
		int k, lime = 0;

		osdbar_look_menu(&l, 20, OSDBAR_HOLD_STEPS);
		l.done = 1;
		osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(name, sizeof name, "%s-menu-lines-done-at-%.3f", tag(theme), scale);
		dump(name, px, w, h);
		snprintf(what, sizeof what, "%s: the pill grown both ways for its check", name);
		ck(fabsf(body_edge(px, w, scale, 1) - x0) < 2.5f / scale &&
		   fabsf(body_edge(px, w, scale, -1) - (x0 + 452 + grow)) < 2.5f / scale, what);
		for (k = (int)((seg_end + DS_BOOST_GAP) * scale); k < (int)((seg_end + grow) * scale); k++)
			lime += is_rgb(px[(int)((MID_Y + 4) * scale) * w + k], th->accent_ink) ||
			        is_rgb(px[(int)((MID_Y - 2) * scale) * w + k], th->accent_ink);
		snprintf(what, sizeof what, "%s: the check in accent-ink past the last segment (%d)", name, lime);
		ck(lime >= 2, what);
		snprintf(what, sizeof what, "%s: segment 20 lit, where it moved to", name);
		ck(is_rgb(step_mid(px, w, &l, scale, 19), th->accent_ink), what);
		l.done = 0.5f;
		osdbar_render_look(other, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(what, sizeof what, "%s: half done, the pill half grown", name);
		ck(fabsf(body_edge(other, w, scale, 1) - (OSDBAR_W / 2.0f - (452 + grow / 2) / 2)) < 2.5f / scale, what);
	}
	snprintf(what, sizeof what, "%s: as wide as the volume's bar", name);
	ck(osdbar_pill_w(&l) == 452, what);

	/* The same on every handheld: no key's word ever widens it (an R36S
	 * read FN there, and took it for a key to press) */
	/* Hold to Unlock: the padlock shut while it fills, in accent-ink, both
	 * legs in the body; its segments the accent */
	osdbar_look_plain(&l, OSDBAR_UNLOCK, 12, OSDBAR_HOLD_STEPS);
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-unlock-12-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	for (i = 0; i < OSDBAR_HOLD_STEPS; i++) {
		snprintf(what, sizeof what, "%s: segment %d %s", name, i + 1, i < 12 ? "lit" : "dark");
		ck(is_rgb(step_mid(px, w, &l, scale, i), i < 12 ? th->accent_ink : th->track),
		   what);
	}
	snprintf(what, sizeof what, "%s: shut, in accent-ink: the lock's sprite", name);
	ck(mark_is(px, w, &l, scale, PIXEL_MARKS_LOCK, th->accent_ink, 0, 12), what);
	/* Done: open, in accent-ink, the shackle up 4, its right leg out */
	l.done = 1;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-unlock-open-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	snprintf(what, sizeof what, "%s: open, in accent-ink: the open lock's sprite, its right leg out of the body", name);
	ck(mark_is(px, w, &l, scale, PIXEL_MARKS_LOCK_OPEN, th->accent_ink, 0, 12), what);
	snprintf(what, sizeof what, "%s: the segments still the accent", name);
	ck(is_rgb(step_mid(px, w, &l, scale, 0), th->accent_ink), what);
	/* POWER's hold as it always was: its segments and its mark the accent */
	osdbar_look_plain(&l, OSDBAR_POWER, 12, OSDBAR_HOLD_STEPS);
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-power-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	snprintf(what, sizeof what, "%s at %.3f: POWER's hold in the accent, its mark too", tag(theme), scale);
	ck(is_rgb(step_mid(px, w, &l, scale, 0), th->accent_ink) &&
	   is_rgb(step_mid(px, w, &l, scale, 15), th->track) &&
	   mark_is(px, w, &l, scale, PIXEL_MARKS_POWER, th->accent_ink, 0, 15), what);
	/* Force Quit's door over its hold: shut, half open, open, and done */
	{
		static const struct { int level; float done; const char *const *want; const char *say; } door[] = {
			{ 2, 0, PIXEL_MARKS_DOOR_0, "shut" }, { 10, 0, PIXEL_MARKS_DOOR_1, "half open" },
			{ 18, 0, PIXEL_MARKS_DOOR_2, "open" }, { 20, 1, PIXEL_MARKS_DOOR_DONE, "done" },
		};
		size_t d;

		for (d = 0; d < sizeof door / sizeof door[0]; d++) {
			osdbar_look_plain(&l, OSDBAR_HOME, door[d].level, OSDBAR_HOLD_STEPS);
			l.done = door[d].done;
			osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
			snprintf(name, sizeof name, "%s-door-%s-at-%.3f", tag(theme), door[d].say, scale);
			dump(name, px, w, h);
			snprintf(what, sizeof what, "%s: Force Quit's door, its sprite", name);
			ck(mark_is(px, w, &l, scale, door[d].want, th->accent_ink, 0, 15), what);
		}
	}
	/* The boost's part of a level's mark, in the warning color over it */
	{
		int mx, my;
		const int p = osdbar_cell(scale);

		osdbar_look_plain(&l, OSDBAR_BRIGHT, 11, 11);
		l.ncells = 2;
		l.fill[0] = 1;
		l.grow = 1;
		osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(name, sizeof name, "%s-bright-boost-at-%.3f", tag(theme), scale);
		dump(name, px, w, h);
		osdbar_mark_px(&l, scale, &mx, &my);
		snprintf(what, sizeof what, "%s: the sun's short rays in the warning color, the sun in the light", name);
		ck(is_rgb(px[(my + 2 * p) * w + mx + 5 * p], th->warning) && is_rgb(px[(my + 8 * p) * w + mx + 8 * p], th->light), what);
		osdbar_look_plain(&l, OSDBAR_VOLUME, 20, 20);
		l.ncells = 6;
		l.fill[0] = l.fill[1] = l.fill[2] = 1;
		l.grow = 1;
		osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(name, sizeof name, "%s-volume-boost-at-%.3f", tag(theme), scale);
		dump(name, px, w, h);
		osdbar_mark_px(&l, scale, &mx, &my);
		snprintf(what, sizeof what, "%s: the outer wave in the warning color, the inner one and the speaker in the accent", name);
		{
			int i, j, whole = 1;

			/* every cell of the boost's sprite is the warning color, and no other cell of the mark is */
			for (j = 0; j < 16; j++)
				for (i = 0; i < 16; i++)
					if ((PIXEL_MARKS_SPEAKER_BOOST[j][i] == 'X') != is_rgb(px[(my + j * p) * w + mx + i * p], th->warning))
						whole = 0;
			ck(whole && is_rgb(px[(my + 7 * p) * w + mx + 11 * p], th->accent_ink) &&
			   is_rgb(px[(my + 7 * p) * w + mx + 5 * p], th->accent_ink), what);
		}
	}

	/* The boost is the levels' alone: a hold's look with cells draws none;
	 * and done is the holds' alone: a level's look with it draws the same */
	osdbar_look_plain(&l, OSDBAR_VOLUME, 12, 20);
	osdbar_render_look(other, w, h, w, scale, theme, &l, 1.0f, false);
	l.done = 1;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s at %.3f: a level has nothing done", tag(theme), scale);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), what);
	osdbar_look_plain(&l, OSDBAR_UNLOCK, 12, OSDBAR_HOLD_STEPS);
	osdbar_render_look(other, w, h, w, scale, theme, &l, 1.0f, false);
	l.ncells = 3;
	l.fill[0] = l.fill[1] = 1;
	l.grow = l.tick = 1;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s at %.3f: a hold draws no boost", tag(theme), scale);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), what);
}

/* A hold's segments over its time: one lit for each twentieth, the next one
 * due at its first millisecond, all of them at the end */
static void hold_steps(void)
{
	const uint32_t totals[] = { 500, 1000, 2000, 3000, 5000, 1001 };
	size_t k;

	for (k = 0; k < sizeof totals / sizeof totals[0]; k++) {
		const uint32_t T = totals[k];
		uint32_t t;
		int ok = 1;

		for (t = 0; t <= T + 5; t++) {
			const int lit = osdbar_hold_lit(t, T), next = osdbar_hold_next_ms(t, T);

			if (lit != (t >= T ? OSDBAR_HOLD_STEPS : (int)((uint64_t)t * OSDBAR_HOLD_STEPS / T))) ok = 0;
			if (t >= T ? next != -1
			           : next <= 0 || osdbar_hold_lit(t + next, T) != lit + 1 ||
			             osdbar_hold_lit(t + next - 1, T) != lit) ok = 0;
		}
		ck(ok, "a hold's segments, and the wait to the next, over its whole time");
	}
	ck(osdbar_hold_lit(0, 0) == OSDBAR_HOLD_STEPS && osdbar_hold_next_ms(0, 0) == -1, "a hold of no time is done");
}

/* Every hold pill taps once as it is full (osdbar_hold_tap), the rule the
 * launcher's plat_osd_show, portkeys' bar_show and Diatom's hold_tap ask:
 * POWER's, SELECT's as MENU, the unlock's and Home's, each filled segment by
 * segment and held full; none let go early, none for a level at its top
 * (a level's own tap is src/boost.h's boost_tap), one again for the next
 * hold, one for each hold kind in turn */
static int taps_of(int kind, int upto, int held_full, int *tapped)
{
	int lit, n = 0;

	for (lit = 0; lit <= upto; lit++) n += osdbar_hold_tap(kind, lit, OSDBAR_HOLD_STEPS, tapped);
	while (held_full-- > 0) n += osdbar_hold_tap(kind, upto, OSDBAR_HOLD_STEPS, tapped);
	return n;
}

static void hold_taps(void)
{
	static const int HOLDS[] = { OSDBAR_POWER, OSDBAR_MENU, OSDBAR_UNLOCK, OSDBAR_HOME };
	char what[96];
	size_t k;

	for (k = 0; k < sizeof HOLDS / sizeof HOLDS[0]; k++) {
		const int kind = HOLDS[k];
		int tapped = 0, n;

		ck(osdbar_is_hold(kind), "every hold kind is a hold");
		n = taps_of(kind, OSDBAR_HOLD_STEPS, 30, &tapped);
		snprintf(what, sizeof what, "hold kind %d: filled and held full, one tap (%d)", kind, n);
		ck(n == 1, what);
		/* Let go early: shown short of full, then gone (the host fades it) */
		tapped = 0;
		n = taps_of(kind, OSDBAR_HOLD_STEPS - 1, 5, &tapped);
		snprintf(what, sizeof what, "hold kind %d: let go a segment short, no tap (%d)", kind, n);
		ck(n == 0, what);
		/* The next hold, after one done */
		n = taps_of(kind, OSDBAR_HOLD_STEPS, 3, &tapped) + taps_of(kind, OSDBAR_HOLD_STEPS, 3, &tapped);
		snprintf(what, sizeof what, "hold kind %d: two holds one after the other, two taps (%d)", kind, n);
		ck(n == 2, what);
	}
	{
		int tapped = 0, n = 0;

		/* MENU's full, then Home's over it (MENU+START), each its own */
		n += taps_of(OSDBAR_MENU, OSDBAR_HOLD_STEPS, 2, &tapped);
		n += osdbar_hold_tap(OSDBAR_HOME, OSDBAR_HOLD_STEPS, OSDBAR_HOLD_STEPS, &tapped);
		n += osdbar_hold_tap(OSDBAR_HOME, OSDBAR_HOLD_STEPS, OSDBAR_HOLD_STEPS, &tapped);
		ck(n == 2, "MENU's hold full, then Home's shown full: one tap each");
		/* The levels at their top: no hold, so no hold's tap. Theirs is the
		 * step's, judged where the step is (src/boost.h's boost_tap,
		 * check-boost): a bar shown full again by a press already at the
		 * top must not tap */
		tapped = 0;
		n = osdbar_hold_tap(OSDBAR_VOLUME, 20, 20, &tapped) + osdbar_hold_tap(OSDBAR_BRIGHT, 11, 11, &tapped);
		ck(n == 0 && !osdbar_is_hold(OSDBAR_VOLUME) && !osdbar_is_hold(OSDBAR_BRIGHT),
		   "the volume and the brightness at their top: no hold's tap (theirs is boost_tap's)");
		/* A level's bar over a full hold, the hold shown full again: a
		 * new show of it, as the hosts' done look comes again */
		tapped = 0;
		n = taps_of(OSDBAR_POWER, OSDBAR_HOLD_STEPS, 1, &tapped);
		n += osdbar_hold_tap(OSDBAR_VOLUME, 5, 20, &tapped);
		n += osdbar_hold_tap(OSDBAR_POWER, OSDBAR_HOLD_STEPS, OSDBAR_HOLD_STEPS, &tapped);
		ck(n == 2, "a level's bar between: the hold full again taps again");
	}
}

/* The bar is painted once and then only converted while it fades: a host
 * that fades by redrawing asks for the same bar at a new opacity on every
 * frame of the fade, and the opacity (and premultiplying) is the last step.
 * So a fade step must give exactly the pixels of the same bar painted fresh
 * at that opacity, and a change to anything else must paint it again.
 * "Fresh" is a render whose call before it differed in every input. */
typedef struct { int theme, kind, level, max; float scale; } bar_in;

static void draw(uint32_t *px, bar_in b, float alpha, bool premul)
{
	int w, h;

	osdbar_size(b.scale, &w, &h);
	osdbar_render(px, w, h, w, b.scale, b.theme, b.kind, b.level, b.max, alpha, premul);
}

static void fresh(uint32_t *px, bar_in b, float alpha, bool premul)
{
	bar_in z = { 1 - b.theme, b.kind == OSDBAR_VOLUME ? OSDBAR_BRIGHT : OSDBAR_VOLUME, 2, 7,
	             b.scale == 1.0f ? 0.625f : 1.0f };
	static uint32_t scratch[OSDBAR_W * OSDBAR_H];

	draw(scratch, z, 1.0f, false);
	draw(px, b, alpha, premul);
}

static void repaints(void)
{
	static uint32_t want[OSDBAR_W * OSDBAR_H], got[OSDBAR_W * OSDBAR_H], before[OSDBAR_W * OSDBAR_H];
	const bar_in x = { DS_DARK, OSDBAR_VOLUME, 13, 20, 0.625f };
	const bar_in v[] = {
		{ DS_LIGHT, OSDBAR_VOLUME, 13, 20, 0.625f },
		{ DS_DARK, OSDBAR_BRIGHT, 13, 20, 0.625f },
		{ DS_DARK, OSDBAR_VOLUME, 14, 20, 0.625f },
		{ DS_DARK, OSDBAR_VOLUME, 13, 19, 0.625f },
		{ DS_DARK, OSDBAR_VOLUME, 13, 20, 1.0f },
	};
	const char *field[] = { "the theme", "the kind", "the level", "the max", "the scale" };
	const float fades[] = { 0.4f, 0.05f, 0.0f, 1.0f };
	char what[160];
	int w, h, i, k;
	size_t n;

	osdbar_size(x.scale, &w, &h);
	n = (size_t)w * h * sizeof want[0];
	for (k = 0; k < 4; k++) {
		int premul;
		for (premul = 0; premul < 2; premul++) {
			fresh(want, x, fades[k], premul);
			draw(got, x, 1.0f, false);           /* the bar at full ... */
			draw(got, x, 0.7f, !premul);         /* ... a step of the fade ... */
			draw(got, x, fades[k], premul);      /* ... and the step asked about */
			snprintf(what, sizeof what, "a fade step to %.2f%s is the bar painted fresh at it",
			         fades[k], premul ? ", premultiplied," : "");
			ck(!memcmp(want, got, n), what);
		}
	}
	/* x painted, then v asked for, then v painted fresh to compare with: a
	 * field the buffer were kept across would give x's pixels for v */
	fresh(before, x, 1.0f, false);
	for (i = 0; i < (int)(sizeof v / sizeof v[0]); i++) {
		int vw, vh;

		osdbar_size(v[i].scale, &vw, &vh);
		fresh(got, x, 1.0f, false);
		draw(got, v[i], 1.0f, false);
		fresh(want, v[i], 1.0f, false);
		snprintf(what, sizeof what, "a change to %s paints the bar again", field[i]);
		ck(!memcmp(want, got, (size_t)vw * vh * sizeof want[0]), what);
		if (vw == w && vh == h) {
			snprintf(what, sizeof what, "and %s changes what is drawn", field[i]);
			ck(memcmp(before, want, n) != 0, what);
		}
	}
}

/* Corners: Square (DESIGN.md 3.5): the pill reaches its box in every row, its
 * first and last too, and what is in it stays where it was; back on Rounded,
 * the ends are stepped again. The setting alone paints it again. */
static void square_ends(int theme, float scale)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H], was[OSDBAR_W * OSDBAR_H];
	char what[160];
	osdbar_look l;
	int w, h, x, y, x0, x1, y0, y1, left, first = 1, whole = 1, same = 1, k;

	osdbar_size(scale, &w, &h);
	osdbar_look_plain(&l, OSDBAR_VOLUME, 7, 20);
	for (k = 0; k < 3; k++) {
		osdbar_square(k == 1);
		osdbar_render_look(px, w, h, w, scale, theme, &l, 1, false);
		if (!k) memcpy(was, px, sizeof was);
		/* the pill's rows: from the first with anything in it to the last */
		x0 = w, x1 = 0, y0 = h, y1 = 0;
		for (y = 0; y < h; y++)
			for (x = 0; x < w; x++)
				if (px[y * w + x] >> 24 > 200) {
					if (x < x0) x0 = x;
					if (x > x1) x1 = x;
					if (y < y0) y0 = y;
					if (y > y1) y1 = y;
				}
		left = px[y0 * w + x0] >> 24 > 200;
		if (k != 1) {
			first = first && !left;
			continue;
		}
		for (y = y0; y <= y1; y++)
			for (x = x0; x <= x1; x++)
				if (px[y * w + x] >> 24 <= 200) whole = 0;
		/* past the ends, nothing moved */
		for (y = y0; y <= y1; y++)
			for (x = x0 + (y1 - y0) / 2; x <= x1 - (y1 - y0) / 2; x++)
				if (px[y * w + x] != was[y * w + x]) same = 0;
	}
	k = (int)osdbar_gen();
	osdbar_square(true);
	ck((int)osdbar_gen() != k, "a host that keeps the bar it painted hears of the corners");
	osdbar_square(false);
	snprintf(what, sizeof what, "%s at %.3f: Square, the pill is its whole box", tag(theme), scale);
	ck(whole, what);
	snprintf(what, sizeof what, "%s at %.3f: Square, what is between its ends did not move", tag(theme), scale);
	ck(same, what);
	snprintf(what, sizeof what, "%s at %.3f: Rounded, stepped ends, after Square too", tag(theme), scale);
	ck(first && !memcmp(px, was, (size_t)w * h * sizeof *px), what);
}

/* The filled cells of an open boost, in the keys' bar and in a tile, off the
 * cursor and on it, in every accent, tone and theme: the warning, but on the
 * cursor's accent where that is of the warning's family */
static bool drawn_with(const uint32_t *px, int n, ds_rgb c)
{
	int i, got = 0;

	for (i = 0; i < n; i++) got += is_rgb(px[i], c);
	return got > 40;
}

static void boost_colors(void)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	static const int KIND[] = { OSDBAR_VOLUME, OSDBAR_BRIGHT };
	enum { ACC_PINK = 5, ACC_RED = 6, ACC_ORANGE = 7 };
	char what[200];
	int t, a, k, j, i, w, h;

	ck(!strcmp(DS_ACCENT_ID[ACC_PINK], "pink") && !strcmp(DS_ACCENT_ID[ACC_RED], "red") &&
	   !strcmp(DS_ACCENT_ID[ACC_ORANGE], "orange"), "the accents are in the order this check names them in");
	osdbar_size(1.0f, &w, &h);
	for (t = 0; t < DS_THEMES; t++)
		for (a = 0; a < DS_ACCENTS; a++)
			for (k = 0; k < DS_TONES; k++)
				for (j = 0; j < 2; j++) {
					const bool family = a == ACC_PINK || a == ACC_RED || a == ACC_ORANGE;
					const char *kind = j ? "brightness" : "volume";
					const int top = j ? 11 : 20;
					ds_theme th;
					osdbar_look l;

					look_theme(t, DS_TONE[t][k], DS_ACCENT[a], &th);
					osdbar_colors(t, &th);
					osdbar_look_plain(&l, KIND[j], top, top);
					l.ncells = 6;
					l.grow = l.morph = l.tick = 1;
					for (i = 0; i < 4; i++) l.fill[i] = 1;
					osdbar_render_look(px, w, h, w, 1.0f, t, &l, 1, false);
					snprintf(what, sizeof what, "%s %s tone %d: the keys' bar's boost is in the warning (%s)",
					         tag(t), DS_ACCENT_ID[a], k, kind);
					ck(drawn_with(px, w * h, th.warning), what);
					osdbar_render_tile(px, 600, 64, 600, 1.0f, t, &l, NULL, true, false);
					snprintf(what, sizeof what, "%s %s tone %d: so is a tile's off the cursor (%s)", tag(t),
					         DS_ACCENT_ID[a], k, kind);
					ck(drawn_with(px, 600 * 64, th.warning), what);
					osdbar_render_tile(px, 600, 64, 600, 1.0f, t, &l, &th.on_accent, true, false);
					snprintf(what, sizeof what, "%s %s tone %d: on the cursor's accent it is in %s (%s)", tag(t),
					         DS_ACCENT_ID[a], k, family ? "the light surface" : "the warning", kind);
					ck(drawn_with(px, 600 * 64, family ? DS_THEME[DS_LIGHT].surface : th.warning), what);
				}
	for (t = 0; t < DS_THEMES; t++) osdbar_colors(t, NULL);
}

int main(int argc, char **argv)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	static uint32_t other[OSDBAR_W * OSDBAR_H];
	float a, rise;
	int w, h, t;

	if (argc == 3 && !strcmp(argv[1], "--pam")) pam_dir = argv[2];

	osdbar_size(1.0f, &w, &h);
	ck(w == OSDBAR_W && h == OSDBAR_H, "the buffer is the design's size at scale 1");
	osdbar_size(0.625f, &w, &h);
	ck(w == 373 && h == 58, "and 373 x 58 on the Pixel 2's panel");
	ck(osdbar_cell(1.0f) == 3 && osdbar_cell(0.625f) == 2 && osdbar_cell(0.9375f) == 3 &&
	   osdbar_cell(0.703125f) == 2 && osdbar_cell(0.1f) == 1, "a cell is 3 pixels at 1, 2 on a 640x480 panel, never under 1");

	for (t = 0; t < DS_THEMES; t++) {
		segments(t, 1.0f, OSDBAR_VOLUME, 0, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 1, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 7, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 13, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 6, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 12, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 19, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 20, 20);
		segments(t, 0.625f, OSDBAR_VOLUME, 7, 20);
		segments(t, 0.625f, OSDBAR_VOLUME, 1, 20);
		segments(t, 0.625f, OSDBAR_VOLUME, 13, 20);
		segments(t, 0.625f, OSDBAR_VOLUME, 20, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 20, 20);
		segments(t, 0.625f, OSDBAR_VOLUME, 7, 20);
		segments(t, 1.0f, OSDBAR_BRIGHT, 0, 11);
		segments(t, 0.625f, OSDBAR_BRIGHT, 6, 11);
		segments(t, 0.625f, OSDBAR_BRIGHT, 11, 11);
		pixel_art(t, 1.0f, OSDBAR_VOLUME, 13, 20);
		pixel_art(t, 0.625f, OSDBAR_VOLUME, 0, 20);
		pixel_art(t, 0.625f, OSDBAR_VOLUME, 20, 20);
		pixel_art(t, 0.9375f, OSDBAR_VOLUME, 3, 20);
		pixel_art(t, 1.0f, OSDBAR_BRIGHT, 2, 11);
		pixel_art(t, 0.625f, OSDBAR_BRIGHT, 6, 11);
		pixel_art(t, 0.703125f, OSDBAR_BRIGHT, 11, 11);
		tile(t, 1.0f);
		tile(t, 0.625f);
		tile_boosts(t);
		pill(t, 1.0f);
		pill(t, 0.625f);
		muted(t, 1.0f);
		muted(t, 0.625f);
		holds(t, 1.0f);
		holds(t, 0.625f);
	}
	tile_moves(1.0f, OSDBAR_BRIGHT, 11, 3);
	tile_moves(0.625f, OSDBAR_BRIGHT, 11, 3);
	tile_moves(1.0f, OSDBAR_VOLUME, 20, 6);
	tile_moves(0.625f, OSDBAR_VOLUME, 20, 6);
	tile_moves(0.625f, OSDBAR_VOLUME, 20, 4);
	repaints();
	hold_steps();
	hold_taps();

	/* A theme that is no theme draws the default, Beard, rather than past
	 * the table: the index comes from a file another process writes */
	osdbar_size(1.0f, &w, &h);
	osdbar_render(px, w, h, w, 1.0f, DS_LIGHT, OSDBAR_VOLUME, 5, 20, 1.0f, false);
	osdbar_render(other, w, h, w, 1.0f, 99, OSDBAR_VOLUME, 5, 20, 1.0f, false);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), "an unknown theme draws Beard");
	osdbar_render(other, w, h, w, 1.0f, -1, OSDBAR_VOLUME, 5, 20, 1.0f, false);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), "and so does a negative one");

	/* Premultiplied and faded: no channel above the alpha, and half the alpha
	 * at half the fade, which is what the display controller blends with */
	osdbar_size(0.625f, &w, &h);
	osdbar_render(px, w, h, w, 0.625f, DS_DARK, OSDBAR_VOLUME, 10, 20, 0.5f, true);
	{
		osdbar_look l;
		uint32_t p;
		int ok = 1, i;

		osdbar_look_plain(&l, OSDBAR_VOLUME, 10, 20);
		p = step_mid(px, w, &l, 0.625f, 0);
		for (i = 0; i < w * h; i++) {
			uint32_t q = px[i], A = q >> 24;
			if ((q >> 16 & 255) > A || (q >> 8 & 255) > A || (q & 255) > A) ok = 0;
		}
		ck(ok, "premultiplied: no channel brighter than its alpha");
		ck(abs((int)(p >> 24) - 128) <= 2, "half the fade, half the alpha");
	}

	for (t = 0; t < DS_THEMES; t++) {
		square_ends(t, 1.0f);
		square_ends(t, 0.625f);
		square_ends(t, 0.9375f);
	}
	boost_colors();

	/* Its life */
	ck(osdbar_envelope(0, 0, &a, &rise) && a == 0 && rise == OSDBAR_RISE,
	   "appearing: clear, and a slide above its place");
	ck(osdbar_envelope(OSDBAR_IN_MS / 2, OSDBAR_IN_MS / 2, &a, &rise) &&
	   fabsf(a - ds_out(0.5f)) < 0.01f, "arrives on the quintic ease-out");
	ck(osdbar_envelope(OSDBAR_IN_MS / 2, OSDBAR_IN_MS / 2, &a, &rise) &&
	   fabsf(rise - (1 - ds_out(0.5f)) * OSDBAR_RISE) < 0.01f, "and the slide is on the same curve");
	ck(osdbar_envelope(OSDBAR_IN_MS, OSDBAR_IN_MS, &a, &rise) && a == 1 && rise == 0,
	   "in: whole and in place");
	ck(OSDBAR_IN_MS == DS_MS_QUICK && OSDBAR_HOLD_MS == DS_MS_HOLD_BAR &&
	   OSDBAR_OUT_MS == DS_MS_FADE_OUT, "its times are the design's");
	ck(osdbar_envelope(5000, OSDBAR_HOLD_MS, &a, &rise) && a == 1,
	   "held until the hold is up");
	ck(osdbar_envelope(5000, OSDBAR_HOLD_MS + DS_MS_FADE_OUT / 2, &a, &rise) &&
	   fabsf(a - 0.5f) < 0.01f && rise == 0, "half way out, half there, no slide");
	ck(!osdbar_envelope(5000, DS_MS_HOLD_BAR + DS_MS_FADE_OUT, &a, &rise), "then gone");
	ck(osdbar_next_change(10, 10) == 0, "moving while it comes in");
	ck(osdbar_next_change(500, 400) == OSDBAR_HOLD_MS - 400, "still until the fade");
	ck(osdbar_next_change(5000, OSDBAR_HOLD_MS + 10) == 0, "moving while it goes");

	if (fails) { printf("osdbar: %d FAILED\n", fails); return 1; }
	printf("osdbar: ok\n");
	return 0;
}
