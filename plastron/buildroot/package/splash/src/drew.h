/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * SPLASH_DREW (see splash.c's top): whether the panel showed something else
 * than this picture, a look a second, until that adds up to DREW_S; then the
 * file is made, empty, once. Time with the in-game menu over the port
 * (`pause`, a file there while it is), with no picture at all and asleep does
 * not count.
 *
 * splash.c includes it behind libdrm; ZyperOS's check-drew runs it with a
 * display of its own.
 */
#ifndef DREW_H
#define DREW_H
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

#define DREW_S 60.0
static struct {
	const char *file, *pause;
	double last, all;
} drew;

static void drew_open(double now)
{
	if ((drew.file = getenv("SPLASH_DREW")) && !*drew.file) drew.file = NULL;
	if ((drew.pause = getenv("SPLASH_OUT_PAUSE")) && !*drew.pause) drew.pause = NULL;
	drew.last = now;
	drew.all = 0;
}

static void drew_tick(double now, int drm, uint32_t crtc, uint32_t fb)
{
	double step = now - drew.last;
	drmModeCrtc *c;
	int other, fd;

	if (step < 1) return;
	drew.last = now;
	c = drmModeGetCrtc(drm, crtc);
	/* No buffer at all is nobody's picture */
	other = c && c->buffer_id && c->buffer_id != fb;
	drmModeFreeCrtc(c);
	/* A second at most: not the time the handheld slept */
	if (!other || (drew.pause && access(drew.pause, F_OK) == 0)) return;
	if ((drew.all += step < 2 ? step : 1) < DREW_S) return;
	fd = open(drew.file, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
	if (fd >= 0) close(fd);
	drew.file = NULL;
}
#endif
