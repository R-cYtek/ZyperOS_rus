CHECKS += check-g2d-pan
#| where the A133's kernel turns fb0 onto its panel with the G2D (the Smart Pro's 1280x720 framebuffer on its
#| 720x1280 panel), each pan turns the page it goes to, not the one before (the Smart Pro's kernel patch 0008),
#| so a program that draws only on a change, as PortMaster's menu does, is no longer one press behind: read
#| from the patches as `scripts/build-brick-kernel.sh` applies them, `fb_g2d_rot_apply()` and its apply
#| pointer take the page, the G2D's source is that page where it was the framebuffer's `var.yoffset` (which
#| `fb_pan_display()` sets only after the driver's pan), `sunxi_fb_pan_display()` passes its `var->yoffset`
#| and `display_fb_request()` its `y_offset`; and each A133 board whose defconfig turns the framebuffer, the
#| Smart Pro's among them, has those patches with none after them that touches the driver

check-g2d-pan:
	@sh tools/g2d-pan-check.sh
