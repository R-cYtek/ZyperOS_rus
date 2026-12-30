/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHARE_SCREEN_H
#define ZYPEROS_SHARE_SCREEN_H

/* Share Games' screens (src/share.h is the engine of both ends; my picks in
 * the Share Games lab, 2026-12-16): MENU > Connections > Share Games, its
 * page of two tiles (Send, Receive), the shelf in a pick mode (A or Y ticks
 * a game, START sends), Send To (the handhelds near, and a handheld's own
 * network joined with its four-digit code), the Receive page (which makes
 * this handheld's own network where there is none), the page another
 * handheld's offer opens over the home (the games as rows, Not Now and Take
 * Them), the page both show while games move, and the three tiles B
 * opens there (DESIGN.md 11.23). A game's details send that one game. */

#include <stdbool.h>

#include "app.h"
#include "ds/confirm.h"
#include "keyhints.h"
#include "status.h"

/* Once at the start, after the library and the Link Cable's names: the
 * receiving end told the card's folders */
void share_start(app *a);
/* Every pass out of a game (tick_theme): the receiving end listens while
 * the home shows on a network and File Transfer does not have the server,
 * its server polled while it has one; Auto Off held while games move; and
 * on the home itself (`home`) an offer's question, and the end of games
 * that moved behind the shelf, said */
void share_tick(app *a, bool home);
/* The power going, or the launcher: a network of its own stopped, Wi-Fi back */
void share_end(void);
/* Games are offered or move, or Receive's own network is up: File Transfer,
 * which has one server and one hotspot with it, waits (says so on A) */
bool share_busy(void);
/* What says so: "Games are moving already.", or files where what moves is
 * plain files and folders */
const char *share_busy_text(void);
/* It has the radio for itself (its own network, another handheld's, or a
 * scan for one): Developer Mode's SSH over Wi-Fi and the handheld's name
 * end meanwhile, as on the Link Cable's network (link_holds_radio) */
bool share_holds_radio(void);
/* Hosting or joining, not a scan alongside the current Wi-Fi network. */
bool share_private_network(void);
/* Its server has an offer or games on their way: the main loop comes round
 * for them as it does for File Transfer's files, never resting long */
bool share_polls(void);

/* MENU's row: its value (NULL for none), whether it is live, and A. True
 * when MENU closes for it: Send's pick mode is the shelf's own. */
const char *share_row_value(void);
/* Its tile's in Quick Settings, without how far: Sending, Receiving, Waiting */
const char *share_tile_value(void);
bool share_row_live(void);
bool share_row_open(app *a);

/* The shelf in pick mode (Send): on, and the keys it takes this pass, on a
 * system's shelf (Y and A tick the game under the cursor, START sends) and
 * on the home (START sends, B leaves). True when the press was its own. */
bool share_picking(void);
bool share_pick_keys(app *a);
bool share_pick_home_keys(app *a);
/* A game's details changed it (X on the shelf while picking): its pick, if it
 * is one, follows it to `now`, its files counted again, or goes with a game
 * that was deleted (NULL). `file`, `card` and `sib`
 * (game_entry's) are what it was. */
void share_pick_follow(app *a, int owner, const char *file, int card, int sib, const game_entry *now);
/* A cover's badge (games_info's badge_of, the grid's and the list's): the
 * tick on a picked game, AB_NONE on the others */
int  share_pick_badge(void *ctx, int i);
/* A's word beside the focused game in pick mode (Pick, Unpick); "" on what
 * cannot be sent (a port), where A says no; NULL where A does
 * what it does on any shelf (a folder), and out of pick mode */
const char *share_pick_a_word(app *a);
/* The shelf's foot in pick mode: START and B; and A before them where the
 * view has no place for A's word beside the game's name (`a_here`, Video) */
int  share_pick_foot(app *a, key_hint *h, int max, bool a_here);
/* The pill in the top bar, over the shelf: how many are picked, and their
 * size. After the bar (draw_status), whose middle it takes: no song is
 * named there meanwhile. */
void share_pick_draw(app *a);

/* A game's details: the row is there (not a port, not PortMaster's entry,
 * not MP4's), and A on it: Send To with that one game */
bool share_can_send(app *a, int owner, const game_entry *g);
void share_send_one(app *a, int owner, const game_entry *g);

/* Plain files and folders sent to another handheld (the Files app's Send to
 * a Handheld): Send To for what is at these absolute paths of this card,
 * then the same pages as for games, with "items" where those say games.
 * What the engine refuses (share_send_paths: a system folder, a name the
 * other card cannot keep, too many) is said in a line: what a path alone
 * shows before Send To opens, what is inside a folder once a handheld is
 * chosen. The size of it all is counted while Send To is up. True when they went
 * or go on behind the shelf. */
bool share_send_paths_flow(app *a, const char *const *paths, int n);
/* --share-send FILE: the paths FILE lists, one a line, sent from the home
 * as soon as it shows: for the checks */
void share_send_file_set(const char *file);

