/* SPDX-License-Identifier: GPL-3.0-only */
/* RX6H artwork only. Measures from rx6h_measures.h and the shoulder
 * profiles in tools/build-rx6h-model.py. The two sticks are staggered.
 * POWER and volume are on top. There is no separate MENU key. */
#include "td_model.h"
#include "rx6h_measures.h"

#define TOP (RX6H_BODY_H / 2.0f)
/* The ends at L1_Z1 and L2_Z1 on the BODY outline in the Blender model.
 * L2 and R2 are behind the first pair, not inboard of them. */
#define END1 72.2f
#define END2 73.7f
#define MID1 ((RX6H_L1_X0 + END1) / 2.0f)
#define MID2 ((RX6H_L2_X0 + END2) / 2.0f)
#define RAD1 ((END1 - RX6H_L1_X0) / 2.0f)
#define RAD2 ((END2 - RX6H_L2_X0) / 2.0f)

static const td_part rx6h_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, RX6H_DPAD_X, RX6H_DPAD_Z, RX6H_DPAD_R },
	{ TD_A,      TD_FACE_FRONT, RX6H_FACE_X + RX6H_FACE_D, RX6H_FACE_Z, RX6H_FACE_R },
	{ TD_B,      TD_FACE_FRONT, RX6H_FACE_X, RX6H_FACE_Z - RX6H_FACE_D, RX6H_FACE_R },
	{ TD_X,      TD_FACE_FRONT, RX6H_FACE_X, RX6H_FACE_Z + RX6H_FACE_D, RX6H_FACE_R },
	{ TD_Y,      TD_FACE_FRONT, RX6H_FACE_X - RX6H_FACE_D, RX6H_FACE_Z, RX6H_FACE_R },
	{ TD_SELECT, TD_FACE_FRONT, -RX6H_SELSTART_X, RX6H_SELSTART_Z, RX6H_SELSTART_W / 2.0f },
	{ TD_START,  TD_FACE_FRONT,  RX6H_SELSTART_X, RX6H_SELSTART_Z, RX6H_SELSTART_W / 2.0f },
	{ TD_L3,     TD_FACE_FRONT, RX6H_LSTICK_X, RX6H_LSTICK_Z, RX6H_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT, RX6H_RSTICK_X, RX6H_RSTICK_Z, RX6H_STICK_CAP },
	{ TD_L1,     TD_FACE_TOP, -MID1, TOP + 1.1f, RAD1 },
	{ TD_L2,     TD_FACE_TOP, -MID2, TOP + 3.0f, RAD2 },
	{ TD_VOLUP,  TD_FACE_TOP, RX6H_VOLUP_X, TOP + .8f, RX6H_TOPKEY_W / 2.0f },
	{ TD_VOLDN,  TD_FACE_TOP, RX6H_VOLDN_X, TOP + .8f, RX6H_TOPKEY_W / 2.0f },
	{ TD_POWER,  TD_FACE_TOP, RX6H_POWER_X, TOP + .8f, RX6H_TOPKEY_W / 2.0f },
	{ TD_R2,     TD_FACE_TOP, MID2, TOP + 3.0f, RAD2 },
	{ TD_R1,     TD_FACE_TOP, MID1, TOP + 1.1f, RAD1 },
};

static const td_flat_key rx6h_keys[] = {
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_SELECT, .hint = TD_HINT_BELOW, .thick = RX6H_SELSTART_H },
	{ .key = TD_START, .hint = TD_HINT_BELOW, .thick = RX6H_SELSTART_H },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON, .y = TOP + 4.8f },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON, .y = TOP + 4.8f },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_ON },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_ON },
	{ .key = TD_POWER, .hint = TD_HINT_ON },
};
static const td_flat_label rx6h_labels[] = {
	{ "SELECT", -RX6H_SELSTART_X, RX6H_WORD_Z, false },
	{ "START", RX6H_SELSTART_X, RX6H_WORD_Z, false },
};
static const td_flat_stick rx6h_sticks[] = {
	{ RX6H_LSTICK_X, RX6H_LSTICK_Z, RX6H_STICK_WELL, RX6H_STICK_CAP },
	{ RX6H_RSTICK_X, RX6H_RSTICK_Z, RX6H_STICK_WELL, RX6H_STICK_CAP },
};
static const td_flat rx6h_flat = {
	.corner = 24.0f,
	.margin_x = 6.0f, .margin_top = 8.0f, .margin_bottom = 2.5f,
	.glass = { 0, RX6H_GLASS_Z, RX6H_GLASS_W, RX6H_GLASS_H }, .glass_r = RX6H_GLASS_R,
	.screen = { 0, RX6H_SCREEN_Z, RX6H_SCREEN_W, RX6H_SCREEN_H },
	.dpad_arm = RX6H_DPAD_ARM,
	.shoulder_rise = .65f, .shoulder_h = 3.6f,
	.body_hi = 0xF5F5F8, .body = 0xE9E9EC, .body_lo = 0xD2D3D8, .recess_c = 0x1C1D20,
	.cap = 0xDFE0E3, .cap_down = 0xB4B6BB, .marking = 0x32343A, .glass_c = 0x07080B,
	.keys = rx6h_keys, .n_keys = sizeof rx6h_keys / sizeof rx6h_keys[0],
	.labels = rx6h_labels, .n_labels = sizeof rx6h_labels / sizeof rx6h_labels[0],
	.sticks = rx6h_sticks, .n_sticks = sizeof rx6h_sticks / sizeof rx6h_sticks[0],
	.stick_keys = true,
};

const td_model td_model_rx6h = {
	.name = "RX6H", .art = TD_ART_RX6H,
	.body_w = RX6H_BODY_W, .body_h = RX6H_BODY_H, .lean_centre = 20.0f,
	.parts = rx6h_parts, .n_parts = sizeof rx6h_parts / sizeof rx6h_parts[0],
	/* The landscape view at approximately the R36H's projected width. */
	.front = { 8.0f, 1.30f, 0 }, .tab = { 8.0f, 1.30f, 0 },
	.right = { 52.0f, 1.30f, 0 }, .left = { -52.0f, 1.30f, 0 },
	.both = { 8.0f, 1.30f, 0 }, .back = { 8.0f, 1.30f, 0 },
	.top = { 0, 1.30f, TD_PITCH_DEG },
	.keep_tour = { 0, 165, 276, 180 }, .keep_tab = { 138, 105, 276, 210 },
	.flat = &rx6h_flat,
};
