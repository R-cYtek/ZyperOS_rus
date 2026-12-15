/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RGB20S_BUTTONS_H
#define ZYPEROS_RGB20S_BUTTONS_H

/* The Powkiddy RGB20S's controls as printed (src/device/profile.h). Its
 * board is the R36S's design, so its keys send the R36S's codes on the same
 * pins (src/device/r36s_input.h; docs/devices/r36s.md, "The Powkiddy
 * RGB20S"), but its case is its own, as its maker's pictures show it: the
 * sticks under the glass, the speaker's slots between them, SELECT and START
 * under the slots, FN a crescent under them, and the d-pad and A B X Y low
 * on the face. Everything is the R36S's buttons table but where the case
 * prints or shapes a key otherwise, said beside it. */

#include "profile.h"

static const dev_button rgb20s_buttons[] = {
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	/* A right, B bottom, X top, Y left, the letters on the caps */
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* On a ridge across the back, side by side: L1 and R1 outside, L2 and
	 * R2 inside them, each one's name on it */
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	/* The sticks, pressed: drawn as the stick, its name on it */
	{ IN_L3,     "L3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	{ IN_R3,     "R3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	/* Round blank keys, the words printed on the body over them */
	{ IN_SELECT, "SELECT", DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_START,  "START",  DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* FN, printed on a crescent under SELECT and START, flat on top and
	 * round below (the maker's combination function key): the R36S's is
	 * round */
	{ IN_MENU,   "FN",     DEV_CAP_CRESCENT, DEV_ICON_NONE, 0 },
	/* The volume rocker on the right side, + towards the top */
	{ IN_VOLUP,  "VOL+",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	/* POWER, a pill on the left side, over the reset key */
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The RK3326's two sensors as px30.dtsi names their zones, as the R36S's */
static const char *const rgb20s_zones[] = { "soc-thermal", "gpu-thermal", NULL };

#endif
