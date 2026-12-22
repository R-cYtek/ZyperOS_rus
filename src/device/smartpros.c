/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S: the GKD Pixel 2's device file (src/device/pixel2.c),
 * whose display, GPU and input path it shares: DRM/KMS (Allwinner's
 * sunxi-drm in its 5.15 kernel), GBM, EGL and GLES (ARM's Mali driver for its
 * Mali-G57, from the card's closed files), every control on evdev. What is
 * its own, by the switches pixel2.c takes:
 *
 * - its folder on the card, .userdata/smartpros;
 * - its levels (src/device/smartpros_levels.h): the A523 codec's DAC Volume
 *   and its backlight, backlight0;
 * - its battery and charger, the AXP2202's power supplies (TrimUI's names,
 *   axp2202-battery and axp2202-usb, firmware 1.0.1);
 * - its jack, the codec's own detect (SW_HEADPHONE_INSERT on the codec's
 *   input node, TrimUI's tree: jack-det-level 0);
 * - its FN switch, gpio-keys' SW_TABLET_MODE on PL11 (plastron's
 *   board/smartpros dts), whose job MENU > System > FN Switch picks, Mute
 *   on a new card;
 * - its Wi-Fi, the AIC8800 on SDIO, a chip of its own whose driver Wi-Fi Off
 *   takes out, as the Brick's (plastron's board/smartpros init.d/wpa_supplicant);
 * - its USB cable's gadget, "brick": the board runs the Brick's
 *   init.d/usbgadget (plastron's smartpros_defconfig), which makes that one.
 *   With the Pixel 2's "px2", which nothing makes here, File Transfer and SSH
 *   over the cable bound nothing: the controller had no gadget driver at
 *   every plug (a Smart Pro S's log, 2026-12-15);
 * - its USB cable's link's owner, plastron's usbrole (RK_LINK_OWNER, its
 *   board's /etc/default/usbrole: the AXP2202's USB input, a device port for
 *   good, the gadget above), as on the Smart Pro, whose port is the same
 *   gadget controller on the same power chip. Nothing on this port says what
 *   is on it: no role switch (Allwinner's otg manager is not in this
 *   kernel), no PHY charger detection (the only extcon is the AXP2202's,
 *   whose one cable is a headphone mark), the AXP2202's BC1.2 off. So the
 *   Pixel 2's way, the role switch's read, made the cable File Transfer's way
 *   with nothing on it: MENU named only USB File Transfer, Wi-Fi File
 *   Transfer nowhere once the card had games (a Smart Pro S on 1.1.2-rc.3).
 *   And the launcher bound the gadget as File Transfer opened, before the
 *   cable's power with the cable out, and nothing followed the power after:
 *   the BSP's controller takes VBUS as always there (sunxi_udc_bsp_init
 *   forces it valid), so a computer plugged in after the open got nothing,
 *   one plugged in before worked. usbrole binds at each power-in, checks for
 *   a computer, and says which; the launcher asks it (src/linkowner.h);
 *
 * Its controls come from sppad (tools/sppad.c, the board
 * tools/sppad_smartpros.c), its HOME and volume keys from the LRADC's
 * sunxi-keyboard, POWER from the AXP2202's: the profile's table
 * (src/device/smartpros_input.h). Its 720x1280 panel is portrait, so
 * pixel2.c turns the picture onto it as on the Pixel 2. Not yet run on a
 * Smart Pro S. */
#define RK_ID            "smartpros"
#define RK_LEVELS_H      "smartpros_levels.h"
#define RK_JACK          1
#define RK_BATTERY       "/sys/class/power_supply/axp2202-battery"
#define RK_CHARGER       "/sys/class/power_supply/axp2202-usb"
#define RK_BACKLIGHT_DIR "/sys/class/backlight/backlight0"
#define RK_FN_SW         SW_TABLET_MODE
#define RK_WIFI_CHIP     1
#define RK_GADGET        "/sys/kernel/config/usb_gadget/brick"
#define RK_LINK_OWNER    "/run/usbrole"

#include "pixel2.c"
