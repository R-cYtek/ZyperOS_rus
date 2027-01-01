/* SPDX-License-Identifier: GPL-3.0-only */
/* R36 Pro illustration. Use the same millimetres as tools/build-r36pro-model.py.
 * The estimates in r36pro_measures.h also apply to this drawing.
 * The rotating view uses the square face keys and heart keys.
 * These controls describe artwork only, not an input mapping. */
#include "td_model.h"
#include "r36pro_measures.h"

#define SIDE_X (R36PRO_SIDE_D - R36PRO_GRIP_D / 2.0f)
#define VOL_R  (R36PRO_VOL_L / 4.0f)
#define TOP1 ((R36PRO_L1_TOP_OUT + R36PRO_L1_TOP_IN) / 2.0f)
#define TOP2 ((R36PRO_L2_TOP_OUT + R36PRO_L2_TOP_IN) / 2.0f)

static const td_part r36pro_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, R36PRO_DPAD_X, R36PRO_DPAD_Z, R36PRO_DPAD_SPAN / 2.0f },
	{ TD_A,      TD_FACE_FRONT, R36PRO_A_X, R36PRO_A_Z, R36PRO_KEY / 2.0f },
	{ TD_B,      TD_FACE_FRONT, R36PRO_B_X, R36PRO_B_Z, R36PRO_KEY / 2.0f },
	{ TD_X,      TD_FACE_FRONT, R36PRO_X_X, R36PRO_X_Z, R36PRO_KEY / 2.0f },
	{ TD_Y,      TD_FACE_FRONT, R36PRO_Y_X, R36PRO_Y_Z, R36PRO_KEY / 2.0f },
	{ TD_MENU,   TD_FACE_FRONT, 0.0f, R36PRO_FN_Z, R36PRO_FN_D / 2.0f },
	{ TD_SELECT, TD_FACE_FRONT, -R36PRO_SELSTART_X, R36PRO_SELSTART_Z, R36PRO_HEART_W / 2.0f },
	{ TD_START,  TD_FACE_FRONT, R36PRO_SELSTART_X, R36PRO_SELSTART_Z, R36PRO_HEART_W / 2.0f },
	/* Stick diameters become radii here. */
	{ TD_L3,     TD_FACE_FRONT, -R36PRO_STICK_X, R36PRO_STICK_Z, R36PRO_STICK_CAP / 2.0f },
	{ TD_R3,     TD_FACE_FRONT, R36PRO_STICK_X, R36PRO_STICK_Z, R36PRO_STICK_CAP / 2.0f },
	{ TD_POWER,  TD_FACE_LEFT, SIDE_X, R36PRO_POWER_Z, R36PRO_POWER_L / 2.0f },
	{ TD_VOLUP,  TD_FACE_RIGHT, SIDE_X, R36PRO_VOL_Z + VOL_R, VOL_R },
	{ TD_VOLDN,  TD_FACE_RIGHT, SIDE_X, R36PRO_VOL_Z - VOL_R, VOL_R },
	{ TD_L1,     TD_FACE_LEDGE, -R36PRO_L1_X, TOP1, R36PRO_L1_W / 2.0f },
	{ TD_L2,     TD_FACE_LEDGE, -R36PRO_L2_X, TOP2, R36PRO_L2_W / 2.0f },
	{ TD_R2,     TD_FACE_LEDGE, R36PRO_L2_X, TOP2, R36PRO_L2_W / 2.0f },
	{ TD_R1,     TD_FACE_LEDGE, R36PRO_L1_X, TOP1, R36PRO_L1_W / 2.0f },
};

static const td_flat_key r36pro_keys[] = {
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_MENU, .hint = TD_HINT_RIGHT },
	{ .key = TD_SELECT, .under = "SELECT", .hint = TD_HINT_LEFT },
	{ .key = TD_START, .under = "START", .hint = TD_HINT_RIGHT },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_POWER, .hint = TD_HINT_RIGHT },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_LEFT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_LEFT },
};

static const td_flat_label r36pro_labels[] = {
	{ "FN", 0.0f, R36PRO_FN_WORD_Z, false },
	{ "POWER", -(R36PRO_BODY_W / 2.0f + 3.6f), R36PRO_POWER_Z, true },
	{ "VOL", (R36PRO_BODY_W / 2.0f + 3.6f), R36PRO_VOL_Z, true },
};

static const td_flat_stick r36pro_sticks[] = {
	{ -R36PRO_STICK_X, R36PRO_STICK_Z, R36PRO_STICK_WELL / 2.0f, R36PRO_STICK_CAP / 2.0f },
	{  R36PRO_STICK_X, R36PRO_STICK_Z, R36PRO_STICK_WELL / 2.0f, R36PRO_STICK_CAP / 2.0f },
};

static const td_flat r36pro_flat = {
	/* The flat renderer uses one radius for all four corners. */
	.corner = (R36PRO_CORNER_TOP + R36PRO_CORNER_BOT) / 2.0f,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, R36PRO_GLASS_Z, R36PRO_GLASS_W, R36PRO_GLASS_H }, .glass_r = 0.95f,
	.screen = { 0, R36PRO_GLASS_Z, R36PRO_SCREEN_W, R36PRO_SCREEN_H },
	.dpad_arm = R36PRO_DPAD_ARM / 2.0f,
	.side_out = 0.8f, .side_w = R36PRO_SIDE_W, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xF7F7F5, .body = 0xECECE8, .body_lo = 0xD5D5D1, .recess_c = 0xC7C7C3,
	.cap = 0x17181A, .cap_down = 0x0E0F11, .marking = 0x83858C, .glass_c = 0x0A0B0D, .light_off = 0xC7C7C3,
	.keys = r36pro_keys, .n_keys = (int)(sizeof r36pro_keys / sizeof r36pro_keys[0]),
	.labels = r36pro_labels, .n_labels = (int)(sizeof r36pro_labels / sizeof r36pro_labels[0]),
	.sticks = r36pro_sticks, .n_sticks = (int)(sizeof r36pro_sticks / sizeof r36pro_sticks[0]),
	.stick_keys = true,
};

/* Match the R36S view heights in the tutorial and Controls tab. */
#define SCALE(s) ((s) * 119.0f / R36PRO_BODY_H)
const td_model td_model_r36pro = {
	.name = "R36 Pro",
	.art = TD_ART_R36PRO,
	.body_w = R36PRO_BODY_W, .body_h = R36PRO_BODY_H,
	.lean_centre = 13.0f,
	.parts = r36pro_parts, .n_parts = (int)(sizeof r36pro_parts / sizeof r36pro_parts[0]),
	.front = { 10.0f, SCALE(2.4f), 0.0f },
	.right = { 52.0f, SCALE(2.65f), 0.0f },
	.left = { -52.0f, SCALE(2.65f), 0.0f },
	.both = { 10.0f, SCALE(2.4f), 0.0f },
	.top = { 10.0f, SCALE(2.4f), 0.0f },
	.back = { 160.0f, SCALE(2.25f), 20.0f },
	.tab = { 10.0f, SCALE(2.1f), 0.0f },
	.keep_tour = { 0, 76, 276, 372 },
	.keep_tab = { 118, 155, 236, 310 },
	.flat = &r36pro_flat,
};
