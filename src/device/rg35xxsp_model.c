/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX SP's 3D drawing as data (src/device/td_model.h), in
 * millimetres: its measures are rg35xxsp_measures.h's, each with where it
 * comes from, all estimates from the maker's pictures until a unit is
 * measured.
 *
 * A clamshell, its lid standing open at 135 degrees (RG35XXSP_LID_OPEN,
 * src/tourdevice.c's lid_deg), its keys' places on the base read open flat:
 * the lid above the hinge, its glass over the
 * 3.5 in 4:3 screen; the base below it with every key. On the base's face:
 * MENU, small and round, in the middle under the hinge; the d-pad on the
 * left and A B X Y on the right (A right, B bottom, X top, Y left), each in
 * a round shallow well; the speaker's holes between the wells under them;
 * SELECT and START round at the bottom, either side of the middle. The left
 * side: the volume key, VOL+ its top half; the right side: POWER, a pill,
 * and RESET under it (art only). The shoulders stand on the base's top
 * behind the lid, L1 and R1 outside: the lid is the slab art's thin part and
 * the base the thick part behind it, its top the ledge, so the slab art
 * draws it with its own measures and its hinge, wells and rings
 * (src/tourdevice.c, SLAB_RG35XXSP). No SDL. */
#include "td_model.h"
#include "rg35xxsp_measures.h"

/* A side key across the base's side, from its front */
#define SIDE_X  (-RG35XXSP_BASE_DEPTH / 2.0f + RG35XXSP_SIDE_IN)

static const td_part rg35xxsp_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, RG35XXSP_DPAD_X, RG35XXSP_DPAD_Z, RG35XXSP_DPAD_R },
	{ TD_A,      TD_FACE_FRONT, RG35XXSP_ABXY_X + RG35XXSP_ABXY_D, RG35XXSP_ABXY_Z, RG35XXSP_FACE_R },
	{ TD_B,      TD_FACE_FRONT, RG35XXSP_ABXY_X, RG35XXSP_ABXY_Z - RG35XXSP_ABXY_D, RG35XXSP_FACE_R },
	{ TD_X,      TD_FACE_FRONT, RG35XXSP_ABXY_X, RG35XXSP_ABXY_Z + RG35XXSP_ABXY_D, RG35XXSP_FACE_R },
	{ TD_Y,      TD_FACE_FRONT, RG35XXSP_ABXY_X - RG35XXSP_ABXY_D, RG35XXSP_ABXY_Z, RG35XXSP_FACE_R },
	{ TD_MENU,   TD_FACE_FRONT, 0.0f, RG35XXSP_MENU_Z, RG35XXSP_MENU_R },
	{ TD_SELECT, TD_FACE_FRONT, -RG35XXSP_SELSTART_X, RG35XXSP_SELSTART_Z, RG35XXSP_SELSTART_R },
	{ TD_START,  TD_FACE_FRONT, RG35XXSP_SELSTART_X, RG35XXSP_SELSTART_Z, RG35XXSP_SELSTART_R },
	/* The volume key on the left, its two halves meeting at its middle;
	 * POWER on the right */
	{ TD_VOLUP,  TD_FACE_LEFT,  SIDE_X, RG35XXSP_VOL_Z + RG35XXSP_VOL_R, RG35XXSP_VOL_R },
	{ TD_VOLDN,  TD_FACE_LEFT,  SIDE_X, RG35XXSP_VOL_Z - RG35XXSP_VOL_R, RG35XXSP_VOL_R },
	{ TD_POWER,  TD_FACE_RIGHT, SIDE_X, RG35XXSP_POWER_Z, RG35XXSP_POWER_R },
	/* On the base's top behind the lid, standing up to their tops: their
	 * half widths, L1 and R1 at the body's edges */
	{ TD_L1,     TD_FACE_LEDGE, -RG35XXSP_L1_X, RG35XXSP_SHOULDER_Z, RG35XXSP_SHOULDER_R },
	{ TD_L2,     TD_FACE_LEDGE, -RG35XXSP_L2_X, RG35XXSP_SHOULDER_Z, RG35XXSP_SHOULDER_R },
	{ TD_R2,     TD_FACE_LEDGE, RG35XXSP_L2_X, RG35XXSP_SHOULDER_Z, RG35XXSP_SHOULDER_R },
	{ TD_R1,     TD_FACE_LEDGE, RG35XXSP_L1_X, RG35XXSP_SHOULDER_Z, RG35XXSP_SHOULDER_R },
};

