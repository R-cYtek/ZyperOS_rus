/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHAREVIEW_SCREEN_H
#define ZYPEROS_SHAREVIEW_SCREEN_H

/* Share Screen in the launcher: src/screenshare.c's real operations, MENU's row in
 * Connections, the list of places it can be shown in, the screen with the code
 * a viewer scans (the page that lets a phone in, as Private Network's sign-in,
 * src/codepage.c), and the page of a share to a TV
 * (src/sharetv.c). The list's and the TV's pages are drawn by
 * src/sharepanel.c, and the TVs are found by src/tvfind.c. */

#include <stdbool.h>

#include "app.h"
#include "panel.h"

/* Once, at the launcher's start: where zystream and its pages are */
void screenshare_setup(void);

/* THE ONE ANSWER to whether this handheld can share to a TV at all: its image
 * has zycast (src/device/build.h, DEV_SHARE_TV). Where it says no, what is said below of a TV and of
 * the list of places is not there. */
bool screenshare_tv_here(void);

/* MENU's row: whether this handheld has it, its value ("Off", "On", "2
 * watching", or the name of the TV that shows it), whether A can start a
 * share now, and A: each new share asks for USB, joined Wi-Fi or Hotspot.
 * A running share reopens its own page without changing the route. */
bool screenshare_row_here(void);
const char *screenshare_row_value(void);
bool screenshare_row_live(void);
void screenshare_row_open(app *a);
/* The name of the TV that shows it, or that was asked to, as it is: for a
 * line that knows it is a name (private_name is the caller's). NULL none. */
const char *screenshare_row_tv(void);
/* The same page from Quick Settings' tile, over the sheet (quick_over's
 * style), at home and over a game: X is no Quit there. True when the way off
 * ran: the sheet is over. */
bool screenshare_open_sheet(app *a, const menu_style *sheet);
/* The same from the in-game menu's row, over the paused game: with that
 * menu's backdrop, power rule and their `ctx` (src/ingame_screen.c, as
 * Screen Colors' page). True when the power rule ran: the game is ending,
 * and the menu under this is done. */
/* After screenshare_row_open_over over a game: X was pressed on one of its
 * pages, which is Quit there; asked once, the answer is then forgotten */
bool screenshare_quit_asked(void);
bool screenshare_row_open_over(app *a, void (*backdrop)(app *a, void *ctx, float scrim),
                         menu_result (*on_power)(app *a, void *ctx), void *ctx);

/* From every loop of the launcher: looks at the share (src/screenshare.c's
 * screenshare_tick, and src/sharetv.c's) and tells its news. A share that nobody touched for an hour, with
 * nothing playing, ends here (src/shareidle.h). */
void screenshare_poll(app *a);
/* The same while a game has the screen (main.c's on_game_tick): the news is
 * Diatom's to show, where the other loops' is the launcher's own */
void screenshare_poll_game(void);
/* Diatom has seen no button for SCREENSHARE_ALONE_MS (its IDLE, src/main.c's
 * on_game_idle): the next screenshare_poll_game ends the share by the same rule */
void screenshare_game_unused(void);
/* NO SIGN ON THE SCREEN, NO SHARE. The launcher is the one that shows that the
 * screen is shared: the pill, the pop-ups, the row. So a share
 * ends, for good, wherever the launcher leaves the screen or the screen goes
 * dark, and all of those places end it by this one call. `way` says which it
 * is, and by it whether both senders are waited for and where the player is
 * told. tools/screenshare-ways-check.py holds the list of the places: a new
 * one fails it until it ends the share too. */
