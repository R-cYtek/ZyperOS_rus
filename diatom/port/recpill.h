/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/recpill.h, which is where it is changed. Copy it
 * back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
/* The corner box over a game that is being recorded (DESIGN.md 11.61), as pixels:
 * a dot that blinks, how long it is so far, and for its first moments how to
 * stop it, the words and the handheld's own buttons. Drawn by Diatom, at the
 * top right of the screen, over the game and never in the recording; and by
 * the launcher for its shots.
 *
 * Its second kind says that the screen is shared, live, and is not recorded:
 * Share Screen's mark where the dot is, still, and how many browsers watch
 * where the time is. A TV has the mark alone.
 *
 * As the level bar (src/osdbar.h) and On-Screen Stats (src/hud.h) are, and
 * for their reason: Diatom's overlay has no font. Its digits are the stats'
 * own (src/hudglyphs.h). The words are a picture the launcher makes in the
 * language that is on (src/record.h), laid in here at the panel's scale, so
 * they open and close as one with the pill.
 *
 * The geometry is in design units, the launcher's 1024x768 drawing space;
 * `scale` is output pixels per unit.
 *
 * Under either license above, as src/osdbar.c: ZyperOS is under GPL-3.0-only
 * and Diatom, which carries a copy of these files in its port/, is MPL. Plain
 * C, no allocation, nothing but libm. */
#ifndef ZYPEROS_RECPILL_H
#define ZYPEROS_RECPILL_H

#include <stdbool.h>
#include <stdint.h>

#include "design.h"

/* The words' picture, at most, in its own pixels: a pixel a unit */
#define RECPILL_WORDS_W DS_REC_WORDS
#define RECPILL_WORDS_H DS_REC_PILL

/* `share` for a TV that watches */
#define RECPILL_TV 255
/* A local exit only. Never authorize a frame with this sign. */
#define RECPILL_EXIT 254
/* First row below a corner sign, including the gap. Coordinates are
 * physical pixels on the final output surface. */
static inline int recpill_floor(float scale)
{
	return (int)(DS_REC_PILL * scale + .5f) + (int)(DS_REC_PILL_UNDER * scale + .5f);
}

static inline bool recpill_live(int share) { return share != 0 && share != RECPILL_EXIT; }

/* What it shows at a moment */
typedef struct {
	uint32_t secs;       /* the time: 0:00, 1:23, 1:02:03 */
	bool     lit;        /* the dot */
	bool     hidden;     /* a private screen: a padlock in the dot's place, still */
	uint8_t  share;      /* 0 for a recording's. The share's: 1 to 4 browsers watch, or
	                      * RECPILL_TV; it has no time and no words */
	float    open;       /* how much of the words' width is there, 0 to 1 */
	int16_t motion;      /* signed (age in ms + 1), positive for a join. Zero at rest. */
} recpill_look;

/* `ms` into the recording: the words whole for **hold-rec-words**, then
 * closing in **quick**; the dot by **rec-blink**; not `hidden`, no `share` */
void recpill_at(uint32_t ms, recpill_look *l);
/* Other words after those, `from` ms into it: they open in **quick**, are
 * whole as long as the first and close as they do. After recpill_at. */
void recpill_again(uint32_t ms, uint32_t from, recpill_look *l);
/* How long until the words are another width: 0 while they move, -1 for never */
int recpill_words_wait(uint32_t ms, uint32_t from);

/* Its size in pixels with words `ww` wide (0 for none yet) */
void recpill_size(float scale, const recpill_look *l, int ww, int *w, int *h);
/* Flush at the top right. Other overlays keep clear of this box. */
void recpill_place(float scale, int w, int sw, int under, bool disc, int *x, int *y);
/* Into px, w x h from recpill_size, `stride` pixels a row: 0xAARRGGBB,
 * straight alpha. `words` is ww x wh pixels, BGRA with straight alpha, NULL
 * for none. `t` is the theme's colors. */
void recpill_render(uint32_t *px, int w, int h, int stride, float scale, const recpill_look *l,
                    const uint8_t *words, int ww, int wh, const ds_theme *t);

#endif
