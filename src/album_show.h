/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_SHOW_H
#define ZYPEROS_ALBUM_SHOW_H

/* Album's slideshow (DESIGN.md 11.68), its times src/albumshow.h's: the
 * pictures of the list in sight one after another on the whole screen, each
 * fading into the next, its name and its day at the lower left. From START
 * in the viewer, from the page's menu and a picture's; and the screensaver's
 * own when MENU > Screensaver > Shows says Album. */
#include "album_state.h"
#include "texload.h"

/* The art workers' place for its pictures; idx the picture's in its list */
#define ALBUM_SHOW_SYS (-213)

/* From place `at` of the list in sight until B; the place it was on then,
 * for the focus. A holds it, Left and Right turn the picture, L1 and R1 the
 * song, and X opens its Details: the music, how long each stays, the order. */
int album_show(album_state *st, int at);

/* A picture read for it (src/album_screen.c's album_put) */
void album_show_got(texload_got *g);

/* ---- the screensaver's (src/saver_screen.c) ------------------------------- */

/* Asks for the card's favorites, or every picture when there are none, in an
 * order of its own each time: WAIT while the card is read, called again on
 * the next pass; NONE for a card with no picture; READY, and it is on. */
typedef enum { ALBUM_SAVER_NONE, ALBUM_SAVER_WAIT, ALBUM_SAVER_READY } album_saver_is;
album_saver_is album_saver_begin(app *a);
/* One pass: true when a frame is due (a fade moves, or a picture came) */
bool album_saver_step(app *a, unsigned now);
/* Its picture into the target that is set, nothing presented: the
 * screensaver's own frame, and the tutorial's demo of it (src/saver_demo.h) */
void album_saver_frame(unsigned now);
/* The demo's picture has grown to be looked at, whole at `whole`: its time
 * and its words start again */
void album_saver_seen(unsigned now, unsigned whole);
/* A shot of it: its words and the time `told` of the way in */
void album_saver_pose(float told);
/* Whether all it has are the launcher's own screens, none of them a
 * favorite: Take a Screenshot in the tutorial leaves one on every new card */
bool album_saver_own_screens(void);
/* On a card with nothing else, for that demo alone: the tutorial's pictures,
 * from the folder `from`. False when none of them is there. */
bool album_saver_stand_in(app *a, const char *from);
void album_saver_end(void);

/* One frame for a host shot: "" the first picture, "-fade" half way to the
 * next, "-keys" with its controls, "-song" as a song begins with the
 * picture, "-details" and "-music" its menus */
void album_show_shot(album_state *st, const char *what);

#endif
