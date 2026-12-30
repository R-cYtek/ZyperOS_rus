/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CODEPAGE_H
#define ZYPEROS_CODEPAGE_H

/* The page with a code to scan, one component for every screen that lets a
 * phone or a computer in (DESIGN.md 11.16): Zyper at the top left with the
 * title and what the page waits for beside him, the code's large tile, and
 * beside it down to the tile's foot a column of parts, each what the page
 * gives it. Share Screen's (src/sharepanel.c), Wi-Fi File Transfer's
 * (src/xfer_screen.c) and Private Network's sign-in (src/mesh_screen.c). */

#include <SDL.h>
#include <stdbool.h>

#include "app.h"
#include "ds/page.h"
#include "hotfit.h"
#include "menu.h"
#include "menumotion.h"

/* What the line under the title does: nothing, three dots going round after
 * it as the page waits, one dot, still, as somebody is there, or in
 * **warning** what went wrong */
typedef enum { CODEPAGE_STILL, CODEPAGE_WAITS, CODEPAGE_HERE, CODEPAGE_WARN } codepage_state;

typedef struct {
	const char *title;
	const char *sub;             /* the line under it, or "" */
	codepage_state state;
	const char *qr;              /* the code's text; "" before there is one: the same tile, empty */
	bool open;                   /* the page's own marks hide it (Share Screen's); any other is hidden
	                              * whole from a recording and from who watches */
	codepage_part part[CODEPAGE_PARTS];   /* the column beside the code, top to bottom (hotfit.h) */
	int n;
	int step_now;                /* the step to do now, from 1, those before it done; 0 for steps that
	                              * all stand alike */
	int warn;                    /* the part whose words are in **warning**, from 1; 0 for none */
	bool dim;                    /* the code at a quarter, not to scan yet, and how far what it waits */
	int percent;                 /* for is, a bar at the tile's foot */
	int quiet;                   /* modules of light round the code, 0 for HOT_QUIET; a panel's low tile
	                              * has one less, so its code is larger */
	const char *legend;          /* the keys, packed (keyhints_legend) */
} codepage;

/* The whole page, ground and all, at rest; `now` is its clock */
void codepage_draw(app *a, const codepage *p, unsigned now);

/* The same as a panel is shown (panel_show, PANEL_CODE), for a page that opens
 * over the shelf: it comes in and goes as every panel does, and the copy that
 * leaves has all of it. codepage_panel draws it from its rows. */
void codepage_show(app *a, const codepage *p);
void codepage_panel(app *a, const char *heading, const menu_row *rows, int n, mm_pose pose);

/* A flow's other pages, those with no code: the same top, so Zyper stands at
 * one height through all of them, and the frame of what stands under it, one
 * edge for the whole page. With no `sub` the title is on two lines where it
 * is wider than the page, and so is a `sub` that is. */
ds_page_frame codepage_page(app *a, const char *title, const char *sub, codepage_state st, unsigned now);
/* ...in two, for a page whose title comes last: its ground and frame, and
 * Zyper with the title and its line */
ds_page_frame codepage_ground(app *a);
void codepage_head(app *a, const char *title, const char *sub, codepage_state st, unsigned now);

/* ---- its parts, for a panel that has a code in it ---- */

/* The tile, `side` across, with the page's code as large as it holds, or
 * empty; and the column of its parts from `top` to `tall` under it, for a
 * `room` this wide. Of the page only `qr`, `open` and `dim`, or the parts, are
 * read. */
void codepage_tile(SDL_Renderer *r, const codepage *p, int x, int y, int side);
void codepage_column(SDL_Renderer *r, const codepage *p, int x, int top, int room, int tall, unsigned now);
/* How that column stands (hotfit_column_of), before it is drawn */
void codepage_column_of(const codepage *p, int room, int tall, hotfit_column *c);
/* The page's first name on one line with its value where the column is too
 * full (hotfit_close_up) */
void codepage_close_up(codepage *p, int room, int tall);

/* A PIN, a key a digit, from (x, y): **raised** in an **edge** frame, the digit
 * in **title** **text**, as the browser's four boxes take it (its size, and
 * the places of the page: src/hotfit.h) */
void codepage_pin(SDL_Renderer *r, int x, int y, const char *pin);
int codepage_pin_w(const char *pin);

#endif
