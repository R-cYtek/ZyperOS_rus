/* SPDX-License-Identifier: GPL-3.0-only */
/* See pixvinyl.h. */
#include "platform.h"
#include "pixvinyl.h"

#include "vinyl.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float r, g, b; } pc;

static const pc WHITE = { 255, 255, 255 }, BLACK = { 0, 0, 0 };
/* The outline: near black round the dark record, and the dark navy the
 * home's art has round a light thing (src/pixtape.c's) */
static const pc INK_DARK = { 9, 9, 11 }, INK_LIGHT = { 42, 46, 58 };
/* The tonearm's materials, the smooth drawing's (src/vinyl.c) */
static const pc WEIGHT = { 74, 76, 71 }, STEEL = { 184, 184, 176 };
static const pc TUBE_ON_LIGHT = { 141, 139, 132 }, TUBE_ON_DARK = { 201, 201, 194 };
static const pc HEAD_ON_LIGHT = { 85, 87, 79 }, HEAD_ON_DARK = { 228, 226, 216 };

/* The 4 x 4 ordered dither's thresholds (src/pixtape.c's) */
static const float BAYER[4][4] = {
	{ 0.5f / 16, 8.5f / 16, 2.5f / 16, 10.5f / 16 }, { 12.5f / 16, 4.5f / 16, 14.5f / 16, 6.5f / 16 },
	{ 3.5f / 16, 11.5f / 16, 1.5f / 16, 9.5f / 16 }, { 15.5f / 16, 7.5f / 16, 13.5f / 16, 5.5f / 16 },
};

