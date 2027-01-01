/* SPDX-License-Identifier: GPL-3.0-only */
/* See footline.h */
#include "footline.h"

#include <string.h>

#include "app.h"
#include "home.h"
#include "keyhints_draw.h"
#include "ui.h"

#define EDGE 64                          /* the players' own (NPV_X) */
#define ROOM (ZYPEROS_SCREEN_W - 2 * EDGE)

enum { AT_B, AT_A, AT_THIRD, AT_MENU, AT_Y, AT_X, PLACES };
/* Of a line 896 wide; X ends at its right end */
static const int LEFT[AT_X] = { 0, 124, 250, 462, 611 };

static int place_of(const char *key)
{
	return !strcmp(key, "B") ? AT_B : !strcmp(key, "A") ? AT_A : !strcmp(key, "MENU") ? AT_MENU
	     : !strcmp(key, "Y") ? AT_Y : !strcmp(key, "X") ? AT_X : AT_THIRD;
}

void footline_draw(SDL_Renderer *r, const key_hint *h, int n, int cy, Uint8 alpha)
{
	const key_hint *in[PLACES] = { NULL };
	key_hint sorted[PLACES];
	int x[PLACES], end = -DS_HINTS_GAP, i, k = 0;
	bool fits = true;

	for (i = 0; i < n; i++)
		if (h[i].label && h[i].label[0]) in[place_of(h[i].key)] = &h[i];
	for (i = 0; i < PLACES; i++) {
		int w;

		if (!in[i]) continue;
		sorted[k++] = *in[i];
		w = page_hint_width(in[i]->key, in[i]->label, false);
		x[i] = i == AT_X ? ROOM - w : LEFT[i] * ROOM / 896;
		if (x[i] < end + DS_GRID * 2) fits = false;
		end = x[i] + w;
	}
	if (end > ROOM) fits = false;
	if (!fits) {
		keyhints_draw(r, sorted, k, EDGE, ZYPEROS_SCREEN_W - EDGE, cy, KEYHINTS_SPREAD, true, alpha);
		return;
	}
	for (i = 0; i < PLACES; i++)
		if (in[i]) page_hint_fade(r, in[i]->key, in[i]->label, EDGE + x[i], cy, false, false, alpha);
}
