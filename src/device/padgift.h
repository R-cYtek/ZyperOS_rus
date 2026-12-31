/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PADGIFT_H
#define ZYPEROS_PADGIFT_H

/* The files of the handheld's buttons that portkeys hands to the in-game menu
 * over a port (PORTPAD_GIFT, src/portpad.h).
 *
 * The kernel keeps a queue for each open file of an input device, not for each
 * process, and a file goes on through a fork and an exec with what it has
 * queued. portkeys reads the buttons while the port runs and stops at the
 * let-go of the MENU that opens the menu; this launcher goes on from there. A
 * file it opens itself has nothing from before, and it is a few hundred
 * milliseconds on its way: a second MENU pressed meanwhile was lost.
 *
 * Included whole by each device file, one of which is in a build. */
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "portpad.h"

static struct { int node, fd; } padgift[PORTPAD_GIFT_MAX];
static int padgift_n, padgift_motor = -1;
static bool padgift_rest;   /* the look at the devices that were not given */

/* First of all in the menu, before anything it starts could have them too */
uint64_t plat_input_given(void)
{
	const char *s = getenv(PORTPAD_GIFT);
	unsigned long long up = 0;
	int used = 0, node, fd;

	padgift_n = 0;
	padgift_rest = false;
	if (!s || sscanf(s, "up=%llu motor=%d%n", &up, &padgift_motor, &used) != 2) return 0;
	for (s += used; padgift_n < PORTPAD_GIFT_MAX && sscanf(s, " %d:%d%n", &node, &fd, &used) == 2; s += used) {
		if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) continue;
		padgift[padgift_n].node = node;
		padgift[padgift_n++].fd = fd;
	}
	unsetenv(PORTPAD_GIFT);
	return up;
}

/* The file of /dev/input/event<node> for the look for the handheld's buttons:
 * portkeys's, once, and with none of its at all, opened. The nodes it did not
 * give are not the buttons', and are not opened for a look: each close waits
 * out an RCU grace period in the kernel */
__attribute__((unused)) static int padgift_open(const char *path, int node)
{
	int i, fd;

	for (i = 0; i < padgift_n; i++)
		if (padgift[i].node == node) {
			fd = padgift[i].fd;
			padgift[i].fd = -1;
			return fd;
		}
	return padgift_n && !padgift_rest ? -1 : open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
}

/* Portkeys's files have all been looked at: a button still `missing` is looked
 * for as at any other start, at the devices that it did not give */
__attribute__((unused)) static bool padgift_again(bool missing)
{
	padgift_rest = true;
	return padgift_n > 0 && missing;
}

#endif
