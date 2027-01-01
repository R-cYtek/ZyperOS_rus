/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's build and card (src/device/build.h): Allwinner's H700, four
 * Cortex-A53s on the aarch64 devices' A53 baseline, its own platform layer
 * (src/device/rg35xxsp.c: the Pixel 2's display and input path with the SP's
 * own controls, codec, backlight, charger and built-in Wi-Fi) and Diatom
 * port (diatom/port/rg35xxsp.c), and the
 * R36S's card: MBR, RG35XXSP at 1, root A at 2, games at 3, root B at 4
 * (plastron's board/rg35xxsp/genimage.cfg and
 * board/zyperos/post-image-slots.sh).
 *
 * Its helpers: Home (MENU+START, tools/zyhome.c, which knows its FN), System
 * Update, as the R36S's, PortMaster's ports with their keys, on its own
 * controller, codec and split DRM display, and NES Player 2's server (p2d),
 * on its own radio's hotspot and the USB cable, and the tools for apps and
 * the store. Not yet your PICO-8's Shader and Border: when it is tried on
 * one.
 * And Share Screen's senders with the capture they show, which also records
 * the whole screen: its display is a DRM card of its own beside the GPU's,
 * which src/zycap/ reads as it is, and their sign is on the cursor window that
 * plastron's kernel patch 0165 gives it. Not tried on a unit yet. */
#include "build.h"

const dev_build device_build_rg35xxsp = {
	.id = "rg35xxsp",
	.arch = "aarch64",
	.mcpu = "cortex-a53",
	.cpu = "cortex-a53",
	.backend = "rg35xxsp",
	.diatom_port = "rg35xxsp",
	.table = "mbr",
	.part_boot = 1,
	.part_root_a = 2,
	.part_root_b = 4,
	.part_games = 3,
	.helpers = DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_TESTS | DEV_HELPER_P2D |
	           DEV_HELPER_PORTS | DEV_HELPER_ZYCAP | DEV_HELPER_ZYSTREAM | DEV_SHARE_TV | DEV_HELPER_APPS |
	           DEV_HELPER_STORE,
	/* Its 640x480 panel as it scans: the Shader list's pictures for it, not
	 * the Pixel 2's */
	.shaderdemo = "640x480",
};
