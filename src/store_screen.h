/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STORE_SCREEN_H
#define ZYPEROS_STORE_SCREEN_H

/* The store (DESIGN.md 11.103 to 11.105; docs/apps.md): what A on Get Apps
 * opens. A page on the ground under the status corner, its four tabs where
 * a shelf has its heading, the List view's rows at the left with an app's
 * icon where a game has its small card, and the app under the cursor at the
 * right. A opens an app's page (src/store_page.c).
 *
 * Nothing here checks a signature or fetches a file: zystore does both
 * (src/store_run.h), and this draws what it kept on the card. It asks for a
 * new list as it opens and shows the kept one meanwhile. */
#include "app.h"
#include "appshelf.h"
#include "pace.h"
#include "store_model.h"
#include "store_run.h"

#include <stdbool.h>

/* A on Get Apps, and A on Apps on the home of a handheld that starts none
 * yet (apps_closed, src/apps_screen.h): there it is the one page that says
 * so, which B and MENU leave. The press's sound is the caller's. */
void store_open(app *a);

/* An app's page (11.104): from a row of the store, and from the Apps shelf,
 * X on an app. `update`: Stopped App's Update led here, and the safe
 * version is asked for at once. The store's front where the kept list has no
 * such app, or no list is kept yet: it looks for a new one. */
void store_page_open(app *a, const char *id, bool update);
/* An app by its id from anywhere (What's New): the app itself where it is on
 * the card, else its page */
void store_app_open(app *a, const char *id);
/* Whether X on this app of the shelf opens its page: the image has the
 * store, and the app is the store's, not one that came over the cable */
bool store_has_page(const app_item *it);
/* A on a stopped app of the shelf (11.105): Stopped App's question; its
 * Update leads to the page, its Remove to Remove App's question. True when
 * the question was the store's to ask. */
bool store_stopped_ask(app *a, const app_item *it);

/* ---- between the store's two screens ---------------------------------------- */

/* The store's work begun and ended: a count, so the page opened from the
 * shelf and the page opened from the list share it */
void store_begin(app *a);
void store_end(app *a);
/* Once a pass of either screen's loop: zystore's turn, what the thread
 * made, the list and the card's apps read again when either changed. True
 * when what is drawn changed. */
bool store_pump(app *a);
/* How many times the kept list was read: it steps after each look for it */
unsigned store_reads(void);
/* Whether this pass of a store screen's loop draws (src/pace.h): a button
 * down or a pop-up up, something that moves on the picture and asked for
 * its next frame (redraw_at), `key`, what the screen itself shows, or what
 * zystore says, changed; and once a second whatever. False after it has
 * waited for a button until the next of those may come: with nothing
 * moving the processor sleeps. A screen that comes back from another one
 * over it calls redraw_now. */
bool store_draws(app *a, pace *p, unsigned key);
/* What zystore says that a screen of the store shows, for its key */
unsigned store_key(void);
/* The page's own loop (src/store_page.c), and what is drawn under it while
 * it opens and closes: the store's front, or the shelf */
void store_page_run(app *a, const char *id, bool update);
/* Whether the page that store_page_run last showed was left with MENU: the
 * store's list, which opened it, closes too, so MENU is one press out of the
 * store from anywhere in it. B goes back one step. */
bool store_page_left_by_menu(void);
void store_page_under(void (*under)(app *a));
/* Whether the kept list in hand is no longer the card's: its file's time is
 * not the one it was read at. Asked before a yes is asked and before it is
 * given. And the list read again now, on the thread, `draw` drawing the
 * frames until it is in; the set is built again from it, so every pointer
 * into the set or the list from before is gone. */
bool store_list_stale(void);
void store_list_reload(app *a, void (*draw)(app *a));
/* The launcher itself changed the card's apps (Remove App): the shelf and
 * the set read again */
void store_apps_changed(app *a);
/* The apps as last built; an app's pointers are good until the next pump */
const stm_set *store_set(void);
/* What the app's button says now (stm_stage_of, from the status file) */
void store_stage(const stm_app *ap, stm_stage *g);
/* An installed app's texts, once the thread read them: about.txt, news.txt
 * and its pack's bytes; false until then */
bool store_texts(const char *id, const char **about, const char **news, unsigned long long *pack);
/* Whether there is a way out to the internet, and whether it is a phone's */
bool store_net(bool *metered);
/* What this handheld has that an app may need: its words, and how many */
int store_has_words(const char *const **words);
/* A size as the store writes it: "1.8 MB", "950 KB" */
void store_size(unsigned long long bytes, char *out, size_t n);
/* What an app asks for as rows (src/ds/askrow.h): their names in `names`,
 * a row each; how many. `only`: of them the ones these bits name (0: all). */
#include "ds/askrow.h"
#define STORE_ASK_NAME 160
int store_ask_rows(const stm_app *ap, unsigned only, ds_ask_row rows[STM_ASKS],
                   char names[STM_ASKS][STORE_ASK_NAME], bool tags);
/* One thing's picture and its name as a row says it (ZYAPP_RUMBLE and the
 * rest, src/zyapp.h; `folder` a card folder's name): the page's rows and a
 * question's are the same words by the same code */
ds_pixel store_ask_art(unsigned bit);
void store_ask_name(unsigned bit, const char *folder, char name[STORE_ASK_NAME]);

/* ---- host shots --------------------------------------------------------------- */

/* --store WORD: the store's front. WORD is a tab (games, apps, tools,
 * installed), or a state with no list: loading, offline, nostore,
 * needs-system, refused, failed. --store-at N: its cursor. */
void store_front_preview(app *a, const char *word, int at);
/* --app-page ID [WHAT]: an app's page. WHAT: nothing for its top; a number,
 * that stop down the page; x, Details over it, as X opens it on an app that is
 * on the card; ask, Install App's question over it; more,
 * Update App's with what the waiting version adds; ask-on and ask-end,
 * Install App's with the cursor on the right answer, its rows' window where
 * it opens (the answer reads Next while rows are hidden) and at its end */
void store_page_preview(app *a, const char *id, const char *what);
/* --apps-said stopped-ask: Stopped App's question over the shelf, for the
 * app under the cursor */
void store_stopped_preview(app *a, const app_item *it);
/* --store-net 0|1: the network a shot stands on (-1: the real one) */
extern int shot_store_net;
extern const char *shot_store, *shot_app_page, *shot_app_page_what;
extern int shot_store_at;

#endif
