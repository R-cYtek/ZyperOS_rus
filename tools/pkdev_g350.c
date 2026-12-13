/* SPDX-License-Identifier: GPL-3.0-only */
/* The BatleXP G350's hardware as portkeys drives it (tools/pkdev.h): the
 * GKD Pixel 2's (tools/pkdev_pixel2.c), whose RK817, backlight, rumble motor
 * and gauge it shares, as the launcher drives it (src/device/g350.c):
 *
 * - its levels, src/device/g350_levels.h's (SPK 0..97, HP 7..188 tuned by
 *   ear on hardware, and backlight rungs);
 * - headphone jack read on (PKDEV_JACK 1), matching RK_JACK 1 in
 *   src/device/g350.c and diatom/port/g350.c;
 * - charging read from either rk817-charger or dc-charger (gpio0 PB3). */
#define PKDEV_LEVELS_H   "device/g350_levels.h"
#define PKDEV_JACK       1
#define PKDEV_DC_ONLINE  "/sys/class/power_supply/dc-charger/online"

#include "pkdev_pixel2.c"
