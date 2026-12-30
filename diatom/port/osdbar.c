/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/osdbar.c, which is where it is changed: the
 * launcher, this port and portkeys draw the same bar from the same code. Copy
 * it back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
/* The volume and brightness bar's pixels. See src/osdbar.h. */
#include "osdbar.h"
#include "osdbar_marks.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>


/* The pill inside the buffer, in units, and what is in it. */
#define PILL_CX  (OSDBAR_W / 2.0f)   /* the pill's middle, at every width */
#define PILL_X0  (PILL_CX - PILL_W / 2)
#define PILL_Y0  12.0f
#define PILL_W   452.0f
#define PILL_H   64.0f
#define PILL_R   (PILL_H / 2)
#define BORDER   ((float)DS_FRAME)  /* edge, the 3-unit line around a surface (DESIGN.md 3.2) */
#define CELL     3.0f              /* a cell of the pixel art, before it is whole pixels */
#define SEG_X0   (PILL_X0 + 84.0f)
#define SEG_X1   (PILL_X0 + PILL_W - 30.0f)
#define SEG_H    16.0f
#define SEG_GAP  4.0f
#define SHADOW_DY   DS_SHADOW_BAR_Y
#define BODY_A      0.93f          /* the game still reads through, faintly */

/* The colors are the design's (src/design.h), by role, in whichever theme the
 * caller names: the pill is a `surface` with an `edge` rim, a step not yet
 * reached is `track`, and the steps reached are one of two colors fixed per
 * function rather than taken from the system accent, which would make one
 * control change color as you scrolled past it - `light` for brightness,
 * `accent-ink` for volume. Accent-ink and not the accent: in Beard the accent
 * lime is 1.3:1 on the ground, a mark nobody could see, so the darker ink of
 * it is used, and in Salt & Pepper the two are the same lime. The shadow is
 * `ink` at the theme's own opacity, `bar_shadow`: 40% against a dark ground,
 * 18% on a light one, where a shadow is the only lift there is. */
static void rgb3(float out[3], ds_rgb c)
{
	out[0] = c.r;
	out[1] = c.g;
	out[2] = c.b;
}

/* The bar is pixel art: a grid of cells, each a whole number of pixels on
 * the screen it is drawn for (osdbar_cell), and every cell one flat color.
 * The pill's ends are stepped, its steps are square, and every mark is a
 * sprite of design/pixel/marks (src/osdbar_marks.h). */

static float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

/* ---- painting ---------------------------------------------------------------
 *
 * Into a float buffer of premultiplied RGBA with "over", a whole cell or a
 * rectangle of whole pixels at a time. The bar is small - 373 x 58 pixels on
 * the panel - and painted only when what it shows changes: a fade, which
 * Diatom and portkeys make by asking for the same bar at a new opacity every
 * frame, only turns the painted buffer into pixels again (osdbar_render). */

typedef struct {
	float *f;                      /* w * h * 4 */
	int w, h;
	float scale;
	int p;                         /* a cell, in pixels */
	int gx, gy, gw, gh;            /* the grid: the pill's corner in pixels, its cells */
} canvas;

/* A rectangle of whole pixels, clipped to the buffer */
static void fill(canvas *cv, int x, int y, int w, int h, const float rgb[3], float a)
{
	int x1 = x + w, y1 = y + h, k;

	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x1 > cv->w) x1 = cv->w;
	if (y1 > cv->h) y1 = cv->h;
	if (a <= 0) return;
	for (; y < y1; y++) {
		float *o = cv->f + ((size_t)y * cv->w + x) * 4;
		int i;

		for (i = x; i < x1; i++, o += 4) {
			for (k = 0; k < 3; k++) o[k] = rgb[k] / 255.0f * a + o[k] * (1 - a);
			o[3] = a + o[3] * (1 - a);
		}
	}
}

/* The pill on its own cells, `wc` by `hc`: how far the middle of cell
 * (i, j) is inside it, in cells, negative inside. Its ends are half circles
 * of half its height, so they come out as steps, the same both sides; with
 * square corners it has none. */
static float body_d(int i, int j, int wc, int hc, bool square)
{
	const float r = hc / 2.0f, x = i + 0.5f, y = j + 0.5f - r;
	const float dx = x < r ? r - x : x > wc - r ? x - (wc - r) : 0;

	if (square) return fmaxf(fabsf(y) - r, fmaxf(-x, x - wc));
	return dx > 0 ? sqrtf(dx * dx + y * y) - r : fabsf(y) - r;
}

/* A sprite of the marks, its corner at pixel (x, y), a cell `p` pixels: X
 * in `col`, x in it at 55% (design/pixel/palette.txt's one-color art) */
