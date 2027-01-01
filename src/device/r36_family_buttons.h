/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36_FAMILY_BUTTONS_H
#define ZYPEROS_R36_FAMILY_BUTTONS_H

/* The R36XX and RX6H have the same labelled caps, including the pills
 * for SELECT and START. Only the R36XX has FN and a volume rocker. */
#include "profile.h"

#define R36_PILL_KEYS \
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 }, \
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 }, \
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 }, \
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 }, \
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 }, \
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 }, \
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 }, \
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 }, \
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 }, \
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 }, \
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 }, \
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 }, \
	{ IN_L3,     "L3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 }, \
	{ IN_R3,     "R3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 }, \
	{ IN_SELECT, "SELECT", DEV_CAP_PILL,     DEV_ICON_NONE, 0 }, \
	{ IN_START,  "START",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 }, \
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 }

static const dev_button r36xx_buttons[] = {
	R36_PILL_KEYS,
	{ IN_MENU,  "FN",   DEV_CAP_ROUND,  DEV_ICON_NONE, 0 },
	{ IN_VOLUP, "VOL+", DEV_CAP_ROCKER, DEV_ICON_NONE, 0 },
	{ IN_VOLDN, "VOL-", DEV_CAP_ROCKER, DEV_ICON_NONE, 0 },
};

static const dev_button rx6h_buttons[] = {
	R36_PILL_KEYS,
	{ IN_VOLUP, "VOL+", DEV_CAP_PILL, DEV_ICON_NONE, 0 },
	{ IN_VOLDN, "VOL-", DEV_CAP_PILL, DEV_ICON_NONE, 0 },
};

#endif
