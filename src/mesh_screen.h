/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESH_SCREEN_H
#define ZYPEROS_MESH_SCREEN_H

/* Private Network's screens (DESIGN.md 11.98; src/meshd.h is the engine):
 * MENU > Connections > Private Network, the services this image has, the
 * page before a sign-in with its picture, the one with the code a phone
 * signs in with (Tailscale's own page, or ours for Meshnet's token), the
 * other ways, the wait, the network's devices, one device's details, and
 * the sign-in that ended. */

#include <stdbool.h>
#include <stddef.h>

#include "app.h"

/* Once at the start, after the library and the profile */
void mesh_start(void);
/* MENU's row: whether this image has a service, its value, and A on it */
bool mesh_row_here(void);
const char *mesh_row_value(void);
void mesh_row_open(app *a);
/* File Transfer opens over the page and needs the server: its code goes, and
 * B is back on the page before it. A token given already goes on */
void mesh_code_end(void);

/* A shot's or a check's made-up network (--mesh KIND), and its page drawn;
 * false for a kind there is none of */
void mesh_shot_set(const char *kind);
bool mesh_shot(app *a, const char *kind);

/* Every pass out of a game (tick_theme); `home` on the shelf's own pass */
void mesh_tick(app *a, bool home);

#endif