static void sprite_to(canvas *cv, const char *const *rows, int n, int x, int y, const float *col, float a,
                      const int *upto)
{
	int i, j;

	for (j = 0; j < n; j++)
		for (i = 0; rows[j][i] && (!upto || i < upto[j]); i++) {
			const char c = rows[j][i];

			if (c == 'X' || c == 'x')
				fill(cv, x + i * cv->p, y + j * cv->p, cv->p, cv->p, col, c == 'X' ? a : a * 0.55f);
		}
}

static void sprite(canvas *cv, const char *const *rows, int n, int x, int y, const float *col, float a)
{
	sprite_to(cv, rows, n, x, y, col, a, NULL);
}

/* The level's marks (DESIGN.md 11.6) are sprites, 16 cells a side, their
 * middle MARK_CX in from the pill's left end. A mark is a whole drawing a
 * step: the sun's disc, then its four straight rays, then all eight; the
 * speaker with no wave, one, two, three, and crossed at silence and muted. It
 * steps with the level as it moves (`f`, 0..1, which a host animates). */
#define MARK_CX ((float)DS_LEVEL_MARK)
#define MARK_N  16
#define HOLD_CX ((float)DS_HOLD_MARK)   /* a hold's mark, its middle in from the pill's left end */

static const char *const *level_mark(const osdbar_look *l)
{
	const float f = l->mark;

	if (l->kind == OSDBAR_BRIGHT)
		return f < 0.34f ? PIXEL_MARKS_SUN_0 : f < 0.67f ? PIXEL_MARKS_SUN_1 : PIXEL_MARKS_SUN_2;
	if (l->kind != OSDBAR_VOLUME) return NULL;
	if (l->muted || l->cut >= 0.5f) return PIXEL_MARKS_SPEAKER_OFF;
	/* no wave, one, two, and the third only at the top: 1 to 6, 7 to 12,
	 * 13 to 19 and 20 of 20 steps, as the drawn speaker's waves went */
	return f < 0.34f ? PIXEL_MARKS_SPEAKER_0 : f < 0.64f ? PIXEL_MARKS_SPEAKER_1
	     : f < 0.995f ? PIXEL_MARKS_SPEAKER_2 : PIXEL_MARKS_SPEAKER_3;
}

/* The boost's own part of a level's mark, drawn over it in the warning
 * color while a boost cell is filled: eight short rays between the sun's,
 * and the speaker's outer wave turned to that color */
static const char *const *boost_mark(const osdbar_look *l)
{
	return l->kind == OSDBAR_BRIGHT ? PIXEL_MARKS_SUN_BOOST : PIXEL_MARKS_SPEAKER_BOOST;
}

/* A hold's mark, a whole drawing a state, where the speaker is:
 * - POWER's: the power mark, as every power button has it;
 * - SELECT held as MENU: MENU's three lines, the same on every handheld
 *   (hold_mark_upto draws them in);
 * - the unlock's: the lock screen's padlock, shut while the hold fills and
 *   open once it is done, the shackle up with its right leg out;
 * - Force Quit's: a door, one solid leaf shut, half open and open over the
 *   hold's thirds, and open with its doorway solid once it is done. */
static const char *const *hold_mark(const osdbar_look *l)
{
	const float f = (float)l->level / (float)l->max;

	switch (l->kind) {
	case OSDBAR_POWER:  return PIXEL_MARKS_POWER;
	case OSDBAR_MENU:   return PIXEL_MARKS_MENU_LINES;
	case OSDBAR_UNLOCK: return l->done >= 0.5f ? PIXEL_MARKS_LOCK_OPEN : PIXEL_MARKS_LOCK;
	case OSDBAR_HOME:
		if (l->done >= 0.5f) return PIXEL_MARKS_DOOR_DONE;
		return f < 0.34f ? PIXEL_MARKS_DOOR_0 : f < 0.67f ? PIXEL_MARKS_DOOR_1 : PIXEL_MARKS_DOOR_2;
	}
	return NULL;
}

/* MENU's lines are drawn in over the hold, each from its left over a third
 * of it: the cells of each row that are shown yet. The lines stand on rows
 * 3, 7 and 11 of the sprite, two cells each */
static void hold_mark_upto(const osdbar_look *l, int upto[MARK_N])
{
	const float fill = (float)l->level / (float)l->max;
	int j;

	for (j = 0; j < MARK_N; j++) {
		const int k = j < 6 ? 0 : j < 10 ? 1 : 2;

		upto[j] = l->kind == OSDBAR_MENU ? 2 + (int)lroundf(12 * clampf(fill * 3 - k, 0, 1)) : MARK_N;
		if (l->kind == OSDBAR_MENU && upto[j] <= 2) upto[j] = 0;
	}
}

/* The room before the steps: a mark's */
static float mark_room(const osdbar_look *l)
{
	(void)l;
	return SEG_X0 - PILL_X0;
}

void osdbar_size(float scale, int *w, int *h)
{
	*w = (int)ceilf(OSDBAR_W * scale);
	*h = (int)ceilf(OSDBAR_H * scale);
}

