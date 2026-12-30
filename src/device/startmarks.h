/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STARTMARKS_H
#define ZYPEROS_STARTMARKS_H

/* The start's marks for the log pack (/tmp/boot-times, src/device/hwfacts.h)
 * on a handheld whose system has no start script that writes them: the time
 * before the kernel, in the words of plastron's sincereset (brick-tools), so
 * one line reads the same on every handheld, and the first frame. The
 * processor's counter runs from reset, the kernel's clock from its own start.
 * Checked by `make check-loadertime`. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static inline int startmarks_text(char *out, size_t n, unsigned long long ticks,
                                  unsigned long long hz, double up)
{
	double since;

	if (!hz) return snprintf(out, n, "%.2f first frame\n", up);
	since = (double)ticks / (double)hz;
	return snprintf(out, n, "timer %.3f s since reset (%llu Hz), kernel up %.3f s, before the kernel %.3f s\n"
	                "%.2f first frame\n", since, hz, up, since - up, up);
}

static inline void startmarks_write(const char *path, unsigned long long ticks,
                                    unsigned long long hz, double up)
{
	char text[192];
	int n = startmarks_text(text, sizeof text, ticks, hz, up), fd;

	if (n <= 0 || (size_t)n >= sizeof text) return;
	if ((fd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644)) < 0) return;
	if (write(fd, text, (size_t)n) < 0) { /* not fatal */ }
	close(fd);
}

#endif
