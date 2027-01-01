/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ZYPEROS_PADQ_H
#define ZYPEROS_PADQ_H

/* The kernel's queues of the handheld's own buttons, one a device file, as
 * the screens read them (src/device/pixel2.c, brick.c, rg35xxsp.c), and of
 * the pads and keyboards plugged in (src/device/outread.c).
 *
 * Every event carries the kernel's time, the same for each program that
 * reads the device: so what a game's MENU was let go at, as Diatom read it
 * (PAUSED up=, diatom/src/main.c), is found here in the launcher's own queue,
 * and only what came before it is thrown away as the menu opens. A second
 * MENU pressed while the menu was on its way is after it, and the menu's.
 *
 * Included whole by each device file, one of which is in a build, and by
 * each program that reads what is plugged in. */
#include <errno.h>
#include <linux/input.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define PADQ_MAX 11  /* the pad, the volume keys, POWER, and those plugged in (OUTPAD_MAX) */

/* The one event read off a queue that a flush leaves for the next poll */
static struct { bool there; int fd; struct input_event ev; } padq_kept[PADQ_MAX];
static bool padq_wall;   /* a device whose times are the wall clock's */

/* A device as it is opened: its times by CLOCK_MONOTONIC, asked while its
 * queue is empty, as the kernel empties one that is not */
static inline void padq_open(int fd)
{
	int clk = CLOCK_MONOTONIC;

	if (ioctl(fd, EVIOCSCLOCKID, &clk) == 0) return;
	fprintf(stderr, "input: no monotonic clock (%s)\n", strerror(errno));
	padq_wall = true;
}

static inline uint64_t padq_us(const struct input_event *ev)
{
	return (uint64_t)ev->time.tv_sec * 1000000u + (uint64_t)ev->time.tv_usec;
}

/* The next event of `fd`, the kept one first */
static inline bool padq_read(int fd, struct input_event *ev)
{
	int i;

	if (fd < 0) return false;
	for (i = 0; i < PADQ_MAX; i++)
		if (padq_kept[i].there && padq_kept[i].fd == fd) {
			*ev = padq_kept[i].ev;
			padq_kept[i].there = false;
			return true;
		}
	return read(fd, ev, sizeof *ev) == (ssize_t)sizeof *ev;
}

/* A device that is closed keeps nothing: its number is the next one's */
static inline void padq_gone(int fd)
{
	int i;

	for (i = 0; i < PADQ_MAX; i++)
		if (padq_kept[i].fd == fd) padq_kept[i].there = false;
}

/* Whether a poll would read something without waiting for the kernel */
static inline bool padq_waits(void)
{
	int i;

	for (i = 0; i < PADQ_MAX; i++)
		if (padq_kept[i].there) return true;
	return false;
}

/* `ev`, read off `fd`, left for the next poll. False when it came at `to` or
 * before, for 0, and where the times are not the ones `to` is of */
static inline bool padq_keep(int fd, const struct input_event *ev, uint64_t to)
{
	int i;

	if (!to || padq_wall || padq_us(ev) <= to) return false;
	for (i = 0; i < PADQ_MAX && padq_kept[i].there; i++) ;
	if (i == PADQ_MAX) return false;
	padq_kept[i].there = true;
	padq_kept[i].fd = fd;
	padq_kept[i].ev = *ev;
	return true;
}

/* What `fd` has up to `to` thrown away, `gone` told each let-go in it; all of
 * it for 0, and where the times are not the ones `to` is of */
static inline void padq_drop(int fd, uint64_t to, void (*gone)(int code))
{
	struct input_event ev;

	while (padq_read(fd, &ev)) {
		if (padq_keep(fd, &ev, to)) return;
		if (ev.type == EV_KEY && ev.value == 0) gone(ev.code);
	}
}

#endif