/* The look's colors for each theme, when it has any (osdbar_colors), and a
 * count that moves with them so a painted bar is painted again */
static ds_theme colors[DS_THEMES];
static bool     colors_on[DS_THEMES];
static unsigned colors_gen;

void osdbar_colors(int theme, const ds_theme *t)
{
	if (theme < 0 || theme >= DS_THEMES) return;
	if (t) colors[theme] = *t;
	colors_on[theme] = t != NULL;
	colors_gen++;
}

/* Square corners, a setting beside the colors: one flag, read as a bar is
 * painted, so a host's other thread can set it */
static atomic_bool square_on;

void osdbar_square(bool square)
{
	atomic_store(&square_on, square);
}

unsigned osdbar_gen(void)
{
	return colors_gen * 2 + (atomic_load(&square_on) ? 1 : 0);
}

/* A color's hue and how much of one it has, in OKLab */
static void hue_of(ds_rgb c, float *hue, float *chroma)
{
	const uint8_t v[3] = { c.r, c.g, c.b };
	float k[3], l, m, s, a, b;
	int i;

	for (i = 0; i < 3; i++) {
		const float x = v[i] / 255.0f;

		k[i] = x <= 0.04045f ? x / 12.92f : powf((x + 0.055f) / 1.055f, 2.4f);
	}
	l = cbrtf(0.4122214708f * k[0] + 0.5363325363f * k[1] + 0.0514459929f * k[2]);
	m = cbrtf(0.2119034982f * k[0] + 0.6806995451f * k[1] + 0.1073969566f * k[2]);
	s = cbrtf(0.0883024619f * k[0] + 0.2817188376f * k[1] + 0.6299787005f * k[2]);
	a = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
	b = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
	*hue = atan2f(b, a);
	*chroma = sqrtf(a * a + b * b);
}

/* The warning is a brick red. An accent within this angle of its hue is of its
 * family: Red, Orange and Pink are, in both themes and every tone, and the
 * nearest of the rest, Yellow, is not (tools/osdbar-check.c has them all).
 * Silver has no hue to speak of. */
#define FAMILY_HUE 0.87f   /* 50 degrees */
#define FAMILY_CHROMA 0.04f

ds_rgb osdbar_boost_on(const ds_theme *th)
{
	const float pi = 3.14159265f;
	float hf, cf, hw, cw, d;

	hue_of(th->accent, &hf, &cf);
	hue_of(th->warning, &hw, &cw);
	d = fabsf(hf - hw);
	if (d > pi) d = 2 * pi - d;
	if (cf < FAMILY_CHROMA || d > FAMILY_HUE) return th->warning;
	return DS_THEME[DS_LIGHT].surface;
}

/* The kinds the volume's and brightness's boost is for: the levels */
static bool is_level(int kind) { return kind == OSDBAR_VOLUME || kind == OSDBAR_BRIGHT; }

void osdbar_look_plain(osdbar_look *l, int kind, int level, int max)
{
	memset(l, 0, sizeof *l);
	if (max < 1) max = 1;
	if (level < 0) level = 0;
	if (level > max) level = max;
	l->kind = kind;
	l->level = level;
	l->max = max;
	l->mark = (float)level / max;
	l->cut = level == 0 ? 1 : 0;
}

void osdbar_look_menu(osdbar_look *l, int level, int max)
{
	osdbar_look_plain(l, OSDBAR_MENU, level, max);
}

/* The boost's geometry (DESIGN.md 11.6), in units: the gap at the top with
 * its mark, the big charging cell, and how far the end pushes out for it in
 * the first 30% of the charge, on out, so a press shows at once and a hold
 * reads as a fill. */
#define TOP_GAP  ((float)DS_BOOST_GAP)
#define CHARGE_W ((float)DS_BOOST_CHARGE_W)
#define CHARGE_H ((float)DS_BOOST_CHARGE_H)
static float stretch(float charge) { return ds_out(clampf(charge / 0.3f, 0, 1)); }

static void mixc(float out[3], const float a[3], const float b[3], float t)
{
	int k;

	for (k = 0; k < 3; k++) out[k] = a[k] + (b[k] - a[k]) * t;
}

/* MENU's check when its hold is done: as far past the last segment as the
 * boost's first cell is, in a box an inset across, before the end's own
 * padding */
#define CHECK_SIZE ((float)DS_INSET)

/* How much wider than 452 the pill is for this look, the push included */
static float look_ext(const osdbar_look *l, float sw, float gap)
{
	float g = 0, ext = 0;

	if (l->ncells > 0 && is_level(l->kind)) {
		g = TOP_GAP + l->ncells * sw + (l->ncells - 1) * gap;
		ext = fmaxf(clampf(l->grow, 0, 1) * g, stretch(l->charge) * (TOP_GAP + CHARGE_W));
	}
	if (l->kind == OSDBAR_MENU) ext = clampf(l->done, 0, 1) * (TOP_GAP + CHECK_SIZE);
	return ext + clampf(l->push, 0, 1) * 6;
}

