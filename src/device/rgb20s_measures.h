/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RGB20S_MEASURES_H
#define ZYPEROS_RGB20S_MEASURES_H

/* The Powkiddy RGB20S's measures, in millimetres from the body's middle (x
 * right, z up; a depth from the middle of its thickness, the front
 * negative): the one place its drawing (rgb20s_model.c) and its art
 * (src/tourdevice.c, SLAB_RGB20S) read them from. No RGB20S has been
 * measured with calipers or a tape yet: every number here is an ESTIMATE
 * from published pictures, each says which, and a volunteer with calipers
 * replaces one and says so beside it.
 *
 * Its listings: 120 x 83 x 20.8 mm (some say 21, one 25), a 3.5 in 4:3
 * 640x480 panel.
 * Photo F: a review's photo of its front straight down from above,
 * 1280 x 720, the body 244 px across at its middle. The photo's top edge is
 * 3% wider than its bottom (the camera nearer the top), so each row is
 * scaled by its own width, 83 across: the body comes out 119.7 tall, within
 * 0.3% of the listings' 120. Each key's place is the middle of its dark cap.
 * Picture B: the maker's picture of its back, both sides turned a little
 * towards the camera, 7.0 px a mm down the sides (the body's 120 there): the
 * side keys, the card slots and the shoulders, down from the top edge.
 * Picture S: the maker's picture of its right side straight on (white), 2.62
 * px a mm by its 120 (314 px, read row by row): the thin part, the ridge and
 * the grip under it, and the shoulders' profile. Picture T: the maker's picture of its top straight on,
 * 6.87 px a mm by its 83: the shoulders across the back. */

/* ---- The body ------------------------------------------------------------ */
#define RGB20S_BODY_W    83.0f
#define RGB20S_BODY_H   120.0f
/* Its corners, photo F: the top ones 5.5 round, the bottom ones 6.5 */
#define RGB20S_CORNER_TOP 5.5f
#define RGB20S_CORNER_BOT 6.5f

/* ---- Front, photo F ------------------------------------------------------ */
/* The glass, the black of it: 79.1 x 61.1, 2.5 under the top edge, as
 * wide as the body lets it (2 mm of the body either side) */
#define RGB20S_GLASS_W   79.1f
#define RGB20S_GLASS_H   61.1f
#define RGB20S_GLASS_Z   27.0f
/* The sticks under the glass, 25.5 either side of the middle; their dark
 * bases 15.4 across, the caps on them */
#define RGB20S_STICK_X   25.5f
#define RGB20S_STICK_Z  -20.7f
#define RGB20S_STICK_WELL 7.7f
/* The speaker's slots between the sticks: two columns of three, 5.0 either
 * side of the middle, the rows 3.4 apart from z -14.5; the top and bottom
 * slots 6.8 long, the middle ones 4.8 and flush with the inner ends, 1.0
 * tall */
#define RGB20S_GRILLE_X   5.0f
#define RGB20S_GRILLE_Z -14.5f
#define RGB20S_GRILLE_DZ  3.4f
#define RGB20S_SLOT_LONG  6.8f
#define RGB20S_SLOT_SHORT 4.8f
#define RGB20S_SLOT_H     1.0f
/* SELECT and START under the slots, 7.5 either side of the middle, 7.2
 * across */
#define RGB20S_SELSTART_X  7.5f
#define RGB20S_SELSTART_Z -32.3f
#define RGB20S_SELSTART_R  3.6f
/* FN under them, 10.3 x 5.2, a crescent: flat on top, round below (the
 * maker calls it the combination function key) */
#define RGB20S_FN_Z     -41.8f
#define RGB20S_FN_R       5.15f
#define RGB20S_FN_H       5.2f
/* The d-pad low on the left, 22.4 across */
#define RGB20S_DPAD_X   -26.3f
#define RGB20S_DPAD_Z   -44.5f
#define RGB20S_DPAD_R    11.2f
/* A B X Y low on the right (A right, B bottom, X top, Y left), 6.9 across,
 * about their middle (26.1, -44.6) */
#define RGB20S_A_X       34.2f
#define RGB20S_A_Z      -44.8f
#define RGB20S_B_X       26.1f
#define RGB20S_B_Z      -52.9f
#define RGB20S_X_X       26.2f
#define RGB20S_X_Z      -36.4f
#define RGB20S_Y_X       17.9f
#define RGB20S_Y_Z      -44.7f
#define RGB20S_FACE_R     3.45f

/* ---- Sides, picture B (the top edge at 60.0) ---------------------------- */
/* Left: POWER, a pill 8.0 long, its middle 21.1 under the top edge; the
 * reset key under it, 5.7 long, its middle 31.6 under the top edge */
#define RGB20S_POWER_Z   38.9f
#define RGB20S_POWER_R    4.0f
#define RGB20S_RESET_Z   28.4f
#define RGB20S_RESET_R    1.8f
/* Right: the volume rocker, 17.2 long, its middle 23.7 under the top
 * edge */
#define RGB20S_VOL_Z     36.3f
#define RGB20S_VOL_R      4.3f
/* Each side key 2.9 wide across the side */
#define RGB20S_SIDE_W     2.9f
/* The shoulders: the R36S family's caps (tools/model_shoulders.py, from a
 * CAD model of an R36S), lying over the step from the grip to the thin
 * part, their top ends 41.3 under the top edge (S; B's 41.9) */
#define RGB20S_SHOULDER_Z 18.7f
/* Across the back, side by side, L1 and R1 outside (T): L1 14.6 wide about
 * -32.0, L2 14.8 about -13.7, R2 14.6 about 13.1, R1 14.6 about 31.3, so
 * 12 apart at the middle */
#define RGB20S_L1_X      31.6f
#define RGB20S_L1_R       7.3f
#define RGB20S_L2_X      13.4f
#define RGB20S_L2_R       7.35f

/* ---- Side, picture S ---------------------------------------------------- */
/* The thin part 14.1 deep; the grip 22.5 deep to the bottom edge (the
 * listings say 20.8); between them the back curving in over 13.5 mm from
 * 4.4 over the middle up, under the shoulders, as the R36S family's does */
#define RGB20S_THIN      14.1f
#define RGB20S_DEPTH     22.5f
#define RGB20S_LEDGE_Z    4.4f
/* How far a shoulder stands past the grip's back, at its crest */
#define RGB20S_KEY_OUT    4.3f

/* ---- GUESSED ------------------------------------------------------------ */
/* No picture showed these: how far under the step the shoulders' feet
 * start (1.1, the family's caps), where a side key is across its side (the
 * thin part's middle); the lit screen, the profile's 70.0 x 52.5 centred in
 * the glass; and the sticks' caps */
#define RGB20S_KEY_LOW    1.1f
#define RGB20S_SIDE_IN    7.0f
#define RGB20S_SCREEN_W  70.0f
#define RGB20S_SCREEN_H  52.5f
#define RGB20S_STICK_CAP  6.0f

#endif
