/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_BUSY_H
#define ZYCAP_BUSY_H

/* How many cores were busy while something was recorded or shared, all
 * programs together: the game, the encoder and the capture itself. From the
 * kernel's own count (/proc/stat), read once a second; the mean, and the
 * second with the most. For the one line zycap.c leaves in the log. */
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#define BUSY_STAT  "/proc/stat"
#define BUSY_EVERY 1000000000ll

typedef struct {
	int64_t  from, at;        /* counted since, and last looked at (ns) */
	uint64_t first, last;     /* the kernel's count then */
	double   most;
	bool     on;
} busy;

/* The time all cores together were not idle, in the kernel's ticks: its first
 * line without idle and iowait, the fourth and the fifth */
static inline bool busy_ticks(const char *stat, uint64_t *ticks)
{
	unsigned long long n[8];

	if (sscanf(stat, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", n, n + 1, n + 2, n + 3, n + 4, n + 5, n + 6, n + 7) != 8) return false;
	*ticks = n[0] + n[1] + n[2] + n[5] + n[6] + n[7];
	return true;
}

static inline bool busy_read(uint64_t *ticks)
{
	char s[256];
	const int fd = open(BUSY_STAT, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0) return false;
	n = read(fd, s, sizeof s - 1);
	close(fd);
	if (n <= 0) return false;
	s[n] = 0;
	return busy_ticks(s, ticks);
}

static inline void busy_from(busy *b, int64_t now, uint64_t ticks)
{
	*b = (busy){ .from = now, .at = now, .first = ticks, .last = ticks, .on = true };
}

/* Cores: ticks a second, hz of them one core's */
static inline double busy_cores(uint64_t ticks, int64_t ns, long hz)
{
	return ns > 0 && hz > 0 ? (double)ticks / (double)hz / ((double)ns / 1e9) : 0;
}

static inline void busy_add(busy *b, int64_t now, uint64_t ticks, long hz)
{
	const double c = busy_cores(ticks - b->last, now - b->at, hz);

	if (c > b->most) b->most = c;
	b->at = now;
	b->last = ticks;
}

static inline void busy_start(busy *b, int64_t now)
{
	uint64_t t;

	*b = (busy){ 0 };
	if (busy_read(&t)) busy_from(b, now, t);
}

static inline void busy_look(busy *b, int64_t now)
{
	uint64_t t;

	if (b->on && now - b->at >= BUSY_EVERY && busy_read(&t)) busy_add(b, now, t, sysconf(_SC_CLK_TCK));
}

/* The part of the line, "" where the kernel does not count */
static inline const char *busy_say(const busy *b, int64_t now, char *to, size_t len)
{
	uint64_t t;
	double c;

	*to = 0;
	if (!b->on || !busy_read(&t)) return to;
	c = busy_cores(t - b->first, now - b->from, sysconf(_SC_CLK_TCK));
	snprintf(to, len, "; %.1f of %ld cores busy, %.1f at most", c, sysconf(_SC_NPROCESSORS_ONLN), c > b->most ? c : b->most);
	return to;
}

#endif
