/* SPDX-License-Identifier: GPL-3.0-only */
/* How the wait for a port told to stop ends, before the in-game menu (tools/portkeys.c): the port
 * has stopped, or the time ran out. The actual functions, cut out at build time by
 * tools/portkeys-flow-check.py; doubles for /proc and the naps, so no clock is in it and a busy
 * machine changes nothing. */
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

enum { PORT = 900, NAPS = 50 };
static const char *before, *after;      /* its stat line, and from the nap `at` on */
static int at, naps, others;

static int proc_open(const char *path)
{
	const char *line = naps >= at ? after : before;
	int p[2];

	if (strcmp(path, "/proc/900/stat")) others++;
	if (strcmp(path, "/proc/900/stat") || !line) { errno = ENOENT; return -1; }
	if (pipe(p)) return -1;
	if (write(p[1], line, strlen(line)) < 0) {}
	close(p[1]);
	return p[0];
}
static int proc_nap(useconds_t us) { (void)us; naps++; return 0; }
#define open(path, flags) proc_open(path)
#define usleep proc_nap
#include "portkeys-stop.inc"
#undef usleep
#undef open

static int fails;
static void wait_ends(const char *b, const char *a, int nap, bool stops, int want, const char *what)
{
	bool got;

	before = b; after = a; at = nap;
	naps = others = 0;
	got = stop_waited(PORT);
	if (got == stops && naps == want && !others) { printf("  ok   %s\n", what); return; }
	fails++;
	printf("  FAIL %s: %s after %d naps, %d looks at another place\n", what, got ? "it has stopped" : "the time ran out", naps, others);
}

int main(void)
{
	wait_ends("900 (a port) R 1", "900 (a port) T 1", 0, true, 0, "a port that has stopped: it has, and no nap");
	wait_ends("900 (a port) R 1", "900 (a port) T 1", 3, true, 3, "one that stops during the third nap: it has, then");
	wait_ends("900 (a port) R 1", "900 (a port) T 1", NAPS, true, NAPS, "one that stops during the last: it has");
	wait_ends("900 (a) T) R 1", "900 (a) T) R 1", 0, false, NAPS, "one that runs, a T in its name: the time runs out");
	wait_ends("900 (a port) R 1", NULL, 2, false, NAPS, "one that is gone: the same");
	printf("portkeys-stop: %s\n", fails ? "FAILED" : "ok");
	return fails != 0;
}
