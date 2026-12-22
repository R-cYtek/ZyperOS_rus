/* SPDX-License-Identifier: GPL-3.0-only */
/* All Games' letter (DESIGN.md 11.88, my pick in its lab: "the letter shows
 * as it jumps"): the initial a jump lands on, big in the middle of the
 * shelf on a **surface** slab, for letter-hold, then gone in fade-out; and
 * the initial a held list runs through once it goes faster than its first
 * pace. In All Games' System order, where a jump goes a system at a time,
 * the system's short name instead. Only All Games: a console's shelf is a
 * few hundred games, and its letter is under the cursor. Nothing per frame
 * once it has gone. */
#ifndef ZYPEROS_JUMPPOP_H
#define ZYPEROS_JUMPPOP_H

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "design.h"

/* The slab's side for a letter, and its height for a system's name, with
 * the words' sizes: the title face at JP_LETTER_PT, or at JP_NAME_PT */
#define JP_SIDE      176
#define JP_NAME_H    (DS_GRID * 16)
#define JP_LETTER_PT 112
#define JP_NAME_PT   DS_TYPE_TITLE
#define JP_NAME_PAD  (DS_GRID * 4)

/* `text` shown from `now`; a system's name with `name` */
void jumppop_show(const char *text, bool name, uint32_t now);
/* Shown from `now` instead, when it is on: a shot's clock starts after the
 * presses it is given (src/shots.c) */
void jumppop_again(uint32_t now);
/* Gone at once: the shelf left, a menu over it */
void jumppop_hide(void);
/* Whether it is on the screen at `now` */
bool jumppop_on(uint32_t now);
/* Drawn with its middle at (cx, cy); the ms until it next changes, or
 * UINT32_MAX when it is not on */
uint32_t jumppop_draw(SDL_Renderer *r, int cx, int cy, uint32_t now);

#endif