static pc mixc(pc a, pc b, float t)
{
	return (pc){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

static pc role(ds_rgb c) { return (pc){ (float)c.r, (float)c.g, (float)c.b }; }

static pc hex(unsigned rgb)
{
	return (pc){ (float)(rgb >> 16 & 255), (float)(rgb >> 8 & 255), (float)(rgb & 255) };
}

/* A picture of cells, RGBA bytes */
typedef struct { int w, h; unsigned char *p; } cells;

static void put(cells *c, int i, int j, pc col)
{
	unsigned char *d;

	if (i < 0 || j < 0 || i >= c->w || j >= c->h) return;
	d = c->p + ((size_t)j * (size_t)c->w + (size_t)i) * 4;
	d[0] = (unsigned char)lroundf(col.r < 0 ? 0 : col.r > 255 ? 255 : col.r);
	d[1] = (unsigned char)lroundf(col.g < 0 ? 0 : col.g > 255 ? 255 : col.g);
	d[2] = (unsigned char)lroundf(col.b < 0 ? 0 : col.b > 255 ? 255 : col.b);
	d[3] = 255;
}

/* A disc of `rad` cells round (mx, my), a cell in it when its middle is:
 * `ink` its outline (the cells with one outside beside them), then a ring
 * a cell wide of `lit` up and left and `shade` down and right, then `fill`
 * (NULL: whatever `fn` gives for the cell's distance, angle and place) */
typedef pc (*tone_fn)(void *ctx, float d, float a, int i, int j);

static void disc(cells *c, float mx, float my, float rad, pc ink, pc lit, pc shade, const pc *fill, tone_fn fn,
                 void *ctx)
{
	const int i0 = (int)floorf(mx - rad) - 1, i1 = (int)ceilf(mx + rad) + 1;
	const int j0 = (int)floorf(my - rad) - 1, j1 = (int)ceilf(my + rad) + 1;
	int i, j;

	for (j = j0; j <= j1; j++)
		for (i = i0; i <= i1; i++) {
			const float dx = (float)i + 0.5f - mx, dy = (float)j + 0.5f - my, d = hypotf(dx, dy);

			if (d > rad) continue;
			if (hypotf(dx + (dx < 0 ? -1.0f : 1.0f), dy) > rad || hypotf(dx, dy + (dy < 0 ? -1.0f : 1.0f)) > rad)
				put(c, i, j, ink);
			else if (d > rad - 2.0f && rad >= 4.0f)
				put(c, i, j, dx + dy < 0 ? lit : shade);
			else
				put(c, i, j, fill ? *fill : fn(ctx, d, atan2f(dy, dx), i, j));
		}
}

/* ---- the record's face ------------------------------------------------------------ */

typedef struct { pc vinyl; int tracks; pv_tex *tex; } face_ctx;

static SDL_Color tint(pc c)
{
	return (SDL_Color){ (Uint8)lroundf(c.r), (Uint8)lroundf(c.g), (Uint8)lroundf(c.b), 255 };
}

/* Cache only the cells that disc() paints as grooves. Invert the
 * original wedge falloff once per cell. Its dither threshold and
 * distance from the spindle fix the angle at which it lights up. */
static void groove_cell(pv_tex *t, float d, float a, int i, int j, pc base, pc lit)
{
	const float r = d / (VIN_R / PV_CELL);
	const float fall = r < 0.45f ? 0 : r < 0.8f ? (r - 0.45f) / 0.35f : 1 - (r - 0.8f) * 3;
	const float threshold = BAYER[j & 3][i & 3];
	const float half = threshold < 0.9f * fall ? 0.42f - 0.30f * threshold / (0.9f * fall) : 0;
	const int ring = (int)d;
	const float deg = 180.0f / (float)M_PI;

	if (ring >= PV_RINGS) return;
	t->groove[t->count] = (pv_cell){
		.i = (short)i, .j = (short)j, .next = t->ring[ring], .a = a * deg, .half = half * deg,
		.lit = tint(lit),
		.light = { tint(mixc(base, WHITE, 0.34f)), tint(mixc(lit, WHITE, 0.34f)) },
		.dark = { tint(mixc(base, BLACK, 0.30f)), tint(mixc(lit, BLACK, 0.30f)) },
	};
	t->ring[ring] = t->count++;
}

/* The still texture keeps the two groove tones and the dark gaps. */
static pc face_tone(void *ctx, float d, float a, int i, int j)
{
	const face_ctx *f = ctx;
	const float out = VIN_GROOVE_OUT / PV_CELL, in = VIN_GROOVE_IN / PV_CELL;
	const float v = ((int)floorf(d) & 1) ? 0.10f : 0.0f;
	const pc base = mixc(f->vinyl, WHITE, v);
	/* Keep a one-cell gap up to eight songs. Beyond that, keep the
	 * same fraction of each song as on the eight-song record: full
	 * cells would meet and leave no groove for either reflection. */
	const float half_gap = fminf(0.5f, 4.0f / f->tracks);
	const int k = (int)lroundf((out - d) * f->tracks / (out - in));

	if (d > out || d < in) return mixc(f->vinyl, BLACK, 0.12f);
	if (k > 0 && k < f->tracks && fabsf(d - (out - (out - in) * k / f->tracks)) < half_gap)
		return mixc(f->vinyl, BLACK, 0.30f);
	if (f->tex) groove_cell(f->tex, d, a, i, j, base, mixc(f->vinyl, WHITE, 0.26f + v));
	return base;
}

/* A cell of the label: inside its ring */
static bool in_label(int i, int j)
{
	return hypotf((float)i + 0.5f - PV_CX, (float)j + 0.5f - PV_CY) <= VIN_LABEL_R / PV_CELL - 0.5f;
}

/* The platter, the record on it with a hole for the label, and the
 * tonearm's base */
static bool still_cells(cells *c, pv_tex *tex, const ds_theme *th, bool dark, unsigned vinyl, int tracks)
{
	const pc raised = role(th->raised), ground = role(th->surface);
	const pc ink = dark ? INK_DARK : INK_LIGHT;
	const float a = VIN_PIVOT_A * (float)M_PI / 180.0f;
	const float px = PV_CX + VIN_PIVOT_D * cosf(a) / PV_CELL, py = PV_CY + VIN_PIVOT_D * sinf(a) / PV_CELL;
	face_ctx f = { hex(vinyl), tracks < 1 ? 1 : tracks, tex };
	const pc lit = mixc(f.vinyl, WHITE, 0.30f), shade = mixc(f.vinyl, BLACK, 0.35f);
	int i, j;

	c->w = PV_W;
	c->h = PV_H;
	if (!(c->p = calloc((size_t)PV_W * PV_H, 4))) return false;
	if (tex) {
		if (!(tex->groove = malloc((size_t)PV_W * PV_H * sizeof *tex->groove))) {
			free(c->p);
			c->p = NULL;
			return false;
		}
		tex->count = 0;
		for (i = 0; i < PV_RINGS; i++) tex->ring[i] = -1;
	}
	/* The platter half a cell wider than its millimetres, so a whole ring
	 * of it shows between its outline and the record's all the way round */
	disc(c, PV_CX, PV_CY, VIN_PLATTER_R / PV_CELL + 0.5f, ink, mixc(raised, WHITE, 0.30f),
	     mixc(raised, BLACK, 0.16f), &raised, NULL, NULL);
	disc(c, PV_CX, PV_CY, VIN_R / PV_CELL, INK_DARK, lit, shade, NULL, face_tone, &f);
	disc(c, px, py, 34.0f / PV_CELL, ink, mixc(ground, WHITE, 0.25f), mixc(ground, BLACK, 0.16f), &ground, NULL,
	     NULL);
	/* The label shows through a hole, so its edge is these cells whatever
	 * the renderer makes of a turned disc's */
	for (j = 0; j < PV_H; j++)
		for (i = 0; i < PV_W; i++)
			if (in_label(i, j)) memset(c->p + ((size_t)j * PV_W + (size_t)i) * 4, 0, 4);
	return true;
}

/* Over the label: its edge, a ring of the vinyl's shade a cell wide, and
 * the spindle's steel, lit up and left */
static bool top_cells(cells *c, unsigned vinyl)
{
	const float lab = VIN_LABEL_R / PV_CELL;
	const pc shade = mixc(hex(vinyl), BLACK, 0.45f);
	int i, j;

	c->w = PV_W;
	c->h = PV_H;
	if (!(c->p = calloc((size_t)PV_W * PV_H, 4))) return false;
	for (j = 0; j < PV_H; j++)
		for (i = 0; i < PV_W; i++) {
			const float d = hypotf((float)i + 0.5f - PV_CX, (float)j + 0.5f - PV_CY);

			if (d > lab - 0.5f && d <= lab + 0.6f) put(c, i, j, shade);
		}
	put(c, PV_CX - 1, PV_CY - 1, mixc(STEEL, WHITE, 0.35f));
	put(c, PV_CX, PV_CY - 1, STEEL);
	put(c, PV_CX - 1, PV_CY, STEEL);
	put(c, PV_CX, PV_CY, mixc(STEEL, BLACK, 0.35f));
	return true;
}

/* ---- the tonearm ----------------------------------------------------------------- */

/* Pointing right from its pivot at (ARM_PX, ARM_PY) cells: the
 * counterweight behind it, the tube two cells thick, lit along its top,
 * the headshell a block with its outline, the needle's place ARM_L from
 * the pivot; the bearing over the pivot */
#define ARM_PX 7
#define ARM_PY 4
#define ARM_W  52
#define ARM_H  8

static void block(cells *c, int i0, int j0, int w, int h, pc body, const pc *ink)
{
	int i, j;

	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			const bool rim = i == 0 || j == 0 || i == w - 1 || j == h - 1;

			if (ink && rim) put(c, i0 + i, j0 + j, *ink);
			else if (j == (ink ? 1 : 0) || i == (ink ? 1 : 0)) put(c, i0 + i, j0 + j, mixc(body, WHITE, 0.28f));
			else if (j == h - (ink ? 2 : 1) || i == w - (ink ? 2 : 1)) put(c, i0 + i, j0 + j, mixc(body, BLACK, 0.28f));
			else put(c, i0 + i, j0 + j, body);
		}
}

static bool arm_cells(cells *c, const ds_theme *th, bool dark)
{
	const pc tube = dark ? TUBE_ON_DARK : TUBE_ON_LIGHT, head = dark ? HEAD_ON_DARK : HEAD_ON_LIGHT;
	const pc ink = dark ? INK_DARK : INK_LIGHT, edge = role(th->edge);
	const int needle = ARM_PX + (int)lroundf(VIN_ARM_L / PV_CELL);
	int i;

	c->w = ARM_W;
	c->h = ARM_H;
	if (!(c->p = calloc((size_t)ARM_W * ARM_H, 4))) return false;
	/* Solid blocks with no outline: turned on the pivot a cell-wide line
	 * breaks, and a block lit along its top stays a block */
	block(c, 0, ARM_PY - 2, 4, 4, WEIGHT, NULL);
	for (i = 4; i < needle - 5; i++) {
		put(c, i, ARM_PY - 1, mixc(tube, WHITE, 0.25f));
		put(c, i, ARM_PY, mixc(tube, BLACK, 0.25f));
	}
	block(c, needle - 6, ARM_PY - 2, 8, 4, head, NULL);
	block(c, ARM_PX - 2, ARM_PY - 2, 4, 4, edge, NULL);
	(void)ink;
	return true;
}

static SDL_Texture *texture_of(SDL_Renderer *r, cells *c)
{
	SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, c->w, c->h);

	if (t) {
		SDL_UpdateTexture(t, NULL, c->p, c->w * 4);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
	}
	free(c->p);
	c->p = NULL;
	return t;
}

