/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDTHREAD_H
#define ZYPEROS_VIDTHREAD_H

/* Before src/mp4d/vid.c in a check that has the daemon's own picture thread
 * in it: what that thread asks of Linux, by a Mac's names. */
#include <pthread.h>
#include <time.h>
#include <sys/resource.h>
#include <unistd.h>

#ifdef __APPLE__                          /* the thread's own clock, by another name */
#include <sys/syscall.h>
#define pthread_condattr_setclock(a, c) ((void)(a), 0)
static int wait_mono(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t)
{
	struct timespec n, d;

	clock_gettime(CLOCK_MONOTONIC, &n);
	d.tv_sec = t->tv_sec - n.tv_sec;
	d.tv_nsec = t->tv_nsec - n.tv_nsec;
	if (d.tv_nsec < 0) d.tv_nsec += 1000000000L, d.tv_sec--;
	return d.tv_sec < 0 ? 0 : pthread_cond_timedwait_relative_np(c, m, &d);
}
#define pthread_cond_timedwait wait_mono
#define syscall(n) 0
#undef PRIO_PROCESS
#define PRIO_PROCESS 0
#define setpriority(a, b, c) ((void)0)
#endif

#endif
