/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RECSIGN_H
#define ZYPEROS_RECSIGN_H

/* The pill of a recording of the whole screen, over the launcher's own
 * screens (DESIGN.md 11.61): src/recpill.h's, as over a game, put on the
 * panel beside the frame and never in it (plat_sign_show), so it is in no
 * video and no screenshot. Over a game Diatom puts it there, over a port
 * portkeys does. While nothing is recorded and somebody watches the screen
 * live (src/sharesign.h) it is the pill's second kind, in the same place.
 *
 * Here it stands in the top bar's row (src/topbar.h), left of the marks that
 * the frame on the panel has there (corner_left), so each can be read. On a
 * frame with none it ends where the bar does, as over a game (recpill_place).
 * The bar knows nothing of it: the frame, and so the video, has every mark at
 * its place. */
#include "sysrec.h"

#include <stdbool.h>

/* At every poll of the buttons: `r` as it was last looked at. The time goes
 * on by itself between two looks. Where the display is a game's, or has no
 * room beside the frame, nothing. */
void recsign_tick(const sysrec *r);
/* The display has refused a share's pill for so long that the share is to end
 * (sharesign_refused, src/sharesign.h): said once, to src/shareview_screen.c,
 * which ends it. */
bool recsign_refused(void);
/* A frame went to the panel: the pill goes with the marks it has */
void recsign_frame(void);
/* Its top left for a pill `w` x `h`, on a surface `sw` wide at `scale`, with
 * the first of the marks at `left` in units, 0 for none */
void recsign_place(float scale, int w, int h, int sw, int left, int *x, int *y);
/* For a shot: a recording `ms` long, which stands still. A frame has the bar
 * as the video does; record_pill_shot draws the pill over it. */
void recsign_shot(unsigned ms);
/* The same for a screen that is shared: recpill_look's `share` */
void recsign_share_shot(int share);

#endif
