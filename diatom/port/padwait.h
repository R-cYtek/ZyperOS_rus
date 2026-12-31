/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame loop's sleep on the pad's own files, for the ports that read them
 * from the kernel (port/pixel2.c, port/brick.c). */
#ifndef DIATOM_PADWAIT_H
#define DIATOM_PADWAIT_H

#include <math.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/select.h>
#include <time.h>

#include "port_clock.h"

/* A wait of `us` (diatom_port_input_wait), ended early once one of the `n`
 * descriptors has something to read: true then. One that only says it is
 * gone (a pad pulled out) ends nothing: the poll after this lets it go, and
 * until then the wait is the plain sleep. */
static inline bool diatom_wait_fds(struct pollfd *p, int n, double us)
{
	struct timespec ts = { 0, 0 };
	fd_set in;
	int i, top = -1;

	if (us > 0) {
		ts.tv_sec  = (time_t)(us / 1000000.0);
		ts.tv_nsec = (long)(fmod(us, 1000000.0) * 1000.0);
	}
	if (n <= 0) {
		diatom_nanosleep_us(us);
		return false;
	}
	FD_ZERO(&in);
	for (i = 0; i < n; i++) {
		FD_SET(p[i].fd, &in);
		if (p[i].fd > top) top = p[i].fd;
	}
	/* To the microsecond, where poll's own wait is of whole milliseconds */
	if (pselect(top + 1, &in, NULL, NULL, &ts, NULL) <= 0 || poll(p, (nfds_t)n, 0) <= 0) return false;
	for (i = 0; i < n; i++)
		if (p[i].revents & POLLIN) return true;
	diatom_nanosleep_us(us);
	return false;
}

#endif /* DIATOM_PADWAIT_H */