/* Drawn flat (td_model.h): desk mode's window and the Simulator's. The
 * silver SP of the maker's pictures: a light grey body, grey keys, A B X Y's
 * letters on their caps, M on MENU, SELECT and START printed over theirs */
static const td_flat_key rg35xxsp_flat_keys[] = {
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_MENU, .label = "M", .hint = TD_HINT_ABOVE },
	{ .key = TD_SELECT, .hint = TD_HINT_LEFT },
	{ .key = TD_START, .hint = TD_HINT_RIGHT },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_RIGHT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_RIGHT },
	{ .key = TD_POWER, .hint = TD_HINT_LEFT },
};
/* SELECT's and START's words over their keys; VOL's and POWER's beside the
 * body, turned */
static const td_flat_label rg35xxsp_flat_labels[] = {
	{ "SELECT", -RG35XXSP_SELSTART_X, RG35XXSP_SELSTART_Z + 9.0f, false },
	{ "START", RG35XXSP_SELSTART_X, RG35XXSP_SELSTART_Z + 9.0f, false },
	{ "VOL", -(RG35XXSP_BODY_W / 2.0f + 3.6f), RG35XXSP_VOL_Z, true },
	{ "POWER", RG35XXSP_BODY_W / 2.0f + 3.6f, RG35XXSP_POWER_Z, true },
};
static const td_flat rg35xxsp_flat = {
	.corner = RG35XXSP_CORNER_BOT,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, RG35XXSP_GLASS_Z, RG35XXSP_GLASS_W, RG35XXSP_GLASS_H }, .glass_r = 1.0f,
	.screen = { 0, RG35XXSP_GLASS_Z, RG35XXSP_SCREEN_W, RG35XXSP_SCREEN_H },
	.dpad_arm = RG35XXSP_DPAD_ARM,
	.side_out = 0.8f, .side_w = RG35XXSP_SIDE_W, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xE2E4E7, .body = 0xD0D3D7, .body_lo = 0xB8BCC1, .recess_c = 0xC2C5CA,
	.cap = 0x9FA3A8, .cap_down = 0x84888D, .marking = 0x74787E, .glass_c = 0x0A0B0D, .light_off = 0xB8BCC1,
	.keys = rg35xxsp_flat_keys, .n_keys = (int)(sizeof rg35xxsp_flat_keys / sizeof rg35xxsp_flat_keys[0]),
	.labels = rg35xxsp_flat_labels,
	.n_labels = (int)(sizeof rg35xxsp_flat_labels / sizeof rg35xxsp_flat_labels[0]),
};

const td_model td_model_rg35xxsp = {
	.name = "Anbernic RG35XX SP",
	.art = TD_ART_RG35XXSP,
	.body_w = RG35XXSP_BODY_W,
	.body_h = RG35XXSP_BODY_H,
	/* MENU, SELECT and START are the middle (START's edge 10.9 out); Y,
	 * at 13.1, is the right's */
	.lean_centre = 12.0f,
	.parts = rg35xxsp_parts,
	.n_parts = (int)(sizeof rg35xxsp_parts / sizeof rg35xxsp_parts[0]),
	/* As tall in the tutorial and on the Controls tab as the Pixel 2 (81 x
	 * 3.55 and 81 x 3.15 units), open flat 160.4 tall; its turns and its
	 * back smaller, as its lid standing open reaches toward the eye */
	.front = { 10.0f, 1.79f, 0.0f },
	.right = { 52.0f, 1.60f, 0.0f },
	.left = { -52.0f, 1.60f, 0.0f },
	.both = { 10.0f, 1.79f, 0.0f },
	.top = { 10.0f, 1.79f, 0.0f },
	.back = { 160.0f, 1.45f, 20.0f },
	.tab = { 10.0f, 1.59f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device rg35xxsp (src/tourdevice.c,
	 * td_box_holds), with two units to spare, the lid standing open (it
	 * comes toward the eye, so its turns are drawn smaller than the R36S's):
	 * the tutorial's reaches x 6.5 to 262.0 and y 131.8 to 419.5 on the
	 * screen, the Controls tab's 126 left of its middle to 99 right and 126
	 * up to 149 down */
	.keep_tour = { 4, 129, 261, 293 },
	.keep_tab = { 128, 128, 229, 279 },
	.flat = &rg35xxsp_flat,
};