/* ---- what turns with the record ---------------------------------------------------- */

/* The print of a label with no cover: a name and two lines under it, and a
 * side's mark each side of the spindle, in lighter tones of the vinyl */
#define PRINT 17

static bool print_cells(cells *c, unsigned vinyl)
{
	static const char *const ROW[PRINT] = {
		".................", ".................", ".................", ".....#######.....", ".......###.......",
		".................", ".................", ".................", "..##.........##..", "..##.........##..",
		".................", ".................", "....#########....", ".................", "......#####......",
		".................", ".................",
	};
	const pc paper = mixc(hex(vinyl), WHITE, 0.22f), ink = mixc(hex(vinyl), WHITE, 0.62f);
	int i, j;

	c->w = c->h = PRINT;
	if (!(c->p = calloc((size_t)PRINT * PRINT, 4))) return false;
	for (j = 0; j < PRINT; j++)
		for (i = 0; i < PRINT; i++) put(c, i, j, ROW[j][i] == '#' ? ink : paper);
	return true;
}

/* Dust, light, and a scuff or two with its dark side: each on a ring of
 * cells, from `at` degrees for `span`. Uneven all the way round, so that no
 * turn of it looks like another. */
static const struct { unsigned char ring; short at, span; bool dark; } MARK[] = {
	{ 24, 12, 3, false }, { 21, 40, 14, false }, { 18, 71, 4, false }, { 23, 97, 3, false }, { 15, 118, 5, false },
	{ 20, 133, 4, false }, { 24, 160, 10, false }, { 13, 185, 6, false }, { 17, 204, 16, false }, { 22, 229, 3, false },
	{ 19, 252, 4, false }, { 24, 266, 3, false }, { 14, 291, 5, false }, { 21, 312, 4, false }, { 23, 331, 12, false },
	{ 16, 346, 4, false }, { 22, 41, 11, true }, { 18, 206, 13, true }, { 24, 333, 9, true },
};
#define MARKS ((int)(sizeof MARK / sizeof *MARK))
/* A fixed-size batch keeps the stack bounded, including on a single
 * long song with no gaps. Flush a full batch without dropping cells. */