/* Muted, the room before the steps (the mark's, SEG_X0 in from the end),
 * the word, and the end's padding after it (SEG_X1's from the other end);
 * with no word, the mark's room alone, 84 wide, the mark nearly centered
 * in it. Changing between this and the bar of steps while it is up, the
 * switch flipped under a press, it is drawn again whole the next frame:
 * the width is what it holds, not a level that moves. */
float osdbar_pill_w(const osdbar_look *l)
{
	float w;

	if (!l->muted || l->kind != OSDBAR_VOLUME) return PILL_W;
	w = clampf(l->word_w, 0, OSDBAR_WORD_MAX);
	return (SEG_X0 - PILL_X0) + (w > 0 ? w + (PILL_X0 + PILL_W - SEG_X1) : 0);
}

float osdbar_word_x(const osdbar_look *l)
{
	return PILL_CX - osdbar_pill_w(l) / 2 + (SEG_X0 - PILL_X0);
}

/* A look as it is painted and compared: held to its limits, and what a
 * kind does not show taken out of it */
static osdbar_look norm(const osdbar_look *look)
{
	osdbar_look L = *look;

	if (L.max < 1) L.max = 1;
	if (L.level < 0) L.level = 0;
	if (L.level > L.max) L.level = L.max;
	if (L.ncells < 0) L.ncells = 0;
	if (L.ncells > OSDBAR_BOOST_MAX) L.ncells = OSDBAR_BOOST_MAX;
	/* Only the levels have a boost: the rest of a look is nothing for the
	 * others, as it is painted and compared */
	if (!is_level(L.kind)) {
		L.ncells = 0;
		L.charge = L.grow = L.morph = L.tick = L.flash = L.push = 0;
	}
	if (L.kind != OSDBAR_MENU && L.kind != OSDBAR_UNLOCK && L.kind != OSDBAR_HOME) L.done = 0;
	L.done = clampf(L.done, 0, 1);
	/* Muted, the volume's bar shows neither the level nor the boost: what
	 * they would play, nothing plays */
	if (L.kind != OSDBAR_VOLUME) L.muted = false;
	if (L.muted) {
		osdbar_look m;

		memset(&m, 0, sizeof m);
		m.kind = OSDBAR_VOLUME;
		m.max = L.max;
		m.cut = 1;
		m.muted = true;
		m.word_w = clampf(L.word_w, 0, OSDBAR_WORD_MAX);
		L = m;
	}
	return L;
}

/* ---- the layout, in pixels ---------------------------------------------------
 *
 * Whole pixels, so nothing is ever between two: a cell is osdbar_cell(scale)
 * pixels, the pill is whole cells wide and tall and as near its size in units
 * as that lets it be, centered; a step is whole pixels wide with whole pixels
 * between two, every step the same, and what is left of the steps' room is
 * shared before the first and after the last. */
typedef struct {
	int p;                 /* a cell */
	int x, y, wc, hc;      /* the pill: its corner, and its cells */
	int sx, sy, sw, sh, sg;/* the first step's corner, a step, the gap */
	int mx, my;            /* the level mark's corner */
	float ext;             /* units the pill is wider than its look's width */
} lay;

static int imax(int a, int b) { return a > b ? a : b; }

int osdbar_cell(float scale)
{
	return imax(1, (int)lroundf(CELL * scale));
}

static void lay_out(const osdbar_look *L, float scale, lay *o)
{
	const int tp = (int)lroundf((SEG_X1 - SEG_X0) * scale);
	int used;

	o->p = osdbar_cell(scale);
	o->sg = imax(1, (int)lroundf(SEG_GAP * scale));
	o->sw = imax(1, (tp - o->sg * (L->max - 1)) / L->max);
	used = o->sw * L->max + o->sg * (L->max - 1);
	o->ext = look_ext(L, o->sw / scale, o->sg / scale);
	o->hc = imax(2, (int)lroundf(PILL_H * scale / o->p));
	o->wc = imax(o->hc, (int)lroundf((osdbar_pill_w(L) + o->ext) * scale / o->p));
	o->x = (int)lroundf(PILL_CX * scale - o->wc * o->p / 2.0f);
	o->y = (int)lroundf(PILL_Y0 * scale);
	o->sx = o->x + (int)lroundf(mark_room(L) * scale) + imax(0, tp - used) / 2;
	o->sh = imax(1, (int)lroundf(SEG_H * scale));
	if ((o->hc * o->p - o->sh) & 1 && o->sh > 1) o->sh--;
	o->sy = o->y + (o->hc * o->p - o->sh) / 2;
	o->mx = o->x + (int)lroundf((is_level(L->kind) ? MARK_CX : HOLD_CX) * scale) - MARK_N * o->p / 2;
	o->my = o->y + (o->hc * o->p - MARK_N * o->p) / 2;
}

