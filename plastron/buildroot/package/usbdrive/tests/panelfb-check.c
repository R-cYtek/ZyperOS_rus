/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbdrive's Flash Drive page on a framebuffer (src/panel_fb.c, the TrimUI
 * Brick's and the Smart Pro's), on two stand-in fb0s, with its open, ioctl,
 * mmap, munmap and close those of the stand-in (this file includes
 * panel_fb.c with those names taken), and the kernel's <linux/fb.h> the
 * stand-in's (tests/fb0, built with -Itests/fb0):
 *
 *   - one whose panel shows the page itself, as the Brick's display scans
 *     fb0: the page opened, a tile's slot written again (a number that
 *     changed, its mark), the brightness bar put over the page, and B's
 *     question put up whole are each on the panel as they are written, and
 *     nothing pans but the open's own pan to the page;
 *   - one whose panel shows only a copy of the page made at each pan, as
 *     the Smart Pro's fb0, which Allwinner's driver turns onto its portrait
 *     panel with the G2D and says so in fb0's rotate (0x300 for degree0 3):
 *     the same writes each on the panel as they are written, one pan each.
 *
 * The case it is for (2026-12-15): on a Smart Pro, both tiles read "0 MB/s"
 * and "0 B" through a 1.4 GB copy from a computer. panel_fb.c panned only
 * when it opened the page, so the panel kept the page as it was then.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

#include <linux/fb.h>

static int fake_open(const char *path, int flags, ...);
static int fake_ioctl(int fd, unsigned long request, ...);
static void *fake_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
static int fake_munmap(void *addr, size_t len);
static int fake_close(int fd);

#define open fake_open
#define ioctl fake_ioctl
#define mmap fake_mmap
#define munmap fake_munmap
#define close fake_close
#include "../src/panel_fb.c"
#undef open
#undef ioctl
#undef mmap
#undef munmap
#undef close

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); fails++; } \
} while (0)

/* The stand-in fb0: 128 x 96, three pages, rows padded past the width, as
 * a driver's line_length may be */
#define FD     77
#define XRES   128
#define YRES   96
#define PAGES  3
#define LINE   (XRES * 4 + 64)
#define PAGE   ((size_t)LINE * YRES)

static struct {
	uint8_t mem[PAGE * PAGES];   /* fb0's memory, all its pages */
	uint8_t copy[PAGE];          /* a turned one's panel: the page at the last pan */
	uint32_t rotate;             /* 0, or the G2D's turn */
	uint32_t yoffset;            /* the page on the screen */
	unsigned pans;
	int open;
} fb;

static int fake_open(const char *path, int flags, ...)
{
	(void)flags;
	if (strcmp(path, "/dev/fb0")) { errno = ENOENT; return -1; }
	fb.open++;
	return FD;
}

static int fake_close(int fd)
{
	if (fd != FD) { errno = EBADF; return -1; }
	fb.open--;
	return 0;
}

static int fake_ioctl(int fd, unsigned long request, ...)
{
	va_list ap;
	void *arg;

	va_start(ap, request);
	arg = va_arg(ap, void *);
	va_end(ap);
	if (fd != FD) { errno = EBADF; return -1; }
	if (request == FBIOGET_FSCREENINFO) {
		struct fb_fix_screeninfo *f = arg;

		memset(f, 0, sizeof *f);
		f->smem_len = (uint32_t)sizeof fb.mem;
		f->line_length = LINE;
		return 0;
	}
	if (request == FBIOGET_VSCREENINFO) {
		struct fb_var_screeninfo *v = arg;

		memset(v, 0, sizeof *v);
		v->xres = v->xres_virtual = XRES;
		v->yres = YRES;
		v->yres_virtual = YRES * PAGES;
		v->yoffset = fb.yoffset;
		v->bits_per_pixel = 32;
		v->red = (struct fb_bitfield){ 16, 8, 0 };
		v->green = (struct fb_bitfield){ 8, 8, 0 };
		v->blue = (struct fb_bitfield){ 0, 8, 0 };
		v->transp = (struct fb_bitfield){ 24, 8, 0 };
		v->rotate = fb.rotate;
		return 0;
	}
	if (request == FBIOPAN_DISPLAY) {
		const struct fb_var_screeninfo *v = arg;

		if (v->xoffset || v->yoffset % YRES || v->yoffset / YRES >= PAGES) { errno = EINVAL; return -1; }
		fb.yoffset = v->yoffset;
		fb.pans++;
		/* The driver's turned copy of the page panned to: the G2D's,
		 * which only this call makes (sunxi_fb_pan_display) */
		if (fb.rotate) memcpy(fb.copy, fb.mem + (size_t)fb.yoffset * LINE, PAGE);
		return 0;
	}
	errno = EINVAL;
	return -1;
}