#define PV_BATCH 160
typedef struct {
	SDL_Vertex v[PV_BATCH * 4];
	int idx[PV_BATCH * 6], n;
} pv_batch;

static void flush_cells(SDL_Renderer *r, pv_batch *b)
{
	if (b->n) SDL_RenderGeometry(r, NULL, b->v, b->n * 4, b->idx, b->n * 6);
	b->n = 0;
}

static void draw_cell(SDL_Renderer *r, pv_batch *b, const pv_cell *c, SDL_Color col)
{
	int q, n = b->n++;

	for (q = 0; q < 4; q++)
		b->v[n * 4 + q] = (SDL_Vertex){ { (float)(c->i + (q & 1)), (float)(c->j + (q >> 1)) }, col, { 0, 0 } };
	for (q = 0; q < 6; q++) b->idx[n * 6 + q] = n * 4 + "\0\1\2\2\1\3"[q];
	if (b->n == PV_BATCH) flush_cells(r, b);
}

/* Both angles are in [-180, 180]. The other wedge is half a turn away. */
static bool in_light(const pv_cell *c, float mid)
{
	float off = fabsf(c->a - mid);

	if (off > 180.0f) off = 360.0f - off;
	return off < c->half || 180.0f - off < c->half;
}

static void surface(SDL_Renderer *r, const pv_tex *t, float ang)
{
	const float mid = remainderf(ang - 2.0f * 180.0f / (float)M_PI, 360.0f);
	pv_batch b;
	int m, k;

	b.n = 0;
	for (k = 0; k < t->count; k++) {
		const pv_cell *c = &t->groove[k];

		if (in_light(c, mid)) draw_cell(r, &b, c, c->lit);
	}
	for (m = 0; m < MARKS; m++)
		for (k = t->ring[MARK[m].ring]; k >= 0; k = t->groove[k].next) {
			const pv_cell *c = &t->groove[k];
			const int lit = in_light(c, mid);

			if (fmodf(c->a - ang - (float)MARK[m].at + 1080.0f, 360.0f) >= (float)MARK[m].span) continue;
			draw_cell(r, &b, c, MARK[m].dark ? c->dark[lit] : c->light[lit]);
		}
	flush_cells(r, &b);
}

