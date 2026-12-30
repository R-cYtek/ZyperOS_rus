/* SPDX-License-Identifier: GPL-3.0-only */
/* A QR code on its tile, and words on whole lines. See hotpanel.h; the page
 * round the code is src/codepage.c's. */
#include <stdio.h>
#include <string.h>

#include "design.h"
#include "ds/layout.h"
#include "hotfit.h"
#include "hotpanel.h"
#include "linebreak.h"
#include "platform.h"
#include "private.h"
#include "qr.h"
#include "ui.h"

/* The code for `text`, made once and kept until the text changes: it changes
 * once a screen. Two kept, for a screen with two codes (About's last page,
 * the Discord's and the tip's), the one used longer ago made again. */
static int code(const char *text, const unsigned char **mods)
{
	static unsigned char m[2][QR_SIZE_MAX * QR_SIZE_MAX];
	static char made[2][192];
	static int size[2], last;
	int k;

	if (!text) text = "";
	for (k = 0; k < 2; k++)
		if (size[k] && !strcmp(made[k], text)) break;
	if (k == 2) {
		k = !last;
		snprintf(made[k], sizeof made[k], "%s", text);
		size[k] = qr_encode(text, m[k]);
	}
	last = k;
	*mods = m[k];
	return size[k];
}

int hotpanel_code_side(const char *qr, int module)
{
	const unsigned char *m;

	return (code(qr, &m) + 2 * HOT_QUIET) * module;
}

int hotpanel_code_modules(const char *qr)
{
	const unsigned char *m;

	return code(qr, &m);
}

/* The tile `side` units across, framed in the theme's **edge** as every
 * surface is, and the code's `n` modules of `module` units centred on it: ink
 * on Beard's surface in both themes, since a phone's camera reads dark on
 * light */
static void draw_tile(SDL_Renderer *r, int x, int y, int side, int module, int n, const unsigned char *m)
{
	const ds_rgb paper = DS_THEME[DS_LIGHT].surface, ink = theme()->ink;
	int i, j, k, ox = x + (side - n * module) / 2, oy = y + (side - n * module) / 2;
	SDL_Rect t = { x, y, side, side }, in = { x + DS_FRAME, y + DS_FRAME,
	                                         side - 2 * DS_FRAME, side - 2 * DS_FRAME };

	ui_round_rect(r, &t, DS_RADIUS_ROW, ui_col(theme()->edge, 255));
	ui_round_rect(r, &in, DS_RADIUS_ROW - DS_FRAME, ui_col(paper, 255));
	if (!n) return;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, 255);
	/* A run of dark modules in a row is one rectangle */
	for (j = 0; j < n; j++)
		for (i = 0; i < n; i = k) {
			if (!m[j * n + i]) { k = i + 1; continue; }
			for (k = i; k < n && m[j * n + k]; k++) { }
			SDL_RenderFillRect(r, &(SDL_Rect){ ox + i * module, oy + j * module, (k - i) * module, module });
		}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

void hotpanel_code_in_open(SDL_Renderer *r, int x, int y, int side, int module, const char *qr)
{
	const unsigned char *m;
	const int n = code(qr, &m);

	draw_tile(r, x, y, side, module, n, m);
}

void hotpanel_code_none(SDL_Renderer *r, int x, int y, int side) { draw_tile(r, x, y, side, 1, 0, NULL); }

int hotpanel_lines(SDL_Renderer *r, int x, int y, int room, int cap, const char *text, SDL_Color c)
{
	char lines[HOT_LINES][LB_LINE];
	const int n = ui_fill_lines(ui_font(UI_F_META), text, room, cap < HOT_LINES ? cap : HOT_LINES, lines);

	for (int i = 0; i < n; i++) ui_text(r, ui_font(UI_F_META), lines[i], x, ui_line_y(UI_F_META, y + i * DS_LINE_META), -1, c);
	if (n > 1) ui_fit_drawn(private_plain(text));    /* drawn in lines, said whole to the host's check */
	return n;
}