void osdbar_pill_px(const osdbar_look *look, float scale, int *x, int *y, int *w, int *h)
{
	const osdbar_look L = norm(look);
	lay o;

	lay_out(&L, scale, &o);
	*x = o.x;
	*y = o.y;
	*w = o.wc * o.p;
	*h = o.hc * o.p;
}

void osdbar_step_px(const osdbar_look *look, float scale, int i, int *x, int *y, int *w, int *h)
{
	const osdbar_look L = norm(look);
	lay o;

	lay_out(&L, scale, &o);
	*x = o.sx + i * (o.sw + o.sg);
	*y = o.sy;
	*w = o.sw;
	*h = o.sh;
}

const char *const *osdbar_mark_px(const osdbar_look *look, float scale, int *x, int *y)
{
	const osdbar_look L = norm(look);
	lay o;

	lay_out(&L, scale, &o);
	*x = o.mx;
	*y = o.my;
	return is_level(L.kind) ? level_mark(&L) : hold_mark(&L);
}

void osdbar_render_look(uint32_t *px, int w, int h, int stride, float scale,
                        int theme, const osdbar_look *look, float alpha, bool premul)
{
	/* The largest the bar is ever drawn, at scale 1. Kept from one call to
	 * the next with what it was painted for, so a call that asks for the
	 * same bar - the same theme, look, scale and size - at another opacity,
	 * or premultiplied where it was straight, is only the conversion at the
	 * end: about twenty a show, each a whole paint before, on the thread
	 * Diatom presents from. While the boost moves, every frame is a paint. */
	static float f[OSDBAR_W * OSDBAR_H * 4];
	static struct {
		bool valid;
		int theme, w, h;
		float scale;
		unsigned gen;
		bool square;
		osdbar_look look;
	} painted;
	const bool square = atomic_load(&square_on);
	osdbar_look L;
	int x, y;

	if ((size_t)w * h > sizeof f / sizeof f[0] / 4) return;
	if (theme < 0 || theme >= DS_THEMES) theme = DS_LIGHT;
	L = norm(look);
	if (!painted.valid || painted.theme != theme || painted.w != w || painted.h != h ||
	    painted.scale != scale || painted.gen != colors_gen || painted.square != square ||
	    memcmp(&painted.look, &L, sizeof L)) {
		const ds_theme *th = colors_on[theme] ? &colors[theme] : &DS_THEME[theme];
		float col[3], track[3], surface[3], edge[3], ink[3], warn[3], dim[3], btrack[3], soft[3], accent[3];
		lay o;
		int i, j;

		lay_out(&L, scale, &o);
		{
		canvas cv = { f, w, h, scale, o.p, o.x, o.y, o.wc, o.hc };
		const int ph = o.hc * o.p;                    /* the pill's height, pixels */
		const int dyc = imax(1, (int)lroundf(SHADOW_DY * scale / o.p));
		const int end = o.sx + L.max * (o.sw + o.sg) - o.sg;   /* past the last step */
		const int topg = (int)lroundf(TOP_GAP * scale);

		/* The segments: the light for brightness, the player's accent as
		 * a mark (accent-ink) for the rest, the volume and every hold. The
		 * mark: the segments' color too, SELECT's MENU, the unlock's
		 * padlock and Force Quit's door in the accent from the start; MENU's lines */
		rgb3(col, L.kind == OSDBAR_BRIGHT ? th->light : th->accent_ink);
		rgb3(accent, th->accent_ink);
		rgb3(track, th->track);
		rgb3(surface, th->surface);
		rgb3(edge, th->edge);
		rgb3(ink, th->ink);
		rgb3(warn, th->warning);
		rgb3(dim, th->text_dim);
		rgb3(soft, th->text_soft);
		mixc(btrack, warn, track, 0.72f);
		memset(f, 0, (size_t)w * h * 4 * sizeof f[0]);

		/* The shadow: the pill's own shape a cell or more lower, flat. Then
		 * the pill, its outermost cell the edge */
		for (j = 0; j < o.hc; j++)
			for (i = 0; i < o.wc; i++)
				if (body_d(i, j, o.wc, o.hc, square) < 0)
					fill(&cv, o.x + i * o.p, o.y + (j + dyc) * o.p, o.p, o.p, ink, th->bar_shadow / 255.0f);
		for (j = 0; j < o.hc; j++)
			for (i = 0; i < o.wc; i++) {
				const float d = body_d(i, j, o.wc, o.hc, square);

				if (d >= 0) continue;
				fill(&cv, o.x + i * o.p, o.y + j * o.p, o.p, o.p, d > -1 ? edge : surface, BODY_A);
				if (d > -1 && L.flash > 0.004f)
					fill(&cv, o.x + i * o.p, o.y + j * o.p, o.p, o.p, warn, clampf(L.flash, 0, 1) * BODY_A);
			}
		if (is_level(L.kind)) {
			float bf = 0;

			for (i = 0; i < L.ncells; i++) bf += clampf(L.fill[i], 0, 1);
			sprite(&cv, level_mark(&L), MARK_N, o.mx, o.my, L.muted ? soft : col, 1);
			if (bf > 0.002f) sprite(&cv, boost_mark(&L), MARK_N, o.mx, o.my, warn, 1);
		} else if (hold_mark(&L)) {
			int upto[MARK_N];

			hold_mark_upto(&L, upto);
			sprite_to(&cv, hold_mark(&L), MARK_N, o.mx, o.my, L.kind == OSDBAR_POWER ? col : accent, 1, upto);
		}

		/* One square segment a step, every one the same: none muted, where
		 * the word goes */
		for (i = 0; i < L.max && !L.muted; i++)
			fill(&cv, o.sx + i * (o.sw + o.sg), o.sy, o.sw, o.sh, i < L.level ? col : track, 1);

		/* MENU's hold done: the check past the last segment, coming in as
		 * the pill grows to hold it */
		if (L.kind == OSDBAR_MENU && L.done > 0.004f)
			sprite(&cv, PIXEL_MARKS_SMALL_CHECK, PIXEL_MARKS_SMALL_CHECK_H,
			       end + topg + ((int)lroundf(CHECK_SIZE * scale) - PIXEL_MARKS_SMALL_CHECK_W * o.p) / 2,
			       o.y + (ph - PIXEL_MARKS_SMALL_CHECK_H * o.p) / 2, accent, L.done);

		/* Past the top: its mark, then each boost cell coming out of the
		 * end as the pill grows (its share of the growth past its place),
		 * the first the big charging cell until it settles */
		if (L.ncells > 0 && is_level(L.kind)) {
			const int xb = end + topg;
			const float tick = fmaxf(clampf(L.tick, 0, 1), stretch(L.charge) * 0.6f) * 0.7f;
			const float big = 1 - clampf(L.morph, 0, 1);
			const float room = (o.ext - clampf(L.push, 0, 1) * 6) * scale - topg;
			int off = 0;

			if (tick > 0.004f) {
				const int th2 = (int)lroundf(30 * scale);

				fill(&cv, xb - topg / 2 - o.p / 2, o.y + (ph - th2) / 2, o.p, th2, dim, tick);
			}
			for (i = 0; i < L.ncells; i++) {
				float cwf = o.sw, chf = (SEG_H + 12.0f * (i + 1) / L.ncells) * scale;
				float rev, fv;
				int cw, ch;

				if (i == 0) {
					cwf += (CHARGE_W * scale - cwf) * big;
					chf += (CHARGE_H * scale - chf) * big;
				}
				cw = imax(1, (int)lroundf(cwf));
				ch = imax(1, (int)lroundf(chf));
				if ((ph - ch) & 1) ch++;
				rev = clampf((room - off) / cw, 0, 1);
				fv = clampf(L.fill[i], 0, 1);
				if (i == 0) fv = fmaxf(fv, clampf(L.charge, 0, 1));
				if (rev > 0.004f) {
					fill(&cv, xb + off, o.y + (ph - ch) / 2, (int)lroundf(cw * rev), ch, btrack, 1);
					if (fv > 0.004f)
						fill(&cv, xb + off, o.y + (ph - ch) / 2, (int)lroundf(cw * fminf(rev, fv)), ch, warn, 1);
				}
				off += cw + o.sg;
			}
		}
		}
		painted.valid = true;
		painted.theme = theme;
		painted.w = w;
		painted.h = h;
		painted.scale = scale;
		painted.gen = colors_gen;
		painted.square = square;
		painted.look = L;
	}

	if (alpha < 0) alpha = 0;
	if (alpha > 1) alpha = 1;
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			const float *o = f + ((size_t)y * w + x) * 4;
			float a = o[3] * alpha, k = premul ? alpha : (o[3] > 0 ? 1 / o[3] : 0);
			uint32_t r = (uint32_t)(clampf(o[0] * k, 0, 1) * 255 + 0.5f);
			uint32_t g = (uint32_t)(clampf(o[1] * k, 0, 1) * 255 + 0.5f);
			uint32_t b = (uint32_t)(clampf(o[2] * k, 0, 1) * 255 + 0.5f);
			uint32_t A = (uint32_t)(clampf(a, 0, 1) * 255 + 0.5f);
			px[(size_t)y * stride + x] = A << 24 | r << 16 | g << 8 | b;
		}
}

