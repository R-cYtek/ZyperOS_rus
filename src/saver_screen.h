/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SAVER_SCREEN_H
#define ZYPEROS_SAVER_SCREEN_H

/* The screensaver (src/saver.h has its rules; DESIGN.md 11.37): a mode of
 * the shelf's loop, drawn where the shelf would be, with its pool of covers
 * and video snaps. The code is src/saver_screen.c. */
#include "app.h"
#include "panel.h"

/* What main.c uses of it; each is described where it is defined */
void saver_stop(app *a, const char *why);
void saver_shot(app *a);
/* `due`: the home's clock says it is its time (src/putdown_home.h) */
bool saver_pass(app *a, bool due);
bool saver_up(void);
/* What it shows leaves the memory to its slow clock (plat_ram_idle) once no
 * key was down for a moment, as a still home does: the clock, whose frames
 * are few and small. The videos and Album move as any screen does, and
 * nothing is said of one that is not up */
bool saver_memory_slow(void);
/* It could not be shown - no picture, the chip getting hot - and is not tried
 * again until a button (saver_fresh) */
bool saver_spent(void);
void saver_fresh(void);

/* ---- one of them shown in the tutorial (DESIGN.md 11.10) -----------------
 *
 * What each of Screensaver Shows' choices plays, on this card, drawn into a
 * picture as large as the screen's canvas, at no scale, for the tutorial to
 * put on nine tenths of it: the same pool, the same slideshow and the same
 * drawing as the screensaver, so what is shown is what comes on. Only the
 * keys' box is left out, whose START plays a game: the tutorial's own keys
 * are under it. */

/* Which of them this card can show, a bit each (1 << saver_shows): Album's
 * comes once the card is read */
unsigned saver_demo_begin(app *a);
/* Once a frame, before anything is drawn to the screen: `want` made ready, -1
 * for none, and drawn again with `up` when a picture is due. The bits. */
unsigned saver_demo_step(app *a, int want, bool up, unsigned now);
/* When the next picture is due after that step, for a screen that draws only
 * then: `now` where the step drew one */
unsigned saver_demo_next(unsigned now);
/* The picture as it is now; NULL before the first */
SDL_Texture *saver_demo_picture(void);
void saver_demo_end(void);
/* A host shot's, of a card with no video: --saver-pic's picture, as
 * saver_shot takes it */
void saver_demo_shot(app *a, int which);

#endif
