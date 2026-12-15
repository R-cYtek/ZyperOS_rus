/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_USBDAC_LEVELS_H
#define ZYPEROS_USBDAC_LEVELS_H

/* A USB-C DAC's software volume, one window for every handheld whose system
 * puts it in front of the DAC: the RK817's handhelds (rk817_levels.h) and the
 * TrimUI Smart Pro S (smartpros_levels.h), each including this after its
 * VOL_MAX. No SDL here, and nothing of the launcher's. */

#include "../audioout.h"

#ifndef VOL_MAX
#error "a handheld's levels header sets VOL_MAX before it includes usbdac_levels.h"
#endif

/* A USB-C DAC's volume: a software one, "USB Playback Volume", which
 * plastron's ALSA config puts in front of the DAC (its pcm.usb), with
 * the DAC's own control set to full by the system when it appears. The DAC's
 * own comes and goes with it; this one is always here, so it is written with
 * every level, the codec's too, and plugging a DAC in needs nothing re-applied.
 *
 * 0-255 over -95.625 to 0 dB: 0.375 dB a step, the RK817's step, so on
 * the Pixel 2 the window is in the same units as the codec's. 0 is silence.
 *
 * The window is the EarPods' headphone window on the Pixel 2, a starting
 * guess: the ear sets it with a DAC playing, as it did the codec's. Diatom's
 * Pixel port writes the same control with the same numbers. Change one,
 * change the other, and asound.conf's min_dB with them. */
#define USB_CTL        "USB Playback Volume"
#define USB_RAW_MAX    255
#define USB_DB_MIN     (-9562)   /* hundredths of a dB, as alsa-lib rounds -95.625 */
#define USB_DB_STEP    37        /* and 0.375 */
#define USB_ATT_TOP    11
#define USB_ATT_BOTTOM 188

/* A USB-C DAC's software volume for position v */
static inline long px2_usb_raw(int v)
{
	return v == 0 ? 0
	     : USB_RAW_MAX - aout_level_to_raw(v, VOL_MAX, USB_ATT_TOP, USB_ATT_BOTTOM);
}

#endif
