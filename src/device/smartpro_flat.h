/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SMARTPRO_FLAT_H
#define ZYPEROS_SMARTPRO_FLAT_H

/* Desk mode and the Simulator show the same face on both Smart Pro
 * variants. As in LAND_SMARTPRO, the stick wells extend out to 9.6 mm.
 * Separate the two rows of shoulders so all four can be pressed from the
 * front. The model's own parts supply POWER and, on the S, L3 and R3. */
#include "td_model.h"
#include "smartpro_measures.h"

static const td_flat_key smartpro_flat_keys[] = {
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_SELECT, .label = "\xE2\x96\xA0", .under = "SELECT", .hint = TD_HINT_LEFT },
	{ .key = TD_START, .label = "\xE2\x96\xB6", .under = "START", .hint = TD_HINT_RIGHT },
	{ .key = TD_MENU, .label = "MENU", .hint = TD_HINT_RIGHT },
	{ .key = TD_L1, .label = "L", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON, .y = SMARTPRO_BODY_H / 2 + 4.8f },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON, .y = SMARTPRO_BODY_H / 2 + 4.8f },
	{ .key = TD_POWER, .hint = TD_HINT_ON },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_ON },
};
static const td_flat_stick smartpro_flat_sticks[] = {
	{ SMARTPRO_STICK_LX, SMARTPRO_STICK_Z, 9.6f, SMARTPRO_STICK_CAP },
	{ SMARTPRO_STICK_RX, SMARTPRO_STICK_Z, 9.6f, SMARTPRO_STICK_CAP },
};

#endif
