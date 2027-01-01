/* SPDX-License-Identifier: GPL-3.0-only */
/* R36 Ultra artwork only, from r36ultra_measures.h. Unlike the Ultra X,
 * its display is square, with POWER on the left and volume on the right.
 * The Blender model centres the depth on the lower part of the shell. */
#include "td_model.h"
#include "r36ultra_measures.h"

#define SIDE_X (R36ULTRA_SIDE_D - R36ULTRA_LOW_D / 2.0f)
#define VOL_R (R36ULTRA_VOL_L / 4.0f)
#define PILL_R (R36ULTRA_PILL_W / 2.0f)

static const td_part r36ultra_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, R36ULTRA_DPAD_X, R36ULTRA_DPAD_Z, R36ULTRA_DPAD_SPAN / 2.0f },
	{ TD_A,      TD_FACE_FRONT, R36ULTRA_FACE_X + R36ULTRA_FACE_D, R36ULTRA_FACE_Z, R36ULTRA_FACE_R },
	{ TD_B,      TD_FACE_FRONT, R36ULTRA_FACE_X, R36ULTRA_FACE_Z - R36ULTRA_FACE_D, R36ULTRA_FACE_R },
	{ TD_X,      TD_FACE_FRONT, R36ULTRA_FACE_X, R36ULTRA_FACE_Z + R36ULTRA_FACE_D, R36ULTRA_FACE_R },
	{ TD_Y,      TD_FACE_FRONT, R36ULTRA_FACE_X - R36ULTRA_FACE_D, R36ULTRA_FACE_Z, R36ULTRA_FACE_R },
	{ TD_SELECT, TD_FACE_FRONT, -R36ULTRA_SELSTART_X, R36ULTRA_SELSTART_Z, PILL_R },
	{ TD_START,  TD_FACE_FRONT, R36ULTRA_SELSTART_X, R36ULTRA_SELSTART_Z, PILL_R },
	{ TD_MENU,   TD_FACE_FRONT, 0, R36ULTRA_FN_Z, PILL_R },
	{ TD_L3,     TD_FACE_FRONT, -R36ULTRA_STICK_X, R36ULTRA_STICK_Z, R36ULTRA_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT, R36ULTRA_STICK_X, R36ULTRA_STICK_Z, R36ULTRA_STICK_CAP },
	{ TD_POWER,  TD_FACE_LEFT,  SIDE_X, R36ULTRA_POWER_Z, R36ULTRA_POWER_L / 2.0f },
	{ TD_VOLUP,  TD_FACE_RIGHT, SIDE_X, R36ULTRA_VOL_Z + VOL_R, VOL_R },
	{ TD_VOLDN,  TD_FACE_RIGHT, SIDE_X, R36ULTRA_VOL_Z - VOL_R, VOL_R },
	{ TD_L1,     TD_FACE_LEDGE, -R36ULTRA_L1_X, R36ULTRA_TRIG_TOP, R36ULTRA_L1_W / 2.0f },
	{ TD_L2,     TD_FACE_LEDGE, -R36ULTRA_L2_X, R36ULTRA_TRIG_TOP, R36ULTRA_L2_W / 2.0f },
	{ TD_R2,     TD_FACE_LEDGE, R36ULTRA_L2_X, R36ULTRA_TRIG_TOP, R36ULTRA_L2_W / 2.0f },
	{ TD_R1,     TD_FACE_LEDGE, R36ULTRA_L1_X, R36ULTRA_TRIG_TOP, R36ULTRA_L1_W / 2.0f },
};

static const td_flat_key r36ultra_keys[] = {
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_SELECT, .hint = TD_HINT_LEFT, .thick = R36ULTRA_PILL_H },
	{ .key = TD_START, .hint = TD_HINT_RIGHT, .thick = R36ULTRA_PILL_H },
	{ .key = TD_MENU, .hint = TD_HINT_RIGHT, .thick = R36ULTRA_PILL_H },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_LEFT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_LEFT },
	{ .key = TD_POWER, .hint = TD_HINT_RIGHT },
};
static const td_flat_label r36ultra_labels[] = {
	{ "SELECT", -R36ULTRA_SELSTART_X, R36ULTRA_SEL_WORD_Z, false },
	{ "START", R36ULTRA_SELSTART_X, R36ULTRA_SEL_WORD_Z, false },
	{ "FN", 0, R36ULTRA_FN_WORD_Z, false },
	{ "POWER", -(R36ULTRA_BODY_W / 2.0f + 3.6f), R36ULTRA_POWER_Z, true },
	{ "VOL", R36ULTRA_BODY_W / 2.0f + 3.6f, R36ULTRA_VOL_Z, true },
};
static const td_flat_stick r36ultra_sticks[] = {
	{ -R36ULTRA_STICK_X, R36ULTRA_STICK_Z, R36ULTRA_STICK_WELL, R36ULTRA_STICK_CAP },
	{ R36ULTRA_STICK_X, R36ULTRA_STICK_Z, R36ULTRA_STICK_WELL, R36ULTRA_STICK_CAP },
};
static const td_flat r36ultra_flat = {
	/* The flat face has one corner radius for the whole body. */
	.corner = (R36ULTRA_CORNER_TOP + R36ULTRA_CORNER_BOT) / 2.0f,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, R36ULTRA_GLASS_Z, R36ULTRA_GLASS_W, R36ULTRA_GLASS_H }, .glass_r = R36ULTRA_GLASS_R,
	.screen = { 0, R36ULTRA_SCREEN_Z, R36ULTRA_SCREEN_W, R36ULTRA_SCREEN_H },
	.dpad_arm = R36ULTRA_DPAD_ARM / 2.0f,
	.side_out = .8f, .side_w = R36ULTRA_SIDE_W, .shoulder_rise = .65f, .shoulder_h = 3.6f,
	.body_hi = 0xF5F1EA, .body = 0xE8E2D8, .body_lo = 0xD2CDC3, .recess_c = 0x08A8A6,
	.cap = 0xE6E0D5, .cap_down = 0xB9B7B1, .marking = 0x595751, .glass_c = 0x07080B,
	.keys = r36ultra_keys, .n_keys = sizeof r36ultra_keys / sizeof r36ultra_keys[0],
	.labels = r36ultra_labels, .n_labels = sizeof r36ultra_labels / sizeof r36ultra_labels[0],
	.sticks = r36ultra_sticks, .n_sticks = sizeof r36ultra_sticks / sizeof r36ultra_sticks[0],
	.stick_keys = true,
};

const td_model td_model_r36ultra = {
	.name = "R36 Ultra", .art = TD_ART_R36ULTRA,
	.body_w = R36ULTRA_BODY_W, .body_h = R36ULTRA_BODY_H,
	/* The centre pills end at 11.55 mm. The Y button starts at 14.35 mm. */
	.lean_centre = 13.0f,
	.parts = r36ultra_parts, .n_parts = sizeof r36ultra_parts / sizeof r36ultra_parts[0],
	/* The R36 Ultra X views at nearly the same physical height. */
	.front = { 10.0f, 1.97f, 0 }, .tab = { 10.0f, 1.74f, 0 },
	.right = { 52.0f, 2.15f, 0 }, .left = { -52.0f, 2.15f, 0 },
	.both = { 10.0f, 1.97f, 0 }, .top = { 10.0f, 1.97f, 0 },
	.back = { 160.0f, 1.83f, 20.0f },
	.keep_tour = { 10, 88, 258, 348 }, .keep_tab = { 111, 148, 224, 299 },
	.flat = &r36ultra_flat,
};
