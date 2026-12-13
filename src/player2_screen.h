/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PLAYER2_SCREEN_H
#define ZYPEROS_PLAYER2_SCREEN_H

/* The Player 2 page (DESIGN.md 11.43, src/p2.h): one page over the paused
 * game whose top is the choice of who plays player 2, Off, Same Buttons or a
 * friend's phone (Computer on the cable), with the body of the choice under
 * the cursor; its rows and its view, and p2_ops, what Player 2 is done with
 * on the device. The code is src/player2_screen.c. */
#include "app.h"
#include "p2page.h"
#include "panel.h"

/* What main.c uses of it; each is described where it is defined */
extern p2_view g_shot_p2_view;
void p2_panel(app *a, const char *heading, const menu_row *rows, int n, int sel,
              unsigned accent, mm_pose pose);
void p2_show(app *a, const p2_view *v);
void p2_setup(void);

#endif