typedef enum {
	/* The handheld turns off: POWER, Auto Off, an empty battery, the charging
	 * screen in its place. Waited for: nobody is left to end a sender that
	 * hangs. No pop-up: the send-off has the screen. */
	SCREENSHARE_WAY_OFF,
	/* It restarts for an update: System Update's Restart Now, File Transfer's.
	 * Waited for, as above. No pop-up: the screen goes dark at once. */
	SCREENSHARE_WAY_RESTART,
	/* The panel goes dark and the launcher stays: the home on the charger,
	 * MENU's lock, File Transfer's page. Waited for: called once the light is
	 * off, and nothing is drawn or looked at in the dark. The pop-up waits for
	 * the light, and is over the first screen that is lit again. */
	SCREENSHARE_WAY_DARK,
	/* The lid shuts. NOT waited for: that frame is the last before the
	 * handheld sleeps. screenshare_leave_finish, or the first look after it
	 * wakes, ends one that hangs. The pop-up waits for the light. */
	SCREENSHARE_WAY_LID,
	/* The card goes to a computer as a USB drive. Waited for: the senders and
	 * the page's files are on the card, which must be let go. No pop-up: what
	 * is on the screen from there is pictures made before. */
	SCREENSHARE_WAY_DRIVE,
	/* A port, or any program of its own, starts, and the launcher ends. Not
	 * waited for here, so the start is not held: the loading page is made
	 * meanwhile, and screenshare_leave_finish comes after it. The pop-up is on
	 * the loading page, for as long as that is up. */
	SCREENSHARE_WAY_PORT,
	/* The display takes no sign (recsign_refused). The launcher stays, and no
	 * frame waits for the sender. The pop-up is over the screen that is on, at
	 * the next look. Over a game it is Diatom that is refused, and ends the
	 * share itself; the launcher then tells it as any that ended. */
	SCREENSHARE_WAY_NO_SIGN,
	/* The capture does not answer, and a private page waited for it as long as
	 * it waits for one (private_gave_up, src/private.h; src/capjoin.c): the
	 * page goes up, and a recording ends there too. NOT waited for: the page
	 * has waited enough, and a later look ends a sender that hangs. The pop-up
	 * is at the next look. */
	SCREENSHARE_WAY_NO_ANSWER,
} screenshare_way;
void screenshare_leave(screenshare_way way);
/* After a way that did not wait, before the launcher lets go of the screen: a
 * sender that was told to end and still lives is waited for and ended for
 * good. Most have ended by then, and it takes no time. */
void screenshare_leave_finish(void);

/* At a start, before plat_settings_init, whose first level goes by the kept
 * word that the speaker is quiet: that word is taken away. No share is this
 * launcher's yet and none is taken back, so one left by a crash cuts
 * nothing, here or in portkeys. */
void screenshare_sound_start(void);

/* --screen-share KIND, for a picture of it with nothing shared (src/shots.c): the
 * screen with made-up values, and the rows saying that state. KIND: code
 * (nobody watches yet), connections, connections-off, hotspot (join its
 * network), hotspot-address (watch), watching (two do), smaller (the smaller picture),
 * nopin (after the third time of wrong codes: no code to type); the list of
 * places: where (two TVs), where-looking, where-none, where-twins (two of one
 * name); a TV's page: tv-asking, tv, tv-all (headphones
 * go silent with the speaker), tv-slow, tv-cannot, tv-taken, tv-gone,
 * tv-wifi (the handheld's Wi-Fi went away). NULL: none. */
extern const char *g_shot_screenshare;
void screenshare_shot_draw(app *a);

/* A share is on, watched or not: the hour is counted for it */
bool screenshare_running(void);

/* Somebody watches now, a viewer or a TV: the top bar's mark, and the sign over a game */
bool screenshare_watched(void);
/* Only viewers that would lose their picture if Wi-Fi were switched off. */
bool screenshare_wifi_watched(void);
/* A share owns its route even before the first viewer arrives. */
bool screenshare_uses_network(void);
bool screenshare_uses_usb(void);
bool screenshare_uses_hotspot(void);
/* Stop the Wi-Fi routes only. A browser over USB keeps its pipe. */
void screenshare_stop_wifi(void);

/* Changes when the radio owner is replaced during a confirmation. */
unsigned screenshare_radio_session(void);
#endif
