/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MENUKEYS_SCREEN_H
#define ZYPEROS_MENUKEYS_SCREEN_H

/* MENU's chords on every screen, the launcher's half (src/menukeys.h has the
 * rules): the table kept on the card, the screenshot of the screen and its
 * notice, and the lock. */
#include "app.h"
#include "menubutton.h"
#include "menukeys.h"

#include <SDL.h>
#include <stdbool.h>

/* Read the table from the device's database and give the platform the two
 * hooks (plat_set_menu_keys); `a` is the app the lock draws with */
void mk_init(app *a);
/* The same settings for the menu over a program of its own (--port-menu),
 * where portkeys has the chords: the table and the MENU Button as kept, the
 * button to the input and to all that draws it or names it */
void mk_init_port(void);

/* The table in force; and a new one, kept */
const mk_table *mk_now(void);
void mk_put(const mk_table *t);

/* The MENU Button in force (src/menubutton.h), read with the table; a new
 * one, kept and told to everything that reads it (the buttons, the glyphs,
 * the tutorial's drawing and words, Home's chord), unless this handheld does
 * not offer it. And the word that names it: FN, R3, SELECT. */
mb_choice mk_menu_button(void);
void mk_set_menu_button(mb_choice c);
/* The same, worn and not kept: a shot's (--menu-button) */
void mk_wear_menu_button(mb_choice c);
/* This unit has no MENU key though its profile prints one (mb_no_key), and
 * `c` is its MENU Button: the tutorial's answer, both kept. Taken back by
 * itself the first time the key is pressed after all, the button kept. */
void mk_no_menu_key(mb_choice c);
/* START+SELECT held ten seconds (tools/zyhome.c), over a screen or a game
 * (`game`): SELECT held is the MENU Button, on a unit with no MENU key, the
 * game told and a notice up; already so, only the notice */
void mk_rescue(bool game);
/* Whether this unit has none: said by the tutorial's player, or by the
 * board's device tree (MB_NO_KEY_TREE), and its key never pressed since */
bool mk_no_key(void);
/* How many times the handheld's own MENU key has gone down, its stand-in's
 * not counted: a change says the key is there */
unsigned mk_own_menus(void);
/* The key the prompts show (mb_shown), and whether to hold it. */
const char *mk_menu_word(void);
bool mk_menu_held(void);

/* Over every screen, under the bar (plat_set_overlay's, beside the replug
 * message): "Screenshot saved" once the picture is on the card, and what
 * mk_say was given */
void mk_overlay(SDL_Renderer *r);
/* A toast of the launcher's own, over whatever screen of its is up: `art` and
 * how it went (src/toast.h), `head` over `body`. Not while a game has the
 * screen (popup_say and notice_queue_art then). False with no display to show
 * it on. */
bool mk_say(toastart_id art, toast_tone tone, const char *head, const char *body);
/* That a setting was not kept, as the card is full */
void mk_card_full(void);
/* The newest toast, if its time is not over, drawn whole at the top of the
 * frame being made and let go of: for a page that stays on the panel when the
 * launcher is gone (a port's loading page, whose foot is taken). False for
 * none. */
bool mk_say_into(SDL_Renderer *r);

/* A toast over the screen that is up, as "Screenshot saved" is, and how it
 * went (src/toast.h): `picture` a
 * shot or a recording, its folder said where `body` is NULL; NULL for none */
void mk_note(toast_tone tone, const char *head, const char *body, const char *picture);
/* The same for four seconds: one that nobody waits for */
void mk_note_long(toast_tone tone, const char *head, const char *body, const char *picture);
/* The one just said is of the paused game's: where it still stands as the game
 * goes on (mk_note_resume, before RESUME), it is said over the game. A
 * recording's end, which the player is waiting to hear of */
void mk_note_follows(void);
void mk_note_resume(void);
/* The next frame that goes up, kept for Quick Settings, which comes down over
 * it (src/sheetdoor.c): asked for; whether it was; the picture (NULL: it could
 * not be), the caller's, and whether it had a secret in it; or let go */
void mk_frame_ask(void);
bool mk_frame_there(void);
SDL_Texture *mk_frame_take(SDL_Renderer *r, bool *secret);
void mk_frame_drop(void);
/* The folder of the launcher's own shots and recordings on the card, made
 * where there is none */
bool mk_shot_dir(char *to, size_t n);
/* A folder and those it is in, made where they are not */
bool mk_dirs(const char *dir);