/* How a send for an app came out */
typedef enum {
	SHARE_APP_SENT,      /* all went: each item is on the other handheld, sent now or there already */
	SHARE_APP_PART,      /* some went: stopped, or broken off for good, with a file of them there; or
	                      * the other one had no room or no place for an item */
	SHARE_APP_NONE,      /* nothing went: the player left Send To (after a Not Now, no answer or a
	                      * handheld of another version the list is back, and they left there), or it
	                      * was cancelled before a file was whole */
	SHARE_APP_REFUSED,   /* the launcher took none of it: the list cannot be read or is empty, has more
	                      * than SHARE_APP_PATHS or a path that is not absolute (nothing is shown); or
	                      * the engine refused it, something moves already, File Transfer is on or there
	                      * is no way to another handheld (the player has read why) */
} share_app_end;
/* The paths an app can ask for at once: as many as an offer holds items
 * (SHARE_GAMES, share.h), so what is over it is refused before a page shows
 * and never after the player chose a handheld. */
#define SHARE_APP_PATHS SHARE_GAMES
/* The same send for an app that asked the system for it: `file` holds the
 * real absolute paths with a zero byte between them (one after the last does
 * no harm), and is only read here. Its pages name the app and list what would
 * go before anything moves ("Sending from Files: Trip, notes.txt and 1 more"), and
 * nothing moves behind the shelf, since the app is what is under the pages:
 * it comes back at an end, with the network and the cable let go as before a
 * game. The caller has the app paused, the display the launcher's and
 * share_start behind it. What is drawn under the panels is the shelf, or the
 * caller's own page where it has set g_base_page (src/panel.h). */
share_app_end share_send_app_flow(app *a, const char *app_name, const char *file);
/* --share-send-app NAME FILE: that flow from the home as soon as it shows,
 * its end said on stderr ("share: --share-send-app: sent", part, none,
 * refused): for the checks */
void share_send_app_set(const char *app_name, const char *file);

/* The top bar's File Transfer mark while games move behind the shelf, with
 * how far (after xs_mark) */
void share_mark(status_marks *m);
/* A game's start while games move: asked first, as File Transfer asks
 * (xs_before_game). True when the game may start. */
bool share_before_game(app *a);
/* A game came in behind the shelf: its shelf read again (once a game) */
bool share_shelf_due(void);

/* Shots (--share KIND): the screen KIND names with a made-up state, drawn
 * over the shelf (the offer and the progress pages on the ground), for the host's
 * pictures: page, page-receive (the cursor on Receive), pick-none, pick
 * (three picked, the pill and the badges on the shelf below), to-looking,
 * to-looking-net (on a network that is not Wi-Fi's), to-looking-cable (where
 * a USB-C cable is a way too), to-looking-cable-only (with no Wi-Fi to look
 * on), to-list, to-list-cable (the one at the cable's other end),
 * to-joining, asking, said-no, no-answer, busy-there (a try inside the quiet time after Not Now), join-failed, receive, receive-net
 * (on a network that is not Wi-Fi's), receive-own, receive-starting,
 * receive-cable (the cable up), receive-cable-wait (no network: the cable
 * asked for), own-failed, offer, offer-cable (it came over the USB-C cable),
 * offer-card (two cards, the cursor on Card), offer-card-more (two cards,
 * more rows than fit), offer-one (one game comes and one is here),
 * offer-more (more rows than fit, one without room), offer-refused (a port
 * and a program under Bios: Not taken here), sending, sending-held,
 * sending-back (going on after a break), sending-cable and receiving-cable
 * (over the USB-C cable), sent, stopped, stopped-there (the other one stopped it), receiving, receiving-held,
 * received, received-one, nothing, still-sending, still-receiving,
 * before-game, finishing, stopping, needs-wifi, wifi-first, busy-transfer, busy,
 * pick-full, pick-not-this, popup-sent, popup-from; plain files and folders:
 * to-list-items, offer-files (to Received), offer-files-roms (to a system's
 * folder), offer-files-several, offer-files-card (with a second card in), sending-items, sent-items, received-items,
 * received-item-one, still-items, before-game-items, popup-items, and what a
 * send of paths is refused with: no-place, no-name, no-twice, no-many,
 * no-empty, no-read, busy-items; and the forms of one: asking-one,
 * to-list-item-one, popup-from-one, popup-item-one; a way and the tiles'
 * other lines: sending-theirs (over the other one's own network),
 * sending-one (one of them is there already),
 * still-sending-keep, still-sending-cancel, still-receiving-cancel,
 * before-game-not-now; for an app that asked: to-list-app (one more than
 * fits), to-looking-app (with the cable's line too, three more than fit),
 * to-looking-version (nobody found for ten seconds), to-looking-app-version
 * (the most lines it has), refused-version (the other one took no list),
 * asking-app, still-app (on Keep Going); before the size of plain items is
 * counted: to-list-items-count, to-list-item-one-count; X on Send To:
 * to-details-app (its last one not counted yet), to-details-games,
 * to-details-many (more rows than fit); value-sending,
 * value-receiving, value-waiting and value-needs-wifi only the state, for
 * MENU's row (--menu "Share Games"). */
void share_shot_set(const char *kind);
bool share_shot(app *a, const char *kind);
/* --sendto-fit (tools/sendto-fit-check.py) */
void share_fit_report(app *a);
/* The offer with the most it lists, laid out: its answers, the foot of what
 * is over them, the rule between and the top of the keys (check-confirm's
 * --confirm-fit) */
void share_shot_offer_lay(const char *kind, ds_answers_lay *l, int *rows, int *rule, int *keys);

#endif
