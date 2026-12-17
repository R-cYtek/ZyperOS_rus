/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_MEASURES_H
#define ZYPEROS_RG35XXSP_MEASURES_H

/* The Anbernic RG35XX SP's measures, in millimetres, the clamshell open
 * flat: x right and z up from the middle of the open front (the hinge is
 * about there), a depth from the middle of the base's thickness, the front
 * negative. The one place its drawing (rg35xxsp_model.c), its art
 * (src/tourdevice.c, SLAB_RG35XXSP) and its 3D model
 * (tools/build-rg35xxsp-model.py) read them from. No SP has been measured
 * with calipers or a tape yet: every number here is an ESTIMATE from the
 * maker's published pictures, each says which, and a volunteer with
 * calipers replaces one and says so beside it.
 *
 * The maker's listing: 8.9 x 8.5 x 2.7 cm closed, 192 g, a 3.5 in 640x480
 * IPS panel. Picture V: Anbernic's six views of the silver SP, the lid open
 * flat (1500 x 1500, front, both sides, top, bottom and back to one scale):
 * the front 444 px across, so 4.99 px a mm by the listing's 89. Its base,
 * hinge to bottom edge, comes out 84.8 (the listing's 85), so 89 is the
 * width and 85 the depth closed. Each key's place is the middle of its cap's
 * outline, read along rows and columns. Picture P: the maker's product
 * sheet's line drawing of the front and back, which names each key and port:
 * VOL on the left side, POWER and RESET on the right, L1 outside L2 on the
 * left of the hinge edge, R1 outside R2 on the right, the headphone jack and
 * both card slots on the bottom edge, USB-C and mini HDMI on the hinge edge,
 * the two indicator lights on the right edge. Both pictures were read on
 * 2026-12-17 from the maker's own product page. */

/* ---- The body, picture V ------------------------------------------------- */
#define RG35XXSP_BODY_W    89.0f
/* Open flat: the lid's top edge to the base's bottom edge, 802 px */
#define RG35XXSP_BODY_H   160.4f
/* The lid's top corners and the base's bottom ones */
#define RG35XXSP_CORNER_TOP 3.0f
#define RG35XXSP_CORNER_BOT 3.5f
/* The hinge across the front between the lid's bottom edge (z 6.0) and the
 * base's face (z -6.0) */
#define RG35XXSP_HINGE_TOP   6.0f
#define RG35XXSP_HINGE_LOW  -6.0f
/* How far the lid stands open from the base, in degrees: 135, as a hand
 * holds it (the maker's photo of the back with the lid open), not a
 * measure. Its drawing and its 3D model turn the lid about the hinge by
 * 180 less this, toward the front */
#define RG35XXSP_LID_OPEN 135.0f

/* ---- The lid, picture V -------------------------------------------------- */
/* The glass, the black of it: 78.6 x 59.9 about (0, 44.0) */
#define RG35XXSP_GLASS_W   78.6f
#define RG35XXSP_GLASS_H   59.9f
#define RG35XXSP_GLASS_Z   44.0f
/* The lit picture, the profile's 70 x 52.5, centred in the glass as picture
 * P's lit area is. Picture P's own lit area is 0.80 of the body's width,
 * 71.2 x 53.4 at the listing's 89: not used until a unit's is measured */
#define RG35XXSP_SCREEN_W  70.0f
#define RG35XXSP_SCREEN_H  52.5f

/* ---- The base's face, picture V ----------------------------------------- */
/* MENU, a small round key in the middle under the hinge, 5.6 across with
 * its groove, in a light ring 8.6 across */
#define RG35XXSP_MENU_Z   -16.0f
#define RG35XXSP_MENU_R     2.8f
/* The d-pad on the left, 22.6 across, its arms 8.2 wide */
#define RG35XXSP_DPAD_X   -20.7f
#define RG35XXSP_DPAD_Z   -33.6f
#define RG35XXSP_DPAD_R    11.3f
#define RG35XXSP_DPAD_ARM   4.1f
/* A B X Y on the right about (21.2, -33.6), each 8.1 from that middle (A
 * right, B bottom, X top, Y left), 8.8 across */
#define RG35XXSP_ABXY_X    21.2f
#define RG35XXSP_ABXY_Z   -33.6f
#define RG35XXSP_ABXY_D     8.1f
#define RG35XXSP_FACE_R     4.4f
/* The round shallow wells the d-pad and A B X Y sit in, 36.6 across (picture
 * P's circles, 103 of its 250 px across the body) */
#define RG35XXSP_WELL_R    18.3f
/* The speaker's holes between the wells under them: four rows of four, 4.0
 * apart, about (0, -52.9) */
#define RG35XXSP_GRILLE_Z -52.9f
#define RG35XXSP_GRILLE_D   4.0f
#define RG35XXSP_HOLE       0.8f
/* SELECT and START at the bottom, round, 7.8 either side of the middle,
 * each in a ring 1.0 wider than its cap; their words over them */
#define RG35XXSP_SELSTART_X  7.8f
#define RG35XXSP_SELSTART_Z -71.3f
#define RG35XXSP_SELSTART_R  3.1f
#define RG35XXSP_KEY_RING    1.0f
/* The two indicator lights at the face's right edge, 2.4 long */
#define RG35XXSP_LIGHT_X    42.8f
#define RG35XXSP_LIGHT_Z1  -17.4f
#define RG35XXSP_LIGHT_Z2  -22.4f
#define RG35XXSP_LIGHT_L     2.4f

/* ---- Sides, picture V's side views and picture P ------------------------- */
/* Left: the volume key, 22.9 long about z -26.5, + at the top: each half
 * 11.4 long (r its half length) */
#define RG35XXSP_VOL_Z    -26.5f
#define RG35XXSP_VOL_R      5.7f
/* Right: POWER, a pill 11.4 long about z -34.6, and RESET under it, round,
 * about z -48.2 */
#define RG35XXSP_POWER_Z  -34.6f
#define RG35XXSP_POWER_R    5.7f
#define RG35XXSP_RESET_Z  -48.2f
#define RG35XXSP_RESET_R    2.2f
/* A side key's cap, how wide across the side */
#define RG35XXSP_SIDE_W     5.0f
/* The base 17.8 deep (89 px), the lid 8.4 (42 px): together 26.2, the
 * listing's 27 closed */
#define RG35XXSP_BASE_DEPTH 17.8f
#define RG35XXSP_LID_DEPTH   8.4f

/* ---- The hinge edge, picture V's top view and back view ------------------ */
/* L1 and L2 on the left, R2 and R1 on the right, each 7.8 wide, standing up
 * to z 7.6 at the back of the base's top, behind the lid */
#define RG35XXSP_L1_X      39.6f
#define RG35XXSP_L2_X      27.5f
#define RG35XXSP_SHOULDER_R 3.9f
#define RG35XXSP_SHOULDER_Z 7.6f
/* The base's top behind the hinge, and how far down its back the shoulders'
 * caps reach (9.8 tall in the back view) */
#define RG35XXSP_LEDGE_Z    4.0f
#define RG35XXSP_KEY_LOW   -2.0f

/* ---- GUESSED ------------------------------------------------------------- */
/* No picture showed these: where a side key is across its side (the base's
 * middle; the side views put the volume key 9.4 from the front and POWER
 * 7.1) */
#define RG35XXSP_SIDE_IN    8.9f

#endif
