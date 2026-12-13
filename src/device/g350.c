/* SPDX-License-Identifier: GPL-3.0-only */
/* The BatleXP G350: the GKD Pixel 2's device file (src/device/pixel2.c),
 * whose RK3326, RK817, Panfrost, PWM0 rumble motor and DRM handover it shares,
 * with what tells the two apart (docs/devices/g350.md):
 *
 * - its folder on the card, .userdata/g350;
 * - its keys and two sticks, its profile's table (src/device/g350_input.h):
 *   A on BTN_EAST, B on BTN_SOUTH, M (MENU) on BTN_MODE (gpio3 PC5), L2 and
 *   R2 plain keys, left stick as d-pad, right stick its own four, L3 and R3;
 * - headphone jack detection on (RK_JACK 1): gpio2 PC6 active-high (as in
 *   ROCKNIX's r3xs.dtsi; proven on hardware 2026-12-07 that gpio2-22 has
 *   pull-down and reads low unplugged), with mono speaker on RK817 SPKO (SPK)
 *   and 3.5 mm jack on HPOL/HPOR (HP);
 * - charging read from dc-charger (gpio0 PB3, RK_DC_ONLINE): proven on
 *   hardware 2026-12-07 that the single USB-C port feeds an external charger
 *   IC (dc-charger/online=1 while rk817-charger/online=0 and in=0 V);
 * - its levels (RK_LEVELS_H, src/device/g350_levels.h): SPK 0..97, HP 7..188
 *   (HP_ATT_TOP tuned by ear on hardware) and backlight ladder;
 * - single top USB-C port held in device mode (ROLE=device, u2phy_otg
 *   disabled because ID is grounded on the PCB) with peer detection from the
 *   gadget controller state (plat_usb_port -> usbport_udc_peer), because
 *   u2phy_otg is disabled and rk817-charger reads 0 V.
 *
 * Its panel scans 640x480 landscape, so pixel2.c's panel_turn (derived from
 * mode.h > mode.w) is automatically 0 here. */
#define RK_ID            "g350"
#define RK_DC_ONLINE     "/sys/class/power_supply/dc-charger/online"
#define RK_LEVELS_H      "g350_levels.h"
#define RK_JACK          1

#include "pixel2.c"

/* ---- the USB-C port (src/usbport.h) --------------------------------------
 *
 * Device mode by default (board/g350's etc/default/usbrole, ROLE=device): the
 * G350 has one USB-C port shared for charging and data, its PHY's ID pin is
 * grounded on the PCB (proven 2026-12-07, so u2phy_otg stays disabled), and
 * its RK817 reads 0 V on USB_IN while charging through dc-charger. So a
 * computer on the cable is told from the gadget controller's state alone
 * (usbport_udc_peer, src/udcpeer.h), and File Transfer hints at a USB-A to
 * USB-C cable. */
#include "usbport.h"

const usb_port *plat_usb_port(void)
{
	static const usb_port port = { false, usbport_udc_peer, S_XFER_CABLE_A_TO_C };

	return &port;
}