void osdbar_render(uint32_t *px, int w, int h, int stride, float scale,
                   int theme, int kind, int level, int max, float alpha, bool premul)
{
	osdbar_look l;

	osdbar_look_plain(&l, kind, level, max);
	osdbar_render_look(px, w, h, stride, scale, theme, &l, alpha, premul);
}

/* ---- a level's tile ---------------------------------------------------------
 *
 * Straight into pixels, each box over what was there: a tile is a few flat
 * colors, and an alpha only where the cursor's own ink is thinned. */
typedef struct {
	uint32_t *px;
	int w, h, stride;
	bool bare, premul;
	ds_rgb ground;
} tile_px;

static void tile_box(const tile_px *t, int x, int y, int w, int h, ds_rgb c, unsigned a)
{
	const int x1 = x + w < t->w ? x + w : t->w, y1 = y + h < t->h ? y + h : t->h;
	uint32_t v;
	int i;

	if (!t->bare && a < 255) {
		c.r = (uint8_t)((c.r * a + t->ground.r * (255 - a) + 127) / 255);
		c.g = (uint8_t)((c.g * a + t->ground.g * (255 - a) + 127) / 255);
		c.b = (uint8_t)((c.b * a + t->ground.b * (255 - a) + 127) / 255);
		a = 255;
	}
	if (t->premul) {
		c.r = (uint8_t)((c.r * a + 127) / 255);
		c.g = (uint8_t)((c.g * a + 127) / 255);
		c.b = (uint8_t)((c.b * a + 127) / 255);
	}
	v = a ? a << 24 | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b : 0;
	for (y = imax(0, y); y < y1; y++)
		for (i = imax(0, x); i < x1; i++) t->px[(size_t)y * t->stride + i] = v;
}

