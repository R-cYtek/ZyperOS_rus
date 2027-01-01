/* SPDX-License-Identifier: GPL-3.0-only */
/* Where Quick Settings opens from (DESIGN.md 11.61, "In a game too"): SELECT
 * on a launcher screen, MENU again from its first menu, or MENU+SELECT in
 * the game, the last two over the game as Diatom paused it, and SELECT in the
 * menu over a port, which is a launcher of its own (port_menu_main). The sheet itself
 * is src/quick.h's; this is what stands round it: what it is over, the way
 * POWER goes from there, and how its caller goes on.
 *
 * Until sheet_door is called there is none: SELECT opens MP4 everywhere and
 * RUN does not offer Diatom MENU+SELECT, which then stays the game's. */
#ifndef ZYPEROS_SHEETDOOR_H
#define ZYPEROS_SHEETDOOR_H

#include "app.h"
#include "panel.h"

typedef enum {
	SHEET_HOME,   /* the home, a page, a menu */
	SHEET_GAME,   /* a game that Diatom holds paused */
	SHEET_PORT    /* a program of its own, stopped as its menu stops it */
} sheet_where;

/* Runs the sheet over the screen as it is, until it has gone; nothing where
 * it has nothing to show */
typedef void (*sheet_fn)(app *a, sheet_where w);

/* The door opened, once, as the launcher starts; `games`: over a paused game
 * and a port too. Without it SELECT in the in-game menu stays MP4 */
void sheet_door(sheet_fn open, bool games);
bool sheet_opens(sheet_where w);
/* What the launcher is over now */
sheet_where sheet_place(void);

/* What SELECT opens: the sheet where its door is open, else MP4, over
 * `over`'s backdrop and with its power rule. page_select's (src/panel.h), and
 * nobody else's: SELECT_BACK, SELECT_RESUME or SELECT_GONE */
select_end select_open(app *a, const menu_style *over, void *ctx);
/* Whether SELECT or a first menu's MENU opens it in this pass. On the shelf, and
 * wherever it is MP4, at the press; on a page or a menu the pass after, once
 * the frame that is under the sheet has been drawn and kept (mk_frame_ask):
 * nothing else could draw the page there. A button pressed meanwhile is the
 * page's, and no sheet comes, then or on the page after it. `page`: the menu
 * asking (its style), NULL a full page. On a page the sheet opened SELECT is
 * denied: the sheet is up. In MP4 it opens as anywhere, over MP4's screens */
bool select_now(app *a, bool shelf, const menu_style *page);
/* A fresh MENU release on the first menu is a sheet request, not Back. */
bool sheet_menu_press(const app *a, const menu_style *page);
/* The opening press was read, and its frame is on its way */
bool select_waits(void);
/* Direct opening over a backdrop, without a parent menu. */
select_end sheet_open(app *a, const menu_style *over, void *ctx);

/* ---- for MP4's own screens (mp4_quick, src/nowplaying_screen.h) ---- */

/* What a sheet over MP4 left for the screen of MP4's that is up next. The
 * menus and pages between them close (SELECT_RESUME) */
typedef enum {
	SHEET_ASKS_NOTHING,
	SHEET_ASKS_NOW,     /* its Song tile: Now Playing, until sheet_mp4_now */
	SHEET_ASKS_CLOSE    /* MP4 closes: a recording begins with the paused game, or the
	                     * shelf is wanted (sheet_shelf) */
} sheet_asks;
sheet_asks sheet_mp4_asks(void);
void sheet_mp4_now(void);

/* ---- for the sheet, and a page it opens, while it is up ---- */

/* The screen it is over, drawn into the target that is set, with its secret's
 * mark on the frame (src/private.h): the page's kept frame, the paused game,
 * or the shelf */
void sheet_under(app *a);
/* POWER pressed, Auto Off, or Power Off's tile answered: the way off of what
 * it is over. The sheet closes */
void sheet_power(app *a);
/* The footer and the exit action must agree, including over a paused game. */
bool sheet_over_menu(void);
/* MENU on the sheet itself also closes the menu below it. False on a
 * direct opening, including Diatom's MENU+SELECT. */
bool sheet_close_menu(void);
/* The Song tile: the sheet closes, and MP4 opens over what it was over and
 * with its power rule, as SELECT opens it with no sheet. On a sheet over MP4
 * it is MP4's Now Playing */
void sheet_mp4(void);
/* A page that ran after the sheet goes on on the shelf itself (Share Games'
 * Send, which picks games there): every page and menu the sheet was over
 * closes, MP4 too */
void sheet_shelf(void);
/* Auto Off was changed on the sheet: a paused game counts its own time, so it
 * is told the new one */
void sheet_auto_off(const app *a);
/* Asked each pass: whether the sheet must go now, the launcher quitting, the
 * game told to stop from outside, or POWER pressed on a page it opened */
bool sheet_ends(app *a);
/* What it is over, for a page it opens: its backdrop and its power rule, and
 * `ctx` theirs if requested; NULL over a screen that has none */
const menu_style *sheet_over(void **ctx);

#endif
