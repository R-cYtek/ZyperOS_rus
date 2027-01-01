/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's work off the frame (DESIGN.md 11.103 to 11.105, docs/apps.md "On
 * the handheld"): zystore started and followed, and the card's files read
 * and decoded on a thread of their own. No frame waits for the card, the
 * network or a program: a screen asks here, goes on drawing what it has,
 * and takes what came on a later pass.
 *
 * zystore is the image's (/usr/lib/zyperos/zystore, where no card can
 * change it), a program beside the launcher as System Update's is: started
 * detached, so a download goes on when its page is left and when a game
 * starts, and followed by its pid and its status file (store/store.h). One
 * copy runs at a time, so what is asked waits its turn here. On a computer
 * there is none; ZYPEROS_ZYSTORE stands for it in the checks, as
 * ZYPEROS_ZYAPP stands for zyapp (src/apps_screen.c). */
#ifndef ZYPEROS_STORE_RUN_H
#define ZYPEROS_STORE_RUN_H

#include "appneeds.h"
#include "store_model.h"

#include <SDL.h>
#include <stdbool.h>

/* ---- zystore ------------------------------------------------------------------- */

/* Whether the image has the program */
bool stq_there(void);

/* Ask zystore for `cmd`: refresh, state and auto take no id; install and
 * update take the consent they were given (stm_consent: the words of the
 * rows the player saw, and the build and card folder of the record those
 * rows were made from), which zystore is told whole (--allow, --build,
 * --folder) and holds the list to again. It waits its turn: an install or
 * an update goes first, and a look for pictures or `auto` that runs is told
 * to stop for it (SIGTERM keeps what came). The same thing asked twice
 * waits once, with the consent of the last ask. Pictures have their own. */
void stq_ask(stm_cmd cmd, const char *id, const stm_consent *consent);
/* Ask for the icons and pictures of up to STQ_ART_APPS apps, the first
 * first, in one copy (`zystore art ID ...`), after everything else. What was
 * asked before and has not started is forgotten: the cursor moved on. What a
 * running copy is at already is not asked for again. `front`: the first is
 * the app in front of the player, and a running copy that has nothing of it
 * is told to stop (each file that came is kept). A copy told to stop for an
 * install goes on after it. */
#define STQ_ART_APPS 9
void stq_ask_art(const char *const *ids, int n, bool front);
/* The pictures asked for and not started yet, forgotten */
void stq_drop_art(void);

/* Once a pass of a loop: the copy that ended is noted, the next started, a
 * download that waits for the network started again when it is back */
void stq_tick(void);

/* The status file, read again at most four times a second */
const stm_status *stq_status(bool now);
/* A copy of zystore runs: the one started here, or one a launcher before
 * this one left running */
bool stq_alive(void);
/* An install or update of `id` waits here: for its turn, or for the network */
bool stq_waits(const char *id);
bool stq_queued(const char *id);
/* The one that waits for the network, with the consent it was started
 * with; false for none. It goes on by itself only after that consent was
 * held to the kept list again, read from the card on the thread: a record
 * of another build or another card folder drops it (stm_consent_holds),
 * and nothing is asked of zystore until the player is asked again. */
bool stq_waiting(const char *id, stm_cmd *cmd, stm_consent *consent);
/* ...and forgotten: its consent is for a record that is no more */
void stq_wait_drop(const char *id);
/* How the last install or update asked for here ended, once: the status as
 * that copy left it. False when none ended since the last take. */
bool stq_take_end(stm_cmd *cmd, char *id, size_t idn, stm_status *st);
/* How the last look for a new list (refresh, auto) ended, once: the status
 * as that copy left it, its state none where it was cut short. Kept at its
 * end, before the next copy is started: the status file is the one file of
 * every copy, and by the time a screen reads it the next copy (a look for
 * pictures, started in the same pass) may have written its own word over
 * the look's. False when none ended since the last take. */
bool stq_take_look(stm_status *st);

/* Counters that step when something may have changed, for whoever keeps a
 * copy: the kept list (a refresh or auto ended), the apps on the card or
 * what the store says of them (state-<level>.txt), and pictures: at each file that
 * came, and at a look's end */
unsigned stq_gen_list(void);
unsigned stq_gen_apps(void);
unsigned stq_gen_art(void);
/* Whether the look for pictures that runs, or the last that ended, has `id` */
bool stq_art_for(const char *id);
/* Steps when a look for pictures ended; app `k` of it, NULL past the last,
 * and for one that was cut short or had no network: that is no look */
unsigned stq_gen_looks(void);
const char *stq_art_looked(int k);

/* A look for the list (refresh, auto) ended with no network, and one came
 * since: true once, for whoever asks for the list again (stm_again) */
bool stq_look_again(void);

/* The shelf was built (src/apps_screen.c): state-<level>.txt is asked for again
 * when it is older than the kept list, once for each list */
void stq_shelf_built(void);
/* The store was left; `updates` wait in it */
void stq_store_left(bool updates);
/* Every 2 s from every screen's loop, never a game's (tick_update_daily):
 * `zystore auto` at its time (stm_auto_due) */
void stq_auto_tick(void);
/* A game, a port or an app starts: what the store does by itself (an
 * update by itself, pictures for the list) is told to stop, as it is for
 * the player's own press. It has the card, the network and the processor
 * to itself otherwise, under the game. What it fetched is kept, and the
 * clock starts it again after the game. */
void stq_stand_back(void);
/* A shot: no program and no thread; a status that says working is believed */
void stq_shot_mode(void);
bool stq_shot(void);

/* ---- the card's files, off the frame ----------------------------------------- */

typedef enum { STW_LIST, STW_ICON, STW_SHOT, STW_TEXTS, STW_CONSENT } stw_kind;

typedef struct {
	stw_kind kind;
	char id[ZYPACK_ID_MAX + 1];
	unsigned gen, art;         /* the asker's own marks, handed back */
	/* STW_ICON: the app's own icon.png where it is installed, else the
	 * store's copy; grey for a stopped app's; the plain plate's color.
	 * STW_SHOT: picture `n` (1 to 5), made `w` x `h`, its corners `radius`. */
	bool installed, grey, square;
	unsigned plate;
	int n, w, h, radius;
	/* What came. STW_LIST: the kept list (the taker frees it). STW_ICON and
	 * STW_SHOT: a surface, NULL where the file is not there or is no
	 * picture; `plain` for the plate with no picture on it. STW_TEXTS: the
	 * installed app's about.txt and news.txt (malloc'd, NULL for none) and
	 * its pack's bytes. */
	stm_list list;
	SDL_Surface *surf;
	bool plain;
	char *about, *news;
	unsigned long long pack_bytes;
	/* STW_CONSENT (src/store_run.c's own): a consent held to the kept
	 * list's record of the app, as the card has it now */
	stm_consent consent;
	appneeds has;
	const char *first; /* immutable for this launcher */
	bool holds;
} stw_req;

void stw_ask(const stw_req *q);
/* One that is done, in the order they were done; false for none */
bool stw_take(stw_req *out);
/* The pictures asked for and not started: forgotten */
void stw_drop_pictures(void);

/* The store's folder of an app's pictures: <card>/Apps/.store/art/<id>.
 * False where it does not fit `n`. */
bool store_art_dir(const char *id, char *out, size_t n);

#endif
