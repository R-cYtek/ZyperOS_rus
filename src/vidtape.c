/* SPDX-License-Identifier: GPL-3.0-only */
/* See vidtape.h */
#include "vidtape.h"

#include "../diatom/src/tapelook.c"

#include "db.h"
#include "theme.h"
#include "i18n.h"
#include "mp4video.h"
#include "nowplaying_screen.h"
#include "platform.h"
#include "ui.h"

/* Diatom's file of drawn words is for a program with no font. This one has
 * them all, and draws a line of another script as it needs it (drawn). */
bool tapewords_on(void) { return false; }
const tape_word *tapewords_find(const char *key, size_t len, int line, bool plain)
{
	(void)key;
	(void)len;
	(void)line;
	(void)plain;
	return NULL;
}

/* The look is settled for 320 x 240. It is run on every second dot, four
 * times, and is itself with twice the detail: a video is seen on a whole
 * screen, not a game's picture. */
#define HW 640
#define HH 480
#define LW 320
#define LH 240
#define STILL_NOISE 1000         /* a still picture's noise, as Diatom's STILL_MS */
#define FADE        400

/* ---- on and off ------------------------------------------------------------------ */

static struct { bool read, on[2]; } g_set;
static const char *const KEY[2] = { "videovhs", "clipvhs" };

bool vidtape_on(bool clip)
{
	if (!g_set.read) {
		g_set.read = true;
		g_set.on[0] = db_get_int(db_dev(), KEY[0], 0) != 0;
		g_set.on[1] = db_get_int(db_dev(), KEY[1], 1) != 0;
	}
	return g_set.on[clip];
}

void vidtape_turn(bool clip)
{
	g_set.on[clip] = !vidtape_on(clip);
	db_set_int(db_dev(), KEY[clip], g_set.on[clip]);
}

/* ---- a line of words -------------------------------------------------------------- */

#define DRAWN 48
#define WORD  96

static struct { char s[WORD]; tape_word w; uint8_t *px; unsigned used; } g_drawn[DRAWN];
static unsigned g_use;

/* `s` in the interface's own face, for what the recorder's letters have not */
static const tape_word *drawn(const char *s)
{
	int i, old = 0, x, y;
	SDL_Surface *raw, *a;
	TTF_Font *f;

	for (i = 0; i < DRAWN; i++) {
		if (g_drawn[i].px && !strcmp(g_drawn[i].s, s)) { g_drawn[i].used = ++g_use; return &g_drawn[i].w; }
		if (g_drawn[i].used < g_drawn[old].used) old = i;
	}
	if (!(f = ui_face_at(32, true)) || !(raw = ui_text_surface(f, s, (SDL_Color){ 255, 255, 255, 255 }))) return NULL;
	a = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(raw);
	if (!a) return NULL;
	free(g_drawn[old].px);
	g_drawn[old].px = malloc((size_t)a->w * (size_t)a->h);
	if (g_drawn[old].px) {
		const int cap = ui_cap_height(f), top = TTF_FontAscent(f) - cap + ui_text_overhang(f, s);

		for (y = 0; y < a->h; y++)
			for (x = 0; x < a->w; x++)
				g_drawn[old].px[y * a->w + x] = ((const uint32_t *)(const void *)((const uint8_t *)a->pixels + y * a->pitch))[x] >> 24;
		snprintf(g_drawn[old].s, sizeof g_drawn[old].s, "%s", s);
		g_drawn[old].w = (tape_word){ a->w, a->h, top > 0 ? top : 0, cap, g_drawn[old].px };
		g_drawn[old].used = ++g_use;
	}
	SDL_FreeSurface(a);
	return g_drawn[old].px ? &g_drawn[old].w : NULL;
}

/* `s` as a run: the recorder's capitals, kept in `up`, or drawn. A letter
 * that differs only by its case is the same recorder's letter. */
static run line_of(const char *s, char up[WORD], int most)
{
	run r = { up, 0, NULL };
	const char *p;

	snprintf(up, WORD, "%s", s ? s : "");
	for (p = up; *p; p++)
		if ((unsigned char)*p >= 128) {
			r.m = drawn(up);
			if (r.m) { r.n = (int)strlen(up); return r; }
			break;
		}
	for (r.n = 0; up[r.n]; r.n++) up[r.n] = (unsigned char)up[r.n] < 128 ? (char)toupper((unsigned char)up[r.n]) : ' ';
	if (most > 3 && r.n > most) { memcpy(up + most - 3, "...", 4); r.n = most; }
	return r;
}

