/* SPDX-License-Identifier: GPL-3.0-only */
/* The kernel's own frame buffer (/dev/fb0) on a handheld whose display is
 * DRM: what the panel shows while no program has the display.
 *
 * The launcher and a port or an app are never on the display together. The
 * one ends, which closes its DRM file, and the other opens its own some time
 * later: the start of a process, a port's minute of loading. When the last
 * file is closed the kernel puts its own frame buffer back on the panel
 * (drm_fb_helper_restore_fbdev_mode_unlocked, "so the user isn't greeted with
 * a black screen"), and SDL, as it lets go, puts back the picture it found
 * there at its start, which is that one too. Nothing has to be started for
 * it, nothing holds the display for it, and any program may take the display
 * from it at any time. So whatever is in it is what every such gap shows.
 *
 * The start draws the last home there before the graphics are up
 * (plat_first_begin, src/device/pixel2.c), and nothing took it out again:
 * each change between the launcher and a program showed the home of the last
 * start from off for a moment. Now it always holds the picture the gap is to
 * show:
 *
 *   - once the launcher's first own frame is up: black, never that home;
 *   - as the launcher ends: the frame it showed last, a port's or an app's
 *     loading screen;
 *   - as a port or an app ends: the shelf the launcher comes back on, which
 *     it saved as it started the program (port_back_screen, src/portload.c).
 *     launch.sh writes it there (fb_put), and the loading screen for a start
 *     again.
 *
 * Its measures are asked of sysfs, which needs none of the frame buffer's
 * locks. Written only where one row is as long as the picture's and the panel
 * shows it from its first row, 32 bits a pixel, so a file of the panel's rows
 * is the frame buffer's own bytes and launch.sh can copy it. Anything else is
 * left alone, and its gaps are black as they were before.
 *
 * Header only: src/device/pixel2.c is its one user, and
 * tools/kernelfb-check.c puts files in the place of both paths. */
#ifndef KERNELFB_H
#define KERNELFB_H

#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef KERNELFB_DEV
#define KERNELFB_DEV "/dev/fb0"
#define KERNELFB_SYS "/sys/class/graphics/fb0"
#endif

/* The numbers of one of its files in sysfs, "480,1280" or "1920" */
static int kernelfb_read(const char *name, int *a, int *b)
{
	char path[128];
	FILE *f;
	int n;

	snprintf(path, sizeof path, "%s/%s", KERNELFB_SYS, name);
	if (!(f = fopen(path, "r"))) return 0;
	n = fscanf(f, "%d,%d", a, b);
	fclose(f);
	return n;
}

/* A picture of w x h is the frame buffer's first bytes, and the panel shows
 * them */
static bool kernelfb_fits(int w, int h)
{
	int vw, vh, bits, stride, px, py, none;

	return w > 0 && h > 0 &&
	       kernelfb_read("virtual_size", &vw, &vh) == 2 && vw == w && vh >= h &&
	       kernelfb_read("bits_per_pixel", &bits, &none) == 1 && bits == 32 &&
	       kernelfb_read("stride", &stride, &none) == 1 && stride == w * 4 &&
	       kernelfb_read("pan", &px, &py) == 2 && px == 0 && py == 0;
}

/* `size` bytes from the frame buffer's first on, of `px` or, with none, 0 */
static bool kernelfb_write(const void *px, size_t size)
{
	static const char zero[32768];
	size_t at = 0;
	int fd = open(KERNELFB_DEV, O_WRONLY | O_CLOEXEC);

	if (fd < 0) return false;
	while (at < size) {
		size_t want = size - at;
		ssize_t n;

		if (!px && want > sizeof zero) want = sizeof zero;
		n = pwrite(fd, px ? (const char *)px + at : zero, want, (off_t)at);
		if (n <= 0) break;
		at += (size_t)n;
	}
	close(fd);
	return at == size;
}

/* `px`, w x h of XRGB8888 as the panel has its rows, into the frame buffer */
static bool kernelfb_put(const void *px, int w, int h)
{
	return kernelfb_fits(w, h) && kernelfb_write(px, (size_t)w * (size_t)h * 4);
}

/* All of it black, whatever its size: a TV's picture is not the panel's */
static bool kernelfb_black(void)
{
	int vw, vh, stride, none;

	return kernelfb_read("virtual_size", &vw, &vh) == 2 && vh > 0 &&
	       kernelfb_read("stride", &stride, &none) == 1 && stride > 0 &&
	       kernelfb_write(NULL, (size_t)stride * (size_t)vh);
}

#endif