/* ---- the textures ----------------------------------------------------------------- */

void pv_free(pv_tex *t)
{
	if (t->still) SDL_DestroyTexture(t->still);
	if (t->top) SDL_DestroyTexture(t->top);
	if (t->arm) SDL_DestroyTexture(t->arm);
	if (t->stage) SDL_DestroyTexture(t->stage);
	if (t->print) SDL_DestroyTexture(t->print);
	free(t->groove);
	memset(t, 0, sizeof *t);
}

bool pv_cells(const ds_theme *th, bool dark, unsigned vinyl, int tracks, unsigned char *out)
{
	cells c = { 0 };

	if (!still_cells(&c, NULL, th, dark, vinyl, tracks)) return false;
	memcpy(out, c.p, (size_t)PV_W * PV_H * 4);
	free(c.p);
	return true;
}

bool pv_ready(SDL_Renderer *r, pv_tex *t, const ds_theme *th, bool dark, unsigned vinyl, int tracks)
{
	cells c = { 0 };

	if (tracks < 1) tracks = 1;
	if (t->made && t->dark == dark && t->vinyl == vinyl && t->tracks == tracks &&
	    !memcmp(&t->raised, &th->raised, sizeof t->raised) && !memcmp(&t->edge, &th->edge, sizeof t->edge) &&
	    !memcmp(&t->ground, &th->surface, sizeof t->ground))
		return true;
	pv_free(t);
	t->raised = th->raised;
	t->edge = th->edge;
	t->ground = th->surface;
	t->dark = dark;
	t->vinyl = vinyl;
	t->tracks = tracks;
	if (still_cells(&c, t, th, dark, vinyl, tracks)) t->still = texture_of(r, &c);
	if (top_cells(&c, vinyl)) t->top = texture_of(r, &c);
	if (arm_cells(&c, th, dark)) t->arm = texture_of(r, &c);
	if (print_cells(&c, vinyl)) t->print = texture_of(r, &c);
	t->stage = SDL_CreateTexture(r, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, PV_W, PV_H);
	if (t->stage) {
		SDL_SetTextureBlendMode(t->stage, SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(t->stage, SDL_ScaleModeNearest);
	}
	t->made = t->still && t->top && t->arm && t->stage && t->print;
	if (!t->made) pv_free(t);
	return t->made;
}

/* The label: the cover as a disc of triangles whose picture turns, as the
 * smooth record's, a cell a texel */
#define LABEL_STEPS 32

static void label(SDL_Renderer *r, SDL_Texture *cover, float rad, float ang)
{
	SDL_Vertex v[LABEL_STEPS + 1];
	int idx[LABEL_STEPS * 3], i;
	const float turn = ang * (float)M_PI / 180.0f;
	const SDL_Color white = { 255, 255, 255, 255 };

	v[0] = (SDL_Vertex){ { PV_CX, PV_CY }, white, { 0.5f, 0.5f } };
	for (i = 0; i < LABEL_STEPS; i++) {
		const float a = 2.0f * (float)M_PI * (float)i / LABEL_STEPS;

		v[i + 1] = (SDL_Vertex){ { PV_CX + rad * cosf(a), PV_CY + rad * sinf(a) }, white,
		                         { 0.5f + 0.5f * cosf(a - turn), 0.5f + 0.5f * sinf(a - turn) } };
		idx[i * 3] = 0;
		idx[i * 3 + 1] = 1 + i;
		idx[i * 3 + 2] = 1 + (i + 1) % LABEL_STEPS;
	}
	SDL_RenderGeometry(r, cover, v, LABEL_STEPS + 1, idx, LABEL_STEPS * 3);
}

void pv_draw(SDL_Renderer *r, pv_tex *t, int cx, int cy, SDL_Texture *cover, float ang, float arm_deg)
{
	const float a = VIN_PIVOT_A * (float)M_PI / 180.0f;
	const float px = PV_CX + VIN_PIVOT_D * cosf(a) / PV_CELL, py = PV_CY + VIN_PIVOT_D * sinf(a) / PV_CELL;
	SDL_Texture *was = SDL_GetRenderTarget(r);
	SDL_Rect view, clip;
	bool clipped = SDL_RenderIsClipEnabled(r);
	float sx, sy;

	if (!t->made) return;
	ang = fmodf(ang, 360.0f);
	SDL_RenderGetScale(r, &sx, &sy);
	SDL_RenderGetViewport(r, &view);
	SDL_RenderGetClipRect(r, &clip);
	if (SDL_SetRenderTarget(r, t->stage) != 0) return;
	/* A cell a texel: at 1, the whole stage */
	SDL_RenderSetScale(r, 1.0f, 1.0f);
	SDL_RenderSetViewport(r, NULL);
	SDL_RenderSetClipRect(r, NULL);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	/* The label first: the record's hole over it is what cuts it round */
	label(r, cover ? cover : t->print, VIN_LABEL_R / PV_CELL, ang);
	SDL_RenderCopy(r, t->still, NULL, NULL);
	surface(r, t, ang);
	SDL_RenderCopy(r, t->top, NULL, NULL);
	SDL_RenderCopyExF(r, t->arm, NULL, &(SDL_FRect){ px - ARM_PX, py - ARM_PY, ARM_W, ARM_H }, arm_deg,
	                  &(SDL_FPoint){ ARM_PX, ARM_PY }, SDL_FLIP_NONE);
	SDL_SetRenderTarget(r, was);
	SDL_RenderSetScale(r, sx, sy);
	/* The screen's own viewport comes back with it; a picture's (a list's
	 * preview drawn into its own) is put back */
	if (was) {
		SDL_RenderSetViewport(r, &view);
		if (clipped) SDL_RenderSetClipRect(r, &clip);
	}
	SDL_RenderCopy(r, t->stage, NULL, &(SDL_Rect){ cx - PV_CX * PV_CELL, cy - PV_CY * PV_CELL, PV_W * PV_CELL,
	                                                PV_H * PV_CELL });
}