static void *fake_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off)
{
	(void)addr, (void)prot, (void)flags;
	if (fd != FD || off || len > sizeof fb.mem) { errno = EINVAL; return MAP_FAILED; }
	return fb.mem;
}

static int fake_munmap(void *addr, size_t len)
{
	(void)len;
	return addr == fb.mem ? 0 : -1;
}

/* What the panel shows: a turned one's copy, else the page on the screen */
static const uint8_t *panel(void)
{
	return fb.rotate ? fb.copy : fb.mem + (size_t)fb.yoffset * LINE;
}

/* The top page, which panel_fb.c draws into */
static const uint8_t *top(void)
{
	return fb.mem + PAGE * (PAGES - 1);
}

/* fb0's pixel at (x, y) of the top page */
static uint32_t top_px(int x, int y)
{
	return *(const uint32_t *)(top() + (size_t)y * LINE + (size_t)x * 4);
}

/* The page usbdrive holds, landscape, half fb0's size each way (scaled by
 * two on it) */
#define PW (XRES / 2)
#define PH (YRES / 2)
static uint32_t page[PW * PH];

static void fill(uint32_t *p, int w, int x0, int y0, int x1, int y1, uint32_t rgb)
{
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++) p[y * w + x] = rgb;
}

/* The writes usbdrive makes while the card is the computer's, on stand-in
 * fb0 turned by `rotate` (0 for none) */
static void run(uint32_t rotate)
{
	const unsigned each = rotate ? 1 : 0;
	static uint32_t bar[8 * 4];
	unsigned pans;

	memset(&fb, 0, sizeof fb);
	fb.rotate = rotate;
	fill(page, PW, 0, 0, PW, PH, 0x111310);           /* the ground */
	fill(page, PW, 4, 8, 28, 40, 0x2a2c2e);           /* a tile */

	CHECK(panel_open(page, PW, PH) && fb.yoffset == YRES * (PAGES - 1),
	      "the page opened, and the screen panned to fb0's top page");
	CHECK(!memcmp(panel(), top(), PAGE) && top_px(32, 48) == (0xff000000u | 0x2a2c2e),
	      "the page on the panel, opaque, in fb0's channel order");
	pans = fb.pans;

	/* A tile's number changed: its slot written again, as live_way does */
	fill(page, PW, 8, 16, 24, 24, 0xd4ff3a);
	panel_update(page, 8, 16, 16, 8);
	CHECK(top_px(32, 40) == (0xff000000u | 0xd4ff3a), "a slot written again: on the page");
	CHECK(!memcmp(panel(), top(), PAGE), "a slot written again: on the panel");
	CHECK(fb.pans == pans + each, rotate ? "one pan for it" : "no pan for it");
	pans = fb.pans;

	/* The brightness bar over the page, as bright_set puts it */
	fill(bar, 8, 0, 0, 8, 4, 0xffffff);
	panel_blit(bar, 8, 4, 40, 40);
	CHECK(top_px(88, 84) == 0xffffffffu && !memcmp(panel(), top(), PAGE), "the brightness bar: on the panel");
	CHECK(fb.pans == pans + each, rotate ? "one pan for it" : "no pan for it");
	pans = fb.pans;

	/* B's question up whole, as the main loop puts it */
	fill(page, PW, 0, 0, PW, PH, 0x303236);
	panel_update(page, 0, 0, PW, PH);
	CHECK(top_px(32, 40) == (0xff000000u | 0x303236) && !memcmp(panel(), top(), PAGE),
	      "B's question up whole: on the panel");
	CHECK(fb.pans == pans + each, rotate ? "one pan for it" : "no pan for it");

	panel_close();
	CHECK(fb.open == 0, "fb0 closed");
}

int main(void)
{
	printf("check-usbdrive: the Flash Drive page on a framebuffer (src/panel_fb.c):\n");
	printf("  a framebuffer whose panel shows the page itself (the Brick's):\n");
	run(0);
	printf("  a framebuffer whose panel shows a copy made at each pan (the Smart Pro's, rotate 0x300):\n");
	run(0x300);
	if (fails) { printf("panelfb-check: %d failed\n", fails); return 1; }
	printf("panelfb-check: all passed\n");
	return 0;
}
