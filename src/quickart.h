/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_QUICKART_H
#define ZYPEROS_QUICKART_H

/* The color drawings of Quick Settings (design/pixel/color, DESIGN.md 11.99):
 * a tile's, 20 cells a side, a level's mark, 16, and the USB cable's list's.
 * Here are their cells, which step a level shows and what color a cell takes
 * in each tone, with no SDL, for tools/quickart-check.c; src/quickart_tex.c
 * puts them on the screen. */

#include <stdbool.h>
#include <stdint.h>

#include "design.h"

typedef struct {
	const char *name;                /* the file's, without its folder */
	const char *const *rows;
	int w, h;                        /* cells */
} quickart;

/* What a drawing says beside its shape:
 *   QUICKART_COLOR  as it is drawn: what is on, and what has no off
 *   QUICKART_GRAY   the same drawing in grays: what is off
 *   QUICKART_LIT    under the cursor, whose ground is lime: the lime parts turn
 *                   cream, or Wi-Fi and the globe would be gone in it */
typedef enum { QUICKART_COLOR, QUICKART_GRAY, QUICKART_LIT, QUICKART_TONES } quickart_tone;

int quickart_count(void);
/* By name, or -1; by number, or NULL */
int quickart_at(const char *name);
const quickart *quickart_get(int i);

/* A level's drawing: "sun" (0 to 5), "speaker" (0 to 7) or
 * "game-speaker" (0 to 4: the pad in front of it). The first only at
 * 0, the last only at the top, the rest in equal parts between them; crossed
 * out while muted, and its own past the top (`boost`). -1 for another name. */
int quickart_level(const char *name, int level, int max, bool muted, bool boost);

/* A tile's switch, 15 cells by 9, in its final colors (QUICKART_COLOR always):
 * `lit` under the cursor, `dark` on the dark theme */
int quickart_switch(bool on, bool lit, bool dark);

/* A cell's color, 0xAARRGGBB; 0 for a clear one. `wave` is what the speaker's
 * waves are drawn in, the theme's accent-ink, in QUICKART_COLOR alone: under
 * the cursor they turn cream as every lime. Black for a drawing that has none,
 * whose cells stay as drawn. */
uint32_t quickart_cell(char cell, quickart_tone tone, ds_rgb wave);

/* The pixels of a cell for a drawing `cells` a side in a box of `box` units at
 * `scale` pixels a unit: 4 units where that is whole pixels (the 1024 x 768
 * panels), else the most whole pixels that fit the box */
int quickart_px(int cells, int box, float scale);

#endif
