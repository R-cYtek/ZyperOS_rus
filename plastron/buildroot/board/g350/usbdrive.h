/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The BatleXP G350's facts for plastron's usbdrive (package/usbdrive/src/
 * device.h includes this file when ZYDEV_ID = g350).
 *
 * Its games partition is mmcblk0p3 (datapart), its gadget is px2 (shared
 * S40usbgadget), its 640x480 panel is landscape (not turned), its single
 * USB-C port reports cable power via dc-charger/online (gpio0 PB3, proven on
 * real hardware 2026-12-07 while rk817-charger/online stays 0), and its
 * joypad sends BTN_EAST for A, BTN_SOUTH for B and BTN_MODE for M
 * (ZyperOS's src/device/g350_input.h).
 */
#define DEV_PART       "/dev/mmcblk0p3"
#define DEV_PART_STAT  "/sys/class/block/mmcblk0p3/stat"
#define DEV_GADGET     "/sys/kernel/config/usb_gadget/px2"
#define DEV_VBUS_IN    "/sys/class/power_supply/dc-charger/online"
#define DEV_INQUIRY    "ZyperOS BatleXP G350 card"
#define DEV_TURNED     false
#define DEV_KEY_A      BTN_EAST
#define DEV_KEY_B      BTN_SOUTH
#define DEV_KEY_FN     BTN_MODE
