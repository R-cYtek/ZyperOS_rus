/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HOTPANEL_H
#define ZYPEROS_HOTPANEL_H

#include <SDL.h>

/* The tile a QR code stands on, one drawing for every screen that has a code
 * to scan (DESIGN.md 11.16), and words on whole lines. The page round it is
 * src/codepage.h's. */

/* `text` in **meta** from (x, y), the top of its first line, on as many lines
 * as it needs, `cap` at most (HOT_LINES, src/hotfit.h): whole and still, never
 * sliding. How many. */
int hotpanel_lines(SDL_Renderer *r, int x, int y, int room, int cap, const char *text, SDL_Color c);

/* The code's own squares across, its light around it left out, and with the
 * four of light each side, `module` units a square */
int hotpanel_code_modules(const char *qr);
int hotpanel_code_side(const char *qr, int module);

/* The code for `qr` on a tile `side` units across with its top-left at
 * (x, y), `module` units a module, centred: ink on Beard's surface in both
 * themes, framed in **edge**; and the same tile with no code on it yet.
 *
 * Only src/codepage.c draws one (codepage_tile; make check-codepage): a code is
 * a secret (src/private.h), and it is marked there but for a page that says
 * that anybody may have it. */
void hotpanel_code_in_open(SDL_Renderer *r, int x, int y, int side, int module, const char *qr);
void hotpanel_code_none(SDL_Renderer *r, int x, int y, int side);
#endif