/* The capture screen of MENU > System > Hotkeys: while it is open, every
 * button pressed with MENU held is taken, and none is carried out. The
 * button taken since the last mk_capture(true), as src/hotkeys.h's key
 * (HK_*), or -1 */
void mk_capture(bool on);
int mk_caught(void);

/* The button as src/hotkeys.h's key, -1 for one that is none; and back */
int mk_key_of(in_button b);
in_button mk_in_of(int key);

/* THE LOCK, ONE FOR THE WHOLE SYSTEM: MENU+L2 on any screen, MP4's own keys
 * (X, SELECT with START, its MENU's Lock Screen), over a game Diatom paused
 * for it and over a program of its own. Locked until SELECT and START are
 * held for Hold to Unlock: MP4's lock's rules (src/mp4lock.h) and its panel,
 * every button blocked but the volume keys, a press showing how to open it,
 * the screen dark between. Only a video playing stays visible, dimmed. */

/* A screen that goes on drawing itself under the lock: MP4's
 * (src/nowplaying_screen.c, mp4_live). The lock's loop calls these. */
typedef struct {
	/* As it locks (true) and as it opens (false) */
	void (*hold)(bool locked);
	/* Each pass: its own work (MP4's poll). True while its picture keeps
	 * the screen lit, a video playing: no going dark, and a reminder on every press */
	bool (*poll)(void);
	/* Whether there is a new video frame;
	 * `shown` false while the screen is dark, when nothing of it is drawn */
	bool (*changed)(app *a, bool shown);
	/* Its frame, under the lock's scrim and panel */
	void (*draw)(app *a);
	/* Auto Off while it is locked, whoever locked it: its own power rule
	 * (MP4's mp4_power, which over a game stops the game first) */
	void (*power)(app *a);
} mk_live;

/* MP4's own keys' lock: over `live` */
void mk_lock_live(app *a, const mk_live *live);
/* The caller keeps the frame for resume. True means Auto Off or POWER:
 * stop the paused program before turning off. */
bool mk_lock_game(app *a);
bool mk_lock_port(app *a);
/* POWER clicked with music playing (src/powerhold.h) locks the same way: on
 * a screen of the launcher's through plat_power_on_music's hook (mk_init),
 * over a game as Diatom paused for it (PAUSED, "power"). The next lock is
 * that one's, for the log */
void mk_lock_by_power(void);
/* ...or Quick Settings' over a port's menu */
void mk_lock_by_tile(void);
/* A tile of Quick Settings' locks a screen of the launcher's as MENU+L2 does,
 * whatever keys the chord has. The next poll opens it. Over a paused
 * game that goes on before a frame of the launcher's, it comes before the
 * game does (mk_lock_take): the game never runs under a lock that was asked
 * for. False with nothing done where it is locked, about to be, or in the
 * tutorial. */
bool mk_lock_now(void);
/* A lock asked for and not up yet, taken by the caller, who locks here and
 * now (mk_lock_game, mk_lock_port): what a paused game's way back and a
 * program's ask first. False with none. */
bool mk_lock_take(void);
/* The lid shut with music playing (src/lidrun.c): the lock over whatever
 * screen `st` is read for, which opens as the lid does; nothing under a lock
 * already */
void mk_lock_by_lid(in_state *st);
/* How many times the lock has been opened again since the start */
unsigned mk_unlocks(void);
/* Locked now: the lock is over the screen that was up */
bool mk_locked(void);
/* While the tutorial runs: the lock's chord locks nothing, and is counted
 * for its lock lesson instead (mk_tour_locks), which locks a stand-in on its
 * stage (the Pixel 2 test of 1.1.1-test.3: the lesson locked the launcher).
 * The screenshot's chord is as on any screen, and counted too
 * (mk_tour_shots): it is MENU pressed, which Settings asks for, and a chord
 * leaves no MENU press of its own (the Brick test of 1.1.1-rc.3). */
void mk_tour(bool on);
/* While its Record a Game is on: the screenshot's chord is the lesson's,
 * counted and nothing taken. A recording that runs is still ended by it */
void mk_tour_record(bool on);
unsigned mk_tour_locks(void);
unsigned mk_tour_shots(void);

/* For a host shot: the lock with its hold k of the way to open. */
void mk_lock_shot(app *a, float k);
void mk_notice_shot(app *a);

#endif
