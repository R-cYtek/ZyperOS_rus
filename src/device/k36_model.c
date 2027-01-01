/* SPDX-License-Identifier: GPL-3.0-only */
/* K36 illustration. Use the same millimetres as tools/build-k36-model.py.
 * The estimates in k36_measures.h also apply to this drawing.
 * Horizontal FN, SELECT and START pills. POWER right, volume left.
 * These controls describe artwork only, not an input mapping. */
#include "td_model.h"
#include "k36_measures.h"

#define SIDE_X (K36_SIDE_D - K36_CREST_D / 2.0f)
#define VOL_R  (K36_VOL_L / 4.0f)
#define TOP1 K36_L1_TOP
#define TOP2 K36_L2_TOP

static const td_part k36_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, K36_DPAD_X, K36_DPAD_Z, K36_DPAD_SPAN / 2.0f },
	{ TD_A,      TD_FACE_FRONT, K36_FACE_X + K36_FACE_D, K36_FACE_Z, K36_FACE_R },
	{ TD_B,      TD_FACE_FRONT, K36_FACE_X, K36_FACE_Z - K36_FACE_D, K36_FACE_R },
	{ TD_X,      TD_FACE_FRONT, K36_FACE_X, K36_FACE_Z + K36_FACE_D, K36_FACE_R },
	{ TD_Y,      TD_FACE_FRONT, K36_FACE_X - K36_FACE_D, K36_FACE_Z, K36_FACE_R },
	{ TD_MENU,   TD_FACE_FRONT, 0.0f, K36_FN_Z, K36_PILL_W / 2.0f },
	{ TD_SELECT, TD_FACE_FRONT, -K36_SELSTART_X, K36_SELSTART_Z, K36_PILL_W / 2.0f },
	{ TD_START,  TD_FACE_FRONT, K36_SELSTART_X, K36_SELSTART_Z, K36_PILL_W / 2.0f },
	/* The stick measures are radii. */
	{ TD_L3,     TD_FACE_FRONT, -K36_STICK_X, K36_STICK_Z, K36_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT, K36_STICK_X, K36_STICK_Z, K36_STICK_CAP },
	{ TD_POWER,  TD_FACE_RIGHT, SIDE_X, K36_POWER_Z, K36_POWER_L / 2.0f },
	{ TD_VOLUP,  TD_FACE_LEFT, SIDE_X, K36_VOL_Z + VOL_R, VOL_R },
	{ TD_VOLDN,  TD_FACE_LEFT, SIDE_X, K36_VOL_Z - VOL_R, VOL_R },
	{ TD_L1,     TD_FACE_LEDGE, -K36_L1_X, TOP1, K36_L1_W / 2.0f },
	{ TD_L2,     TD_FACE_LEDGE, -K36_L2_X, TOP2, K36_L2_W / 2.0f },
	{ TD_R2,     TD_FACE_LEDGE, K36_L2_X, TOP2, K36_L2_W / 2.0f },
	{ TD_R1,     TD_FACE_LEDGE, K36_L1_X, TOP1, K36_L1_W / 2.0f },
};

static const td_flat_key k36_keys[] = {
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_MENU, .label = "FN", .hint = TD_HINT_RIGHT, .thick = K36_PILL_H },
	{ .key = TD_SELECT, .label = "SELECT", .hint = TD_HINT_LEFT, .thick = K36_PILL_H },
	{ .key = TD_START, .label = "START", .hint = TD_HINT_RIGHT, .thick = K36_PILL_H },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_POWER, .hint = TD_HINT_LEFT },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_RIGHT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_RIGHT },
};

static const td_flat_label k36_labels[] = {
	{ "POWER", (K36_BODY_W / 2.0f + 3.6f), K36_POWER_Z, true },
	{ "VOL", -(K36_BODY_W / 2.0f + 3.6f), K36_VOL_Z, true },
};

static const td_flat_stick k36_sticks[] = {
	{ -K36_STICK_X, K36_STICK_Z, K36_STICK_WELL, K36_STICK_CAP },
	{  K36_STICK_X, K36_STICK_Z, K36_STICK_WELL, K36_STICK_CAP },
};

static const td_flat k36_flat = {
	/* The flat renderer uses one radius for all four corners. */
	.corner = (K36_CORNER_TOP + K36_CORNER_BOT) / 2.0f,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, K36_GLASS_Z, K36_GLASS_W, K36_GLASS_H }, .glass_r = K36_GLASS_R,
	.screen = { 0, K36_SCREEN_Z, K36_SCREEN_W, K36_SCREEN_H },
	.recess = { 0, K36_SELSTART_Z, K36_HOLLOW_W, K36_HOLLOW_H }, .recess_r = K36_HOLLOW_H / 2.0f,
	.dpad_arm = K36_DPAD_ARM / 2.0f,
	.side_out = 0.8f, .side_w = K36_SIDE_W, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xCEC2B2, .body = 0xB9AD9D, .body_lo = 0xA09487, .recess_c = 0x908477,
	.cap = 0x1B1C1F, .cap_down = 0x0E0F11, .marking = 0x83858C, .glass_c = 0x0A0B0D, .light_off = 0x908477,
	.keys = k36_keys, .n_keys = (int)(sizeof k36_keys / sizeof k36_keys[0]),
	.labels = k36_labels, .n_labels = (int)(sizeof k36_labels / sizeof k36_labels[0]),
	.sticks = k36_sticks, .n_sticks = (int)(sizeof k36_sticks / sizeof k36_sticks[0]),
	.stick_keys = true,
};

/* Match the R36S view heights in the tutorial and Controls tab. */
#define SCALE(s) ((s) * 119.0f / K36_BODY_H)
const td_model td_model_k36 = {
	.name = "K36",
	.art = TD_ART_K36,
	.body_w = K36_BODY_W, .body_h = K36_BODY_H,
	.lean_centre = 14.0f,
	.parts = k36_parts, .n_parts = (int)(sizeof k36_parts / sizeof k36_parts[0]),
	.front = { 10.0f, SCALE(2.4f), 0.0f },
	.right = { 52.0f, SCALE(2.65f), 0.0f },
	.left = { -52.0f, SCALE(2.65f), 0.0f },
	.both = { 10.0f, SCALE(2.4f), 0.0f },
	.top = { 10.0f, SCALE(2.4f), 0.0f },
	.back = { 160.0f, SCALE(2.25f), 20.0f },
	.tab = { 10.0f, SCALE(2.1f), 0.0f },
	.keep_tour = { 0, 76, 276, 372 },
	.keep_tab = { 118, 155, 236, 310 },
	.flat = &k36_flat,
};
