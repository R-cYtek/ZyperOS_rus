/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESH_SCREEN_H
#define ZYPEROS_MESH_SCREEN_H

/* Private Network's screens (DESIGN.md 11.88; src/meshd.h is the engine):
 * MENU > Connections > Private Network, the services this image has, the
 * page before a sign-in with its picture, the one a phone gives the token
 * through, the wait, the network's devices, and one device's details. */

#include <stdbool.h>
#include <stddef.h>

#include "app.h"

/* Once at the start, after the library and the profile */
void mesh_start(void);
/* Every pass out of a game (tick_theme); `home` on the shelf's own pass */
void mesh_tick(app *a, bool home);

#endif
