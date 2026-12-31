/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RK817_LEVELS_H
#define ZYPEROS_RK817_LEVELS_H

/* The RK817's volume and the backlight's file, as the two handhelds on that
 * chip share them: the codec's control, a USB-C DAC's software volume, the
 * twenty-one positions and the arithmetic from a position to a raw value.
 * The windows the positions span and the backlight's rungs are each
 * handheld's own, set by its levels header before it includes this one:
 * src/device/pixel2_levels.h (the GKD Pixel 2) and src/device/r36s_levels.h
 * (the R36S). src/device/pixel2.c, the launcher's file for both, includes
 * the one its build names (RK_LEVELS_H).
 *
 * No SDL here, and nothing of the launcher's: portkeys links only this, the
 * arithmetic in src/audioout.c, and src/osdbar.c. */

#include "../audioout.h"

#if !defined(SPK_ATT_TOP) || !defined(SPK_ATT_BOTTOM) || !defined(HP_ATT_TOP) || !defined(HP_ATT_BOTTOM)
#error "a handheld's levels header sets its windows before it includes rk817_levels.h"
#endif

/* The RK817's "Master Playback Volume": 0-255 on both channels, NOT inverted -
 * 255 is 0 dB and 0 is -95 dB (mainline's rk817_codec.c, its TLV a straight
 * line from -95 dB to 0 dB, so a raw step is the same 0.37 dB anywhere on
 * it), read with amixer 2026-10-01. It has no switch, so 0 is the cut.
 * Speaker or headphones is "Playback Mux", which the system's jackswitch
 * daemon drives.
 *
 * The windows are kept as ATTENUATION from 255, so the shared
 * aout_level_to_raw - written for the Brick's inverted register, loud end
 * low - lays the positions out with the same rounding. Diatom's port uses the
 * same numbers and the same arithmetic: a level that crosses the socket has to
 * mean the same thing on both sides. Change one, change the other. */
#define GAIN_CTL      "Master Playback Volume"
#define GAIN_RAW_MAX  255
#define VOL_MAX       20     /* PLAT_VOL_MAX: 21 positions, 0..20 */

/* A USB-C DAC's software volume, the same on every handheld that has one
 * in front of its DAC */
#include "usbdac_levels.h"

/* sysfs, 0-255, 0 dark: the kernel's pwm-backlight on both */
#define BACKLIGHT       "/sys/class/backlight/backlight/brightness"
#define BACKLIGHT_POWER "/sys/class/backlight/backlight/bl_power"

/* The codec's raw gain for position v, by the window of the output in use. */
static inline long px2_gain_raw(int v, int headphones)
{
#ifdef RK817_SPEAKER_RAW
	if (!headphones) return RK817_SPEAKER_RAW(v);
#endif
	return v == 0 ? 0
	     : GAIN_RAW_MAX - aout_level_to_raw(v, VOL_MAX,
	                                        headphones ? HP_ATT_TOP : SPK_ATT_TOP,
	                                        headphones ? HP_ATT_BOTTOM : SPK_ATT_BOTTOM);
}

#endif