/* Small letters lose most of their light in the smear: put twice */
static void small(const run *r, int n, bool right, int y, uint64_t ms, double gone)
{
	if (n < 1 || (n == 1 && !r[0].n)) return;
	words(r, n, right, y, 1, HW, HH, ms, gone);
	words(r, n, right, y, 1, HW, HH, ms, gone);
}
static void small_line(const char *s, bool right, int y, int most, uint64_t ms, double gone)
{
	char up[WORD];
	const run r = line_of(s, up, most);

	small(&r, 1, right, y, ms, gone);
}

/* Up to four keys and their words, each at a place of its own that no other
 * word moves */
#define COL (14 * LETTER)
static void small_keys(const char *const key[4][2], int y, uint64_t ms, double gone)
{
	static const char SPACE[] = "                                                    ";
	char up[8][WORD];
	run r[12];
	int i, n = 0, at = 0;

	for (i = 0; i < 4; i++) {
		int pad;

		if (!key[i][0] || !key[i][1] || !key[i][1][0]) continue;
		pad = (i * COL - at) / LETTER;
		if (pad < 1 && at) pad = 1;
		if (pad > 0) { r[n++] = (run){ SPACE, pad, NULL }; at += pad * LETTER; }
		r[n] = line_of(key[i][0], up[2 * i], 0);
		at += r[n].n * LETTER;
		n++;
		{
			char spaced[WORD];

			snprintf(spaced, sizeof spaced, " %s", key[i][1]);
			r[n] = line_of(spaced, up[2 * i + 1], 0);
		}
		at += r[n].m ? drawn_w(r[n].m, 14.0) : r[n].n * LETTER;
		n++;
	}
	small(r, n, false, y, ms, gone);
}

/* ---- the picture ------------------------------------------------------------------- */

static uint32_t *g_px, *g_hi, *g_sub, *g_out;     /* the picture with its words, in halves, and done */
static SDL_Texture *g_tex;

static struct {
	vt_kind  kind;
	bool     begun, still;
	unsigned since, at;             /* the kind began; the last frame */
	double   worn, show, rise;      /* eased */
	bool     menu;
	char     head[WORD], row[24][2][WORD];
	bool     dead[24];
	int      rows, sel;
} V;

void vidtape_reset(bool still)
{
	const bool begun = V.begun;

	memset(&V, 0, sizeof V);
	V.begun = begun;
	V.still = still;
	V.since = V.at = plat_now_ms();
	tape_begin();
}

void vidtape_menu(const ds_bottom_menu *m)
{
	V.menu = m != NULL;
	if (!m) return;                    /* its words stay as it goes down */
	snprintf(V.head, sizeof V.head, "%s", m->title ? m->title : "");
	V.rows = m->nrows < 24 ? m->nrows : 24;
	V.sel = m->sel;
	for (int i = 0; i < V.rows; i++) {
		snprintf(V.row[i][0], WORD, "%s", m->row[i].word ? m->row[i].word : "");
		snprintf(V.row[i][1], WORD, "%s", m->row[i].value ? m->row[i].value : "");
		V.dead[i] = m->row[i].dead;
	}
}

static void box(int x0, int x1, int y0, int y1, int r, int g, int b, double a)
{
	const int k = (int)(a * 256.0);
	int x, y;

	for (y = y0 < 0 ? 0 : y0; y < y1 && y < HH; y++)
		for (x = x0; x < x1; x++) {
			uint32_t *p = g_px + (size_t)y * HW + x, c = *p;

			*p = ((c >> 16 & 255) * (uint32_t)(256 - k) + (uint32_t)(r * k)) >> 8 << 16 |
			     ((c >> 8 & 255) * (uint32_t)(256 - k) + (uint32_t)(g * k)) >> 8 << 8 |
			     ((c & 255) * (uint32_t)(256 - k) + (uint32_t)(b * k)) >> 8;
		}
}

/* The time bar: straight whatever the tape does, and lit as the words are
 * (words, tapelook.c): smeared sideways, red and blue to each side, a ghost,
 * grain, and their flicker at the same moment */
