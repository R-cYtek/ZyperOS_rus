/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHAREPANEL_H
#define ZYPEROS_SHAREPANEL_H

/* Share Screen's pages (DESIGN.md 11.96), drawn: the code a phone scans, with
 * the address and the PIN beside it (codepage_draw, src/codepage.h); the list of places the
 * handheld can be shown in, a phone or a computer first and then each TV
 * found; and a TV's own page, the handheld and the TV with a line between
 * them and three rows under it. Pages as src/ds/page.h has them, Zyper beside
 * the title, with the art of design/pixel/ (src/meshart.h). What they
 * say and what a button does is src/shareview_screen.c's.
 *
 * Opened, closed and kept for the way out as every panel is (PANEL_SHARE):
 * the page's look and words travel in the panel's rows, so the copy that
 * leaves draws the same page. */

#include "app.h"
#include "keyhints.h"
#include "menu.h"
#include "menumotion.h"

enum {
	SHAREPANEL_TV   = 1u << 0,   /* a TV's page; else the list of places */
	SHAREPANEL_WAIT = 1u << 1,   /* the ring that goes round, before the line under the title, or in the list before the note */
	SHAREPANEL_WARN = 1u << 2,   /* the line under the title in **warning** */
	SHAREPANEL_LIVE = 1u << 3,   /* the TV shows the handheld: the line between them runs */
	SHAREPANEL_GONE = 1u << 4,   /* it does not, and will not: the TV steps back */
	SHAREPANEL_CODE = 1u << 5,   /* the code's page; with SHAREPANEL_GONE what went wrong, a phone in the TV's place */
	SHAREPANEL_HERE = 1u << 6,   /* somebody watches */
	SHAREPANEL_HIDE = 1u << 7,   /* the code is hidden from who watches too: a TV does, as well */
};

/* The places a list holds: a phone or a computer, and TVFIND_MAX TVs */
#define SHAREPANEL_ROWS 9

typedef struct {
	unsigned look;               /* SHAREPANEL_* */
	const char *sub;             /* the line under the title, on two lines where it needs them */
	const char *name;            /* the TV's name (private_name) for the %s in `sub`; NULL where it has none */
	const char *note, *more;     /* under the list or the art, and in the list a second line; NULL for none */
	/* A place's name and the line under it, the first a phone or a computer
	 * and the rest TVs; or a TV's page's rows, a name and a value; or the
	 * code's page's two: the code's text ("" while there is none) and the
	 * address, and the PIN's word (or why there is none) and the PIN */
	menu_row rows[SHAREPANEL_ROWS];
	int n, sel;
	key_hint keys[3];
	int nkeys;
	unsigned every;              /* the held repeat the cursor moves on (in_held_every) */
} sharepanel;

/* A page opens: its focus starts where it is, with no glide from another's */
void sharepanel_fresh(void);
/* One frame of it, through panel_show */
void sharepanel_show(app *a, const sharepanel *p);
/* The page from the panel's rows, at `pose` (src/main.c: panel_show, snap_draw) */
void screenshare_panel(app *a, const char *heading, const menu_row *rows, int n, int sel, unsigned look, mm_pose pose);

#endif
