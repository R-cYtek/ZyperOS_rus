/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_G350_LEVELS_H
#define ZYPEROS_G350_LEVELS_H

/* The BatleXP G350's volume and brightness, as numbers: which window of the
 * RK817's "Master Playback Volume" the twenty-one volume positions span on
 * its speaker and on the headphone jack, and the backlight's rungs. The
 * control, a USB-C DAC's and the arithmetic are the Pixel 2's
 * (src/device/rk817_levels.h): the same RK817 chip and driver.
 *
 * Unlike the R36S (whose speaker plays off the HP output through an external
 * amplifier), the G350 routes its mono speaker to the RK817's own Class-D
 * SPKO output ("Playback Mux" = SPK, proven on real hardware 2026-12-07) and
 * its 3.5 mm jack to HPOL/HPOR ("Playback Mux" = HP, switched by jackswitch
 * via gpio2 PC6 active-high). Speaker keeps Pixel 2's 0..97 window (top at
 * raw 255, 0 dB); headphones top out at attenuation 7 (raw 248, -2.6 dB,
 * raised from Pixel 2's 11 by ear on real G350 hardware).
 *
 * Kept as ATTENUATION from 255 (rk817_levels.h says why). No SDL here, and
 * nothing of the launcher's. Diatom's G350 port (diatom/port/g350.c) holds
 * the same four numbers: change one, change the other. */
#define SPK_ATT_TOP    0
#define SPK_ATT_BOTTOM 97
#define HP_ATT_TOP     7
#define HP_ATT_BOTTOM  188

#include "rk817_levels.h"

/* sysfs, 0-255, 0 dark: the Pixel 2's rungs (src/device/pixel2_levels.h says
 * how they were found), with the VOP's gamma table taking the two bottom ones,
 * 9 and 13, the rest of the way. Starting point for the G350's PWM1 backlight
 * until measured on hardware. */
static const unsigned char bright_ladder[] __attribute__((unused)) = {
	9, 13, 17, 23, 31, 42, 57, 77, 103, 140, 189, 255
};
#define BRIGHT_MAX ((int)(sizeof bright_ladder / sizeof bright_ladder[0]) - 1)

#endif
