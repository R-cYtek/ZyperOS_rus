/* SPDX-License-Identifier: GPL-3.0-only */
#include "quickart_tex.h"

#include "ds/layout.h"
#include "ds/tiles.h"
#include "theme.h"
#include "platform.h"

#include <math.h>
#include <stdlib.h>

#define MOST 64   /* drawings, as many as src/quickart.c has or more */

static SDL_Renderer *g_r;
static SDL_Texture *g_tex[MOST][QUICKART_TONES];

void quickart_forget(void)
{
	int i, t;

	for (i = 0; i < MOST; i++)
		for (t = 0; t < QUICKART_TONES; t++) {
			if (g_tex[i][t]) SDL_DestroyTexture(g_tex[i][t]);
			g_tex[i][t] = NULL;
		}
	g_r = NULL;
}

static SDL_Texture *tex_of(SDL_Renderer *r, int i, quickart_tone tone)
{
	const quickart *q = quickart_get(i);
	SDL_Texture *t;
	uint32_t *px;
	int x, y;

	if (!q || i >= MOST) return NULL;
	/* another renderer than they were made on drops them all */
	if (g_r && g_r != r) quickart_forget();
	g_r = r;
	if (g_tex[i][tone]) return g_tex[i][tone];
	if (!(px = calloc((size_t)q->w * (size_t)q->h, sizeof *px))) return NULL;
	for (y = 0; y < q->h; y++)
		for (x = 0; x < q->w && q->rows[y][x]; x++)
			px[y * q->w + x] = quickart_cell(q->rows[y][x], tone, (ds_rgb){ 0, 0, 0 });
	t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, q->w, q->h);
	if (t) {
		SDL_UpdateTexture(t, NULL, px, q->w * (int)sizeof *px);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
	}
	free(px);
	return g_tex[i][tone] = t;
}

/* `px` pixels a cell, its left top at (x, y) pixels */
static void put(SDL_Renderer *r, SDL_Texture *t, const quickart *q, float x, float y, int px, float k, int alpha)
{
	const SDL_FRect to = { roundf(x) / k, roundf(y) / k, (float)(q->w * px) / k, (float)(q->h * px) / k };

	SDL_SetTextureAlphaMod(t, (Uint8)alpha);
	SDL_RenderCopyF(r, t, NULL, &to);
}

void quickart_draw(SDL_Renderer *r, int i, quickart_tone tone, float cx, float cy, int box, int alpha)
{
	SDL_Texture *t = tex_of(r, i, tone);
	const quickart *q = quickart_get(i);
	float k = 1.0f, ky = 1.0f;
	int px;

	if (!t) return;
	SDL_RenderGetScale(r, &k, &ky);
	if (k <= 0.0f) k = 1.0f;
	px = quickart_px(q->w > q->h ? q->w : q->h, box, k);
	put(r, t, q, cx * k - (float)(q->w * px) / 2.0f, cy * k - (float)(q->h * px) / 2.0f, px, k, alpha);
}

float quickart_switch_draw(SDL_Renderer *r, int i, float right, float cy, float k)
{
	const quickart *q = quickart_get(i);
	SDL_Texture *t = r ? tex_of(r, i, QUICKART_COLOR) : NULL;
	int px;

	if (!q) return 0.0f;
	if (k <= 0.0f) k = 1.0f;
	px = quickart_px(20, DS_QUICK_ART, k);
	if (t) put(r, t, q, right * k - (float)(q->w * px), cy * k - (float)(q->h * px) / 2.0f, px, k, 255);
	return (float)(q->w * px) / k;
}

void quickart_mark_draw(SDL_Renderer *r, int mark, int cx, int cy, bool lit)
{
	const quickart_tone tone = mark & DS_LIST_DISABLED ? QUICKART_GRAY : lit ? QUICKART_LIT : QUICKART_COLOR;

	quickart_draw(r, (mark & ~DS_LIST_FLAGS) - QUICKART_MARK, tone, (float)cx, (float)cy, DS_QUICK_ART, 255);
	if (mark & DS_LIST_SWITCH) {
		const float right = (float)ZYPEROS_SCREEN_W - cx + 48;
		const int i = quickart_switch((mark & DS_LIST_ON) != 0, lit, theme_index() == DS_DARK);
		float k, ky;

		SDL_RenderGetScale(r, &k, &ky);
		quickart_switch_draw(r, i, right, (float)cy, k);
	}
}
