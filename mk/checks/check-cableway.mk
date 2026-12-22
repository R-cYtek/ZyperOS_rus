CHECKS += check-cableway
#@ handhelds
#| USB File Transfer on the TrimUI Brick and the Smart Pro with a computer on the cable: the way
#| (`plat_cable_way`, a hook whose default is the link) is a computer the plug's probe found
#| (`plat_usb_peer`) for File Transfer from MENU and Computer Connected (xfer_screen's way -1),
#| MENU's row and the empty home's USB tile, while the screen's address and its link lost still
#| follow `plat_cable_link` (the cable's address, not "Cable unplugged", while the link comes),
#| the Pixel 2, the R36S and the G350 keep theirs, and `plat_cable_sense` says the link's steps; and usb0
#| brought up on the launcher's link (brick.c's `after_bind` and
#| `plat_usb_link(1)`, never the probe's bind) with the unit's own address (`plat_cable_id`),
#| netmask and udhcpd file, usbgadget's from the boot helper (`tools/cableid.c`, run on a test
#| serial) with usb0's MACs set before any bind, and
#| taken down with the cable's udhcpd stopped when it is let go: `src/device/brick_cablenet.c`
#| run on fake usb0 files, a fake ifconfig and udhcpd (only what is missing done, the hotspot's
#| udhcpd left alone); and on `src/device/pixel2.c`'s handhelds, one with Wi-Fi of its own
#| (`RK_WIFI_CHIP`, the Smart Pro S) has a computer on the cable for its way, since the role switch's
#| read makes the cable the way with nothing on it (MENU's row USB File Transfer for good), and on a
#| port that is a device first names its link's owner (`RK_LINK_OWNER`); that way and the owner's
#| part run on a fake owner's folder: a computer its probe found, never power alone, a charger or
#| nothing, the link usb0's carrier with the power in, Developer Mode told to it, and its link's
#| network at a new computer's plug the owner bound

check-cableway: build-native/rg35xxsp-cable-check
	@sh tools/cableway-check.sh
	@./build-native/rg35xxsp-cable-check | tail -1
