/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_SPENT_H
#define ZYCAP_SPENT_H

/* What one step of a picture took, from the first reader to the last: the
 * mean and the most of it, for the one line zycap.c leaves in the log then
 * (source.h's source_spent). Two looks at the clock and an addition each time,
 * and nothing written before the end. */
#include <stdint.h>
#include <time.h>

typedef struct {
	uint32_t n;
	int64_t  all, most;       /* ns */
} spent;

static inline int64_t spent_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000ll + t.tv_nsec;
}

static inline void spent_add(spent *s, int64_t took)
{
	s->n++;
	s->all += took;
	if (took > s->most) s->most = took;
}

static inline void spent_since(spent *s, int64_t from) { spent_add(s, spent_now() - from); }

static inline double spent_ms(const spent *s) { return s->n ? (double)s->all / s->n / 1e6 : 0; }
static inline double spent_most(const spent *s) { return (double)s->most / 1e6; }

#endif
