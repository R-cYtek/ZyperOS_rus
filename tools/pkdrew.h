/* SPDX-License-Identifier: GPL-3.0-only */
/* A graphics open is not proof of a picture: even a probe, or a different
 * program, might open the device. But with no open at all during the run
 * the port could not have used it, even for less than a poll interval. */
#ifndef ZYPEROS_PKDREW_H
#define ZYPEROS_PKDREW_H

#include <stdbool.h>

typedef struct {
	int fd, record;
} pk_drew;

/* Arm before releasing the pad to launch.sh. Its run record and the
 * graphics devices share one ordered queue. */
bool pk_drew_watch(pk_drew *d, const char *ran, const char *dri, const char *fb);
/* At shutdown, consume the queue and close it. True only for a complete
 * final attempt with no graphics open. An unavailable watch says nothing. */
bool pk_drew_empty(pk_drew *d);

#endif