#define BAR_H 24
static void lit_bar(const vt_view *v, double on, uint64_t ms)
{
	static float m[BAR_H][HW];
	const int tick = (int)(ms / 50), f = T.noise[(int)(ms / 70) & (NOISE - 1)], x0 = 28, x1 = HW - 28, len = x1 - x0, Y = 450;
	const float a = (f < 31 ? .6f : .82f + .18f * (float)f / 255.f) * (float)on;
	const double L = v->len > 0 ? v->len : 1;
	const int at = x0 + (int)(clamp(v->at / L, 0, 1) * len);
	const int from = x0 + (int)(clamp(v->from / L, 0, 1) * len), to = x0 + (int)(clamp(v->to / L, 0, 1) * len);
	int x, y, c;

	if (on < .01 || v->len <= 0) return;
	for (y = 0; y < BAR_H; y++)
		for (x = 0; x < HW; x++) {
			const bool part = v->to > 0 && x >= from && x <= to;
			float one = 0;

			if (y >= 9 && y < 15 && x >= x0 && x < x1) one = x < at ? .9f : part ? .58f : .27f;
			if (v->to > 0 && ((x >= from && x < from + 2) || (x >= to && x < to + 2)) && y >= 5 && y < 19) one = .95f;
			if (x >= at - 3 && x <= at + 3 && y >= 3 && y < 21) one = 1.15f;
			m[y][x] = one;
		}
#define B(Q, P) ((P) < 0 || (P) >= HW || (Q) < 0 || (Q) >= BAR_H ? 0.f : m[Q][P])
#define SOFTLY(P) (B(y, (P) - 4) * .1f + B(y, (P) - 2) * .18f + B(y, P) * .26f + B(y, (P) + 2) * .18f + B(y, (P) + 4) * .1f + (B(y - 2, P) + B(y + 2, P)) * .12f)
	/* A soft dark bed, so what is not played yet shows on a bright picture */
	for (y = 0; y < BAR_H; y++)
		for (x = x0 - 16; x < x1 + 16; x++) {
			const float in = fminf(1, fminf((float)(y + 1), (float)(BAR_H - y)) / 7.f) * fminf(1, fminf((float)(x - x0 + 17), (float)(x1 + 16 - x)) / 14.f);
			const float d = 1 - .78f * in * (float)on;
			uint32_t *q = &g_out[(Y + y) * HW + x], p = *q;

			*q = (uint32_t)((float)(p >> 16 & 255) * d) << 16 | (uint32_t)((float)(p >> 8 & 255) * d) << 8 | (uint32_t)((float)(p & 255) * d);
		}
	for (y = 0; y < BAR_H; y++)
		for (x = 8; x < HW - 4; x++) {
			const float e = fminf(1, SOFTLY(x - 6) + SOFTLY(x) + SOFTLY(x + 6) + B(y - 4, x) * .3f + B(y + 4, x) * .3f);
			uint32_t p, o = 0;
			float dark, grain;

			if (e < .01f && B(y, x - 12) <= 0) continue;
			p = g_out[(Y + y) * HW + x];
			dark = 1 - fminf(.8f, e * .85f) * a;
			grain = (.74f + .26f * (float)T.noise[((x >> 2) + (y >> 1) * 131 + tick * 613) & (NOISE - 1)] / 255.f) * a * ((y >> 1) & 1 ? .84f : 1.f);
			for (c = 0; c < 3; c++) {
				const float k = fminf(.96f, (SOFTLY(x + (c - 1) * 4) * .75f + SOFTLY(x) * .4f + SOFTLY(x - 12) * .18f) * grain);

				o |= (uint32_t)((float)(p >> (c * 8) & 255) * dark * (1 - k) + (c ? 238.f : 250.f) * k) << (c * 8);
			}
			g_out[(Y + y) * HW + x] = o;
		}
#undef SOFTLY
#undef B
}

static bool ready(SDL_Renderer *r)
{
	if (!g_px) g_px = calloc(HW * HH, sizeof *g_px);
	if (!g_hi) g_hi = malloc(HW * HH * sizeof *g_hi);
	if (!g_sub) g_sub = malloc(LW * LH * sizeof *g_sub);
	if (!g_out) g_out = malloc(HW * HH * sizeof *g_out);
	if (!g_tex) {
		g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, HW, HH);
		if (g_tex) SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);
	}
	return g_px && g_hi && g_sub && g_out && g_tex;
}

