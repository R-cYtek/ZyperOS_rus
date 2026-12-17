/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * A stand-in for the kernel's <linux/fb.h>, for tests/panelfb-check.c on a
 * computer that has none (a Mac): the requests and fields src/panel_fb.c
 * uses, with the kernel's numbers and names (include/uapi/linux/fb.h), and
 * the fields before them in the same order. The check's own framebuffer
 * answers them; no kernel is asked.
 */
#ifndef USBDRIVE_TESTS_FB_H
#define USBDRIVE_TESTS_FB_H

#include <stdint.h>

#define FBIOGET_VSCREENINFO 0x4600
#define FBIOGET_FSCREENINFO 0x4602
#define FBIOPAN_DISPLAY     0x4606

#define FB_ACTIVATE_VBL     16

struct fb_bitfield {
	uint32_t offset, length, msb_right;
};

struct fb_var_screeninfo {
	uint32_t xres, yres, xres_virtual, yres_virtual, xoffset, yoffset;
	uint32_t bits_per_pixel, grayscale;
	struct fb_bitfield red, green, blue, transp;
	uint32_t nonstd, activate, height, width, accel_flags;
	uint32_t pixclock, left_margin, right_margin, upper_margin, lower_margin;
	uint32_t hsync_len, vsync_len, sync, vmode, rotate, colorspace, reserved[4];
};

struct fb_fix_screeninfo {
	char id[16];
	unsigned long smem_start;
	uint32_t smem_len, type, type_aux, visual;
	uint16_t xpanstep, ypanstep, ywrapstep;
	uint32_t line_length;
	unsigned long mmio_start;
	uint32_t mmio_len, accel;
	uint16_t capabilities, reserved[2];
};

#endif