static void tile_sprite(const tile_px *t, const char *const *rows, int p, int y0, ds_rgb c)
{
	int x, y;

	for (y = 0; y < MARK_N; y++)
		for (x = 0; rows[y][x]; x++)
			if (rows[y][x] == 'X' || rows[y][x] == 'x')
				tile_box(t, x * p, y0 + y * p, p, p, c, rows[y][x] == 'X' ? 255 : 140);
}

/* A level for a tile of the Quick Settings sheet: the same mark at its
 * step and the same square segments as the pill's. The mark stands at the
 * left, in the middle of the height, and the steps share the rest of the
 * width, a cell clear of the mark. The tile is as wide as it is, so where the
 * pill grows for its boost the steps here draw in and make the room: for the
 * charging cell first, then for all of the boost's. */
void osdbar_render_tile(uint32_t *px, int w, int h, int stride, float scale,
                        int theme, const osdbar_look *look, const ds_rgb *ink, bool bare, bool premul)
{
	const osdbar_look L = norm(look);
	const ds_theme *th;
	const char *const *rows;
	const int n = L.ncells, max = L.max, p = osdbar_cell(scale), mark = MARK_N * p;
	const int sg = imax(1, (int)lroundf(SEG_GAP * scale)), x0 = mark + p, room = w - x0;
	const int sw = (room - sg * (max - 1)) / max;
	const int topg = (int)lroundf(TOP_GAP * scale), big_w = (int)lroundf(CHARGE_W * scale);
	float from, to, bf = 0, charging = 0, open = 0, step;
	osdbar_look plain;
	tile_px t = { px, w, h, stride, bare, premul, { 0, 0, 0 } };
	ds_rgb on, off, warn;
	int cell = 0, sh, i, x, y;

	if (theme < 0 || theme >= DS_THEMES) theme = DS_LIGHT;
	th = colors_on[theme] ? &colors[theme] : &DS_THEME[theme];
	t.ground = th->surface;
	tile_box(&t, 0, 0, w, h, th->surface, bare ? 0 : 255);
	/* the mark of the level itself, not of one on its way there */
	osdbar_look_plain(&plain, L.kind, L.level, max);
	rows = level_mark(&plain);
	if (!rows || w < 1 || h < 1) return;
	on = ink ? *ink : L.kind == OSDBAR_BRIGHT ? th->light : th->accent_ink;
	off = ink ? *ink : th->track;
	warn = ink ? osdbar_boost_on(th) : th->warning;
	/* the mark, then the boost's own part over it in the warning color, as
	 * the pill has it */
	tile_sprite(&t, rows, p, (h - mark) / 2, on);
	for (i = 0; i < n; i++) bf += clampf(L.fill[i], 0, 1);
	if (bf > 0.002f) tile_sprite(&t, boost_mark(&L), p, (h - mark) / 2, warn);
	if (sw < 1) return;

	/* The steps' two ends: at rest what is left of the room is shared before
	 * the first and after the last. With the boost they start at the mark,
	 * and end where the charging cell, or the boost's cells, begin */
	from = (float)((room - (sw * max + sg * (max - 1))) / 2);
	to = from + (sw * max + sg * (max - 1));
	if (n > 0) {
		const int sc = (room - topg - big_w - sg * (max - 1)) / max;
		const int so = (room - topg - sg * (max + n - 2)) / (max + n);

		if (sc > 0 && so > 0) {
			/* the full charging cell is where the opening starts from: the
			 * one gives way to the other */
			open = clampf(L.grow, 0, 1);
			charging = fmaxf(stretch(L.charge), (1 - clampf(L.morph, 0, 1)) * clampf(L.fill[0], 0, 1));
			charging = clampf(charging, 0, 1 - open);
			cell = (room - topg - (so * max + sg * (max - 1)) - sg * (n - 1)) / n;
			to += (sc * max + sg * (max - 1) - to) * charging + (so * max + sg * (max - 1) - to) * open;
			from *= 1 - charging - open;
		}
	}
	sh = imax(1, (int)lroundf(SEG_H * scale));
	if ((h - sh) & 1 && sh > 1) sh--;
	step = (to - from + sg) / max;
	for (i = 0; i < max; i++) {
		const int a = (int)lroundf(from + i * step), b = (int)lroundf(from + (i + 1) * step) - sg;

		tile_box(&t, x0 + a, (h - sh) / 2, imax(1, b - a), sh, i < L.level ? on : off,
		         ink && i >= L.level ? OSDBAR_THIN : 255);
	}

	/* Past the top: its mark, then the cells, coming out of the tile's end as
	 * the steps make the room. Under the cursor each has a frame of its ink,
	 * so the warning reads on every accent */
	if (charging + open <= 0.002f) return;
	x = x0 + (int)lroundf(to) + topg;
	y = (int)lroundf(30 * scale);
	tile_box(&t, x - topg / 2 - p / 2, (h - y) / 2, p, y, ink ? *ink : th->text_dim,
	         (unsigned)lroundf(fmaxf(clampf(L.tick, 0, 1), charging * 0.6f) * 0.7f * 255));
	for (i = 0; i < n; i++) {
		const float big = i ? 0 : 1 - clampf(L.morph, 0, 1);
		const float full = clampf(i ? L.fill[i] : fmaxf(L.fill[0], L.charge), 0, 1);
		const int cw = (int)lroundf(cell + (big_w - cell) * big);
		const float tall = (SEG_H + 12.0f * (i + 1) / n) * scale;
		int ch = imax(1, (int)lroundf(tall + (CHARGE_H * scale - tall) * big));

		if ((h - ch) & 1) ch++;
		y = (h - ch) / 2;
		if (ink) {
			/* the frame a mark's cell thick, and thinner on a cell too narrow
			 * for it: a level with half a row has them so */
			const int e = imax(1, cw < 4 * p ? cw / 4 : p);

			tile_box(&t, x, y, cw, ch, *ink,
			         (unsigned)lroundf(OSDBAR_THIN + (255 - OSDBAR_THIN) * (big > 0 ? 1 : full)));
			tile_box(&t, x + e, y + e, cw - 2 * e, ch - 2 * e, *ink, 0);
			tile_box(&t, x + e, y + e, (int)lroundf((cw - 2 * e) * full), ch - 2 * e, warn, 255);
		} else {
			ds_rgb dim = warn;

			dim.r = (uint8_t)lroundf(warn.r + (th->track.r - warn.r) * 0.72f);
			dim.g = (uint8_t)lroundf(warn.g + (th->track.g - warn.g) * 0.72f);
			dim.b = (uint8_t)lroundf(warn.b + (th->track.b - warn.b) * 0.72f);
			tile_box(&t, x, y, cw, ch, dim, 255);
			tile_box(&t, x, y, (int)lroundf(cw * full), ch, warn, 255);
		}
		x += cw + sg;
	}
}

/* The way in is the design's `out` curve, the quintic ease-out every arrival
 * uses (DESIGN.md 8): 87% of the way there a third into the time, so a press
 * shows at once and then settles. The way out is its `fade`, linear, the
 * opacity of something going away. */
bool osdbar_envelope(uint32_t since_shown, uint32_t since_change,
                     float *alpha, float *rise)
{
	float in = ds_out((float)since_shown / OSDBAR_IN_MS);
	float out = 1;

	if (since_change >= OSDBAR_HOLD_MS + OSDBAR_OUT_MS) return false;
	if (since_change > OSDBAR_HOLD_MS)
		out = 1 - (float)(since_change - OSDBAR_HOLD_MS) / OSDBAR_OUT_MS;
	*alpha = (in < out ? in : out);
	*rise = (1 - in) * OSDBAR_RISE;
	return true;
}

uint32_t osdbar_next_change(uint32_t since_shown, uint32_t since_change)
{
	if (since_shown < OSDBAR_IN_MS || since_change >= OSDBAR_HOLD_MS) return 0;
	return OSDBAR_HOLD_MS - since_change;
}