/* Towards `to` over about `ms`, whatever the frame rate */
static double nearer(double v, double to, double dt, double ms)
{
	v += (to - v) * (1.0 - exp(-dt * 3.0 / ms));
	return fabs(v - to) < .004 ? to : v;
}

bool vidtape_draw(SDL_Renderer *r, const vt_view *v)
{
	static const char *const TOP[] = { "PLAY >", "STILL", "JOG", "REW <<", "FF >>", "SLOW >" };
	const unsigned now = plat_now_ms();
	const uint64_t ms = now % 3600000u;
	const double dt = now - V.at < 100 ? now - V.at : 100, kx = (double)HW / ZYPEROS_SCREEN_W, ky = (double)HH / ZYPEROS_SCREEN_H;
	const bool winds = v->kind == VT_REW || v->kind == VT_FF, sets = v->kind >= VT_SET_START;
	const bool stands = v->kind == VT_STILL || v->kind == VT_JOG || sets;
	double gone, ui_gone, foot = 1, k, passed;
	char under[16], top[WORD], name[40];
	tape_look l;
	uint32_t *raw;
	size_t cap;
	int i, j, x, y, ow, oh;

	if (!ready(r)) return false;
	if (v->kind != V.kind || !V.begun) {
		if (winds && V.kind != VT_REW && V.kind != VT_FF) tape_begin();
		V.kind = v->kind;
		V.since = V.still ? now - STILL_NOISE - FADE : now;
	}
	V.at = now;
	passed = now - V.since;
	if (V.still) {
		V.worn = v->kind == VT_REW ? .6 : 0;
		V.show = 1;
		V.rise = V.menu;
	} else {
		V.worn = nearer(V.worn, v->kind == VT_REW ? tape_worn(tape_speed((uint64_t)passed)) : 0, dt, 600);
		V.show = nearer(V.show, winds || v->kind == VT_SLOW ? 1 : v->ctl, dt, DS_MS_QUICK);
		V.rise = nearer(V.rise, V.menu, dt, DS_MS_MOVE);
	}

	/* The picture, black around it, every other line a little darker */
	mp4v_pixels(g_px, HW, HH, &(SDL_Rect){ (int)lround(v->pic.x * kx), (int)lround(v->pic.y * ky), (int)lround(v->pic.w * kx), (int)lround(v->pic.h * ky) }, &v->src);
	if (!winds)
		for (y = 2; y < HH; y += 4)
			for (i = 0; i < HW * 2; i++) {
				uint32_t *p = &g_px[y * HW + i];

				*p -= *p >> 3 & 0x1f1f1f;
			}

	if (!V.begun) {
		/* The noise and the memory of the look, made at its first picture */
		const tape_look none = { 0 };

		if (!tape_draw(g_px, LW, LH, HW * 4, 4, &none, 0, &ow, &oh)) return false;
		V.begun = true;
	}
	/* The words' own page: tapelook.c puts them in T.raw, of its own size */
	raw = T.raw;
	cap = T.cap;
	if (cap < HW * HH) {
		float *t = realloc(T.text, HW * HH * sizeof *t);
		uint32_t *a = realloc(T.raw, HW * HH * sizeof *a), *b = realloc(T.out, HW * HH * sizeof *b);

		if (t) T.text = t;
		if (a) T.raw = a;
		if (b) T.out = b;
		if (!t || !a || !b) return false;
		cap = T.cap = HW * HH;
		raw = T.raw;
	}
	T.raw = g_px;

	gone = winds || v->kind == VT_SLOW || sets ? 0 : v->kind == VT_JOG ? clamp((passed - STILL_NOISE) / FADE, 0, 1) : 1 - V.show;
	ui_gone = winds || (v->kind == VT_JOG && v->ctl <= 0) ? 1 : fmax(1 - V.show, V.rise);
	small_line(v->title, false, 30, 36, ms, ui_gone);
	if (ui_gone < 1) {
		for (y = 0; y < 74; y++)
			box(0, HW, 380 + y, 381 + y, 0, 0, 0, .72 * (1 - ui_gone) * (y < 10 ? y / 10. : y > 64 ? (74 - y) / 10. : 1));
		small_keys(&v->key[0], 394, ms, ui_gone);
		small_keys(&v->key[4], 422, ms, ui_gone);
	}
	if (V.rise > .01) {
		/* As many rows as there is room for under the counter, about the cursor */
		const int most = V.rows < 10 ? V.rows : 10, first = V.sel < most ? 0 : V.sel - most + 1;
		const int H = 100 + most * 31, y0 = HH - (int)(V.rise * H);
		const char *const keys[4][2] = { { "B", T(S_CONTROLS_BACK) }, { "A", V.row[V.sel][1][0] ? T(S_KEYHINT_CHANGE) : T(S_KEYHINT_CHOOSE) } };

		box(0, HW, y0, HH, 8, 14, 96, .97);
		box(0, HW, y0, y0 + 3, 230, 230, 240, .9);
		small_line(V.head, false, y0 + 18, 50, ms, 0);
		for (i = 0; i < most; i++) {
			const int n = first + i, ry = y0 + 52 + i * 31;
			char up[2][WORD];
			run line[2];

			if (n == V.sel) box(8, HW - 8, ry - 8, ry + 21, 44, 74, 214, 1);
			line[0] = (run){ n == V.sel ? "> " : "  ", 2, NULL };
			line[1] = line_of(V.row[n][0], up[0], 30);
			small(line, 2, false, ry, ms, V.dead[n] ? .55 : 0);
			small_line(V.row[n][1], true, ry, 20, ms, V.dead[n] ? .55 : 0);
		}
		small_keys(keys, y0 + H - 32, ms, 0);
	}
	memcpy(g_hi, g_px, HW * HH * sizeof *g_hi);
	T.raw = raw;

	mmss(under, sizeof under, v->at);
	if (v->kind == VT_SLOW || (v->kind == VT_PLAY && fabs(v->rate - 1) > .01)) {
		if (fabs(v->rate - .5) < .01) snprintf(under, sizeof under, "1/2X");
		else snprintf(under, sizeof under, "%gX", v->rate);
	}
	k = winds ? .7 : v->kind == VT_STILL || v->kind == VT_JOG || v->kind == VT_SLOW ? 1 : 0;
	tape_name(v->title ? v->title : "", name, sizeof name, 24);
	{
		char up[WORD];
		const run said = line_of(v->kind == VT_SET_START ? T(S_TAPE_SET_START) : v->kind == VT_SET_END ? T(S_TAPE_SET_END) : TOP[v->kind], up, 0);

		snprintf(top, sizeof top, "%s", up);
		if (said.m) {
			/* Drawn words, larger, on the page all four are taken from */
			T.raw = g_hi;
			words(&said, 1, true, 28, 2, HW, HH, ms, gone);
			T.raw = raw;
			top[0] = 0;
		}
	}
	l = (tape_look){ .k = k, .worn = V.worn, .forward = v->kind != VT_REW, .top = top, .under = under, .foot = winds ? name : NULL,
	                 .slow = !winds, .slow_ms = (uint64_t)passed, .gone = gone, .foot_gone = winds ? 0 : foot,
	                 .still = stands ? STILL_NOISE : 0, .still_y = .5 };
	for (j = 0; j < 2; j++)
		for (i = 0; i < 2; i++) {
			const uint32_t *o;

			for (y = 0; y < LH; y++) {
				const uint32_t *from = &g_hi[(2 * y + j) * HW + i];

				for (x = 0; x < LW; x++) g_sub[y * LW + x] = from[2 * x];
			}
			if (!(o = tape_draw(g_sub, LW, LH, LW * 4, 4, &l, ms, &ow, &oh))) return false;
			for (y = 0; y < LH; y++) {
				uint32_t *to = &g_out[(2 * y + j) * HW + i];

				for (x = 0; x < LW; x++) to[2 * x] = o[y * LW + x] | 0xff000000u;
			}
		}
	lit_bar(v, fmax(0, 1 - V.rise * 3) * (winds || stands ? 1 : V.show), ms);
	for (i = 0; i < HW * HH; i++) g_out[i] |= 0xff000000u;
	SDL_UpdateTexture(g_tex, NULL, g_out, HW * 4);
	plat_video_under(g_tex, NULL, &(SDL_Rect){ 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H }, (SDL_Color){ 0, 0, 0, 255 });
	return true;
}
