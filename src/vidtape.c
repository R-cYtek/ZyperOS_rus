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

/* The controls come and go as the films' do with the effect off */
_Static_assert(DECK_STAYS_MS == DS_MS_HOLD_CONTROLS && DECK_IN_MS == DS_MS_QUICK && DECK_OUT_MS == DS_MS_FADE_OUT, "the player's times");

/* Diatom's file of drawn words is for a program with no font. This one has
 * them all, and draws a line of another script as it needs it (vidtape_word). */
bool tapewords_on(void) { return false; }
const tape_word *tapewords_find(const char *key, size_t len, int line, bool plain)
{
	(void)key;
	(void)len;
	(void)line;
	(void)plain;
	return NULL;
}

/* ---- on and off ------------------------------------------------------------------ */

static struct { bool read, on[VT_OF]; } g_set;
static const char *const KEY[VT_OF] = { "videovhs", "clipvhs", "recordingvhs" };

bool vidtape_on(vt_of what)
{
	if (!g_set.read) {
		g_set.read = true;
		for (int i = 0; i < VT_OF; i++) g_set.on[i] = db_get_int(db_dev(), KEY[i], i == VT_OF_CLIP) != 0;
	}
	return g_set.on[what];
}

void vidtape_turn(vt_of what)
{
	g_set.on[what] = !vidtape_on(what);
	db_set_int(db_dev(), KEY[what], g_set.on[what]);
}

/* ---- a line of words, drawn ------------------------------------------------------- */

#define DRAWN 48
#define WORD  96

static struct { char s[WORD]; tape_word w; uint8_t *px; unsigned used; } g_drawn[DRAWN];
static unsigned g_use;

const tape_word *vidtape_word(const char *s)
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

/* ---- the picture ------------------------------------------------------------------- */

static SDL_Texture *g_tex;

static struct {
	bool     still, menu;
	unsigned at;                    /* the last frame */
	double   rise;                  /* Details, eased */
	char     head[WORD], row[24][2][WORD];
	bool     dead[24];
	int      rows, sel;
} V;

void vidtape_reset(bool still)
{
	memset(&V, 0, sizeof V);
	V.still = still;
	V.at = plat_now_ms();
	deck_reset(still, V.at);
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

/* Details over the controls: as many rows as there is room for under the
 * counter, about the cursor */
static void menu_over(uint64_t ms)
{
	const int most = V.rows < 10 ? V.rows : 10, first = V.sel < most ? 0 : V.sel - most + 1;
	const int H = 100 + most * 31, y0 = DECK_H - (int)(V.rise * H);
	const char *const say[4] = { T(S_CONTROLS_BACK), V.row[V.sel][1][0] ? T(S_KEYHINT_CHANGE) : T(S_KEYHINT_CHOOSE) };
	int i;

	if (V.rise <= .01) return;
	for (i = 0; i < 2; i++) ui_fit_drawn(say[i]);
	box(0, DECK_W, y0, DECK_H, 8, 14, 96, .97);
	box(0, DECK_W, y0, y0 + 3, 230, 230, 240, .9);
	small_line(V.head, false, y0 + 18, 50, ms, 0);
	for (i = 0; i < most; i++) {
		const int n = first + i, ry = y0 + 52 + i * 31;
		char up[2][DECK_WORD];
		run line[2];

		if (n == V.sel) box(8, DECK_W - 8, ry - 8, ry + 21, 44, 74, 214, 1);
		line[0] = (run){ n == V.sel ? "> " : "  ", 2, NULL };
		line[1] = words_of(V.row[n][0], up[0], 30);
		small(line, 2, false, ry, ms, V.dead[n] ? .55 : 0);
		small_line(V.row[n][1], true, ry, 20, ms, V.dead[n] ? .55 : 0);
	}
	small_keys(DECK_KEY, say, 1, y0 + H - 32, ms, 0);
}

bool vidtape_draw(SDL_Renderer *r, deck_view *v, const SDL_Rect *pic, const SDL_Rect *src)
{
	const unsigned now = plat_now_ms();
	const double kx = (double)DECK_W / ZYPEROS_SCREEN_W, ky = (double)DECK_H / ZYPEROS_SCREEN_H;
	uint32_t *page = deck_page();
	const uint32_t *done;
	const char *cut;
	char time[16];
	int i;

	if (!g_tex && (g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, DECK_W, DECK_H)))
		SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);
	if (!page || !g_tex) return false;
	V.rise = V.still ? V.menu : nearer(V.rise, V.menu, now - V.at < 100 ? now - V.at : 100, DS_MS_MOVE);
	V.at = now;
	mp4v_pixels(page, DECK_W, DECK_H, &(SDL_Rect){ (int)lround(pic->x * kx), (int)lround(pic->y * ky), (int)lround(pic->w * kx), (int)lround(pic->h * ky) }, src);
	mmss(time, sizeof time, v->at);
	v->time = time;
	v->en = i18n_lang() == LANG_EN;
	v->word = vidtape_word;
	v->over = menu_over;
	v->rise = V.rise;
	/* No text of ui.c's, so said to the host's check here */
	for (i = 0; i < DECK_KEYS; i++)
		if (v->say[i] && v->say[i][0]) ui_fit_drawn(v->say[i]);
	if (!(done = deck_draw(v, now))) return false;
	if ((cut = deck_cut()) && V.still) fprintf(stderr, "i18n: cut: %s\n", cut);
	SDL_UpdateTexture(g_tex, NULL, done, DECK_W * 4);
	plat_video_under(g_tex, NULL, &(SDL_Rect){ 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H }, (SDL_Color){ 0, 0, 0, 255 });
	return true;
}
