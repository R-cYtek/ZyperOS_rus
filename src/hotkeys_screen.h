/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HOTKEYS_SCREEN_H
#define ZYPEROS_HOTKEYS_SCREEN_H

#include <stdbool.h>

#include "app.h"
#include "config.h"
#include "panel.h"

/* The Hotkeys list (DESIGN.md 11.61; my picks in the Controls
 * lab, 2026-11-19): a row an action, its keys at its right drawn as the
 * buttons (SELECT+R1) or None, A on a row the capture screen - SELECT held
 * and one more button, read as keys until let go - and a clash the swap
 * question, the cursor on Cancel. Home, fixed, says why; Reset Hotkeys asks
 * first.
 *
 * MENU > System > Hotkeys: Every Game's, over the shelf. */
void hotkeys_screen(app *a);
/* --rows-report: the page's rows, MENU's and a game's (tools/menu-rows-check.py) */
void hotkeys_rows_report(app *a);

/* A game's Controls tab > Hotkeys: Applies To first (Every Game, the
 * system, This Game), the rows sent to the game at once while it is paused
 * under it (`running`, SETHOTKEYS), and last All Controls, the read-only
 * pages the row opened before. Over `over`'s backdrop with its power rule. */
void hotkeys_ingame(app *a, const menu_style *over, void *ctx, const system_cfg *s,
                    const char *file, const char *title, bool running);

/* Rewind and Speed (2026-12-29), the other half of the same table, its
 * scopes and its footer: Rewind and its length, Fast Forward's and slow
 * motion's speeds, the sound at every speed but the game's own, the video
 * tape's look, and L2 and R2 with no SELECT held. MENU > System's, and a
 * game's Controls tab's, each under Hotkeys. */
void speed_screen(app *a);
void speed_ingame(app *a, const menu_style *over, void *ctx, const system_cfg *s,
                  const char *file, const char *title, bool running);

/* The table in force for a game as Diatom is told it (src/hotkeys.h's
 * hk_run and hk_run_speed), for its RUN; and sent to the game that runs, as
 * SETHOTKEYS, after a change to it or to what its buttons do */
void hotkeys_run(const system_cfg *s, const char *file, char *keys, size_t kn, char *speed, size_t sn);
/* What L2 and R2 do in a game with no SELECT held, by name: NULL where the
 * button is the game's. `taken` (L2's and R2's, or NULL) where On has it from
 * the game and Auto would not. */
void hotkeys_alone(const system_cfg *s, const char *file, const char **l2, const char **r2, bool *taken);
void hotkeys_send(const system_cfg *s, const char *file);

/* A speed as the speed pop-up says it, in the language, from quarters of the
 * normal one: "1.5x", "2x", "1x", "1/2x", or "Max" for 0; the speeds' rows
 * say theirs the same way */
void speed_said(int quarters, char *out, size_t n);

/* For the shots (src/shots.c): the list drawn once, the cursor on row
 * `sel` (Rewind and Speed's for a row of its own, HKR_FF_SPEED and up), in-game with `s` (NULL: MENU > System's); `capture` 0 none, 1 the
 * capture screen waiting, 2 with SELECT and `key` (HK_*) down; `ask` 1 the
 * swap question for that key, 2 Reset Hotkeys' for the scope, 3 Reset
 * Game's over the game */
void hotkeys_shot(app *a, const system_cfg *s, const char *file, int sel, int capture, int key,
                  int ask, int scope);

#endif
