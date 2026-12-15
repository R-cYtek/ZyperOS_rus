/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S's hardware as portkeys drives it (tools/pkdev.h): the
 * GKD Pixel 2's (tools/pkdev_pixel2.c), as the launcher's src/device/
 * smartpros.c is pixel2.c with this board's parts said first:
 *
 * - its levels, src/device/smartpros_levels.h's: the A523 codec's "DAC
 *   Volume" in the window of the output in use, and backlight0;
 * - its jack, the codec's own detect (as its RK_JACK 1);
 * - its battery and charger, the AXP2202's power supplies (axp2202-battery,
 *   axp2202-usb), as its RK_BATTERY and RK_CHARGER;
 * - its FN switch, which cuts a port's sound with its job Mute.
 *
 * Its display is DRM's, as the Pixel 2's: the overlay goes on the CRTC's
 * cursor window, or on an overlay plane where it has none
 * (tools/portkeys.c). */
#define PKDEV_LEVELS_H   "device/smartpros_levels.h"
#define PKDEV_JACK       1
#define PKDEV_BATTERY    "/sys/class/power_supply/axp2202-battery"
#define PKDEV_CHARGER    "/sys/class/power_supply/axp2202-usb"
/* Its FN switch, gpio-keys' SW_TABLET_MODE, as the launcher's RK_FN_SW: a
 * port's sound cut while it is on with its job Mute */
#define PKDEV_FN_SW      SW_TABLET_MODE

#include "pkdev_pixel2.c"
