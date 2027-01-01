/* SPDX-License-Identifier: GPL-3.0-only */
/* R36XX illustration. Use the same millimetres as tools/build-r36xx-model.py.
 * The estimates in r36xx_measures.h also apply to this drawing.
 * The tutorial angles SELECT and START; the flat view draws level pills.
 * These controls describe artwork only, not an input mapping. */
#include "td_model.h"
#include "r36xx_measures.h"

#define SIDE_X (R36XX_SIDE_D - R36XX_LOW_D / 2.0f)
#define VOL_R  (R36XX_VOL_L / 4.0f)
#define TOP1 R36XX_L1_TOP
#define TOP2 R36XX_L2_TOP

static const td_part r36xx_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, R36XX_DPAD_X, R36XX_DPAD_Z, R36XX_DPAD_SPAN / 2.0f },
	{ TD_A,      TD_FACE_FRONT, R36XX_FACE_X + R36XX_FACE_D, R36XX_FACE_Z, R36XX_FACE_R },
	{ TD_B,      TD_FACE_FRONT, R36XX_FACE_X, R36XX_FACE_Z - R36XX_FACE_D, R36XX_FACE_R },
	{ TD_X,      TD_FACE_FRONT, R36XX_FACE_X, R36XX_FACE_Z + R36XX_FACE_D, R36XX_FACE_R },
	{ TD_Y,      TD_FACE_FRONT, R36XX_FACE_X - R36XX_FACE_D, R36XX_FACE_Z, R36XX_FACE_R },
	{ TD_MENU,   TD_FACE_FRONT, 0.0f, R36XX_FN_Z, R36XX_FN_R },
	{ TD_SELECT, TD_FACE_FRONT, -R36XX_PILL_X, R36XX_PILL_Z, R36XX_PILL_L / 2.0f },
	{ TD_START,  TD_FACE_FRONT, R36XX_PILL_X, R36XX_PILL_Z, R36XX_PILL_L / 2.0f },
	/* The stick measures are radii. */
	{ TD_L3,     TD_FACE_FRONT, -R36XX_STICK_X, R36XX_STICK_Z, R36XX_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT, R36XX_STICK_X, R36XX_STICK_Z, R36XX_STICK_CAP },
	{ TD_POWER,  TD_FACE_LEFT, SIDE_X, R36XX_POWER_Z, R36XX_POWER_L / 2.0f },
	{ TD_VOLUP,  TD_FACE_RIGHT, SIDE_X, R36XX_VOL_Z + VOL_R, VOL_R },
	{ TD_VOLDN,  TD_FACE_RIGHT, SIDE_X, R36XX_VOL_Z - VOL_R, VOL_R },
	{ TD_L1,     TD_FACE_LEDGE, -R36XX_L1_X, TOP1, R36XX_L1_W / 2.0f },
	{ TD_L2,     TD_FACE_LEDGE, -R36XX_L2_X, TOP2, R36XX_L2_W / 2.0f },
	{ TD_R2,     TD_FACE_LEDGE, R36XX_L2_X, TOP2, R36XX_L2_W / 2.0f },
	{ TD_R1,     TD_FACE_LEDGE, R36XX_L1_X, TOP1, R36XX_L1_W / 2.0f },
};

static const td_flat_key r36xx_keys[] = {
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_MENU, .hint = TD_HINT_RIGHT },
	{ .key = TD_SELECT, .under = "SELECT", .hint = TD_HINT_LEFT, .thick = R36XX_PILL_W },
	{ .key = TD_START, .under = "START", .hint = TD_HINT_RIGHT, .thick = R36XX_PILL_W },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_POWER, .hint = TD_HINT_RIGHT },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_LEFT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_LEFT },
};

static const td_flat_label r36xx_labels[] = {
	{ "FN", 0.0f, R36XX_FN_WORD_Z, false },
	{ "POWER", -(R36XX_BODY_W / 2.0f + 3.6f), R36XX_POWER_Z, true },
	{ "VOL", (R36XX_BODY_W / 2.0f + 3.6f), R36XX_VOL_Z, true },
};

static const td_flat_stick r36xx_sticks[] = {
	{ -R36XX_STICK_X, R36XX_STICK_Z, R36XX_STICK_WELL, R36XX_STICK_CAP },
	{  R36XX_STICK_X, R36XX_STICK_Z, R36XX_STICK_WELL, R36XX_STICK_CAP },
};

static const td_flat r36xx_flat = {
	/* The flat renderer uses one radius for all four corners. */
	.corner = (R36XX_CORNER_TOP + R36XX_CORNER_BOT) / 2.0f,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, R36XX_GLASS_Z, R36XX_GLASS_W, R36XX_GLASS_H }, .glass_r = R36XX_GLASS_R,
	.screen = { 0, R36XX_SCREEN_Z, R36XX_SCREEN_W, R36XX_SCREEN_H },
	.dpad_arm = R36XX_DPAD_ARM / 2.0f,
	.side_out = 0.8f, .side_w = R36XX_SIDE_W, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xF5F3EE, .body = 0xE6E4DF, .body_lo = 0xD0CEC9, .recess_c = 0xC3C1BC,
	.cap = 0x1B1C1F, .cap_down = 0x0E0F11, .marking = 0x83858C, .glass_c = 0x0A0B0D, .light_off = 0xC3C1BC,
	.keys = r36xx_keys, .n_keys = (int)(sizeof r36xx_keys / sizeof r36xx_keys[0]),
	.labels = r36xx_labels, .n_labels = (int)(sizeof r36xx_labels / sizeof r36xx_labels[0]),
	.sticks = r36xx_sticks, .n_sticks = (int)(sizeof r36xx_sticks / sizeof r36xx_sticks[0]),
	.stick_keys = true,
};

/* Match the R36S view heights in the tutorial and Controls tab. */
#define SCALE(s) ((s) * 119.0f / R36XX_BODY_H)
const td_model td_model_r36xx = {
	.name = "R36XX",
	.art = TD_ART_R36XX,
	.body_w = R36XX_BODY_W, .body_h = R36XX_BODY_H,
	.lean_centre = 13.0f,
	.parts = r36xx_parts, .n_parts = (int)(sizeof r36xx_parts / sizeof r36xx_parts[0]),
	.front = { 10.0f, SCALE(2.4f), 0.0f },
	.right = { 52.0f, SCALE(2.65f), 0.0f },
	.left = { -52.0f, SCALE(2.65f), 0.0f },
	.both = { 10.0f, SCALE(2.4f), 0.0f },
	.top = { 10.0f, SCALE(2.4f), 0.0f },
	.back = { 160.0f, SCALE(2.25f), 20.0f },
	.tab = { 10.0f, SCALE(2.1f), 0.0f },
	.keep_tour = { 0, 76, 276, 372 },
	.keep_tab = { 118, 155, 236, 310 },
	.flat = &r36xx_flat,
};
