/* SPDX-License-Identifier: GPL-3.0-only */
/* See cliptrim.h. */
#include "cliptrim.h"
#include "spawn.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/wait.h>

static struct {
	pid_t pid;                         /* 0 for none */
	char  out[1536];
} g;

bool clip_trim_busy(void) { return g.pid > 0; }

bool clip_trim_go(const char *zyrec, const char *in, double from, double to, const char *out)
{
	char a[24], b[24];
	char *argv[] = { (char *)(uintptr_t)zyrec, "--trim", (char *)(uintptr_t)in, "--from", a, "--to", b, "--out", g.out, NULL };
	long pid;

	if (g.pid > 0 || snprintf(g.out, sizeof g.out, "%s", out) >= (int)sizeof g.out) return false;
	snprintf(a, sizeof a, "%.0f", from * 1000);
	snprintf(b, sizeof b, "%.0f", to * 1000);
	if ((pid = spawn_child(argv)) <= 0) return false;
	g.pid = (pid_t)pid;
	return true;
}

int clip_trim_look(char *out, size_t n)
{
	int st = 0;
	pid_t k;

	if (g.pid <= 0) return 0;
	k = waitpid(g.pid, &st, WNOHANG);
	if (!k || (k < 0 && errno == EINTR)) return 0;
	g.pid = 0;
	snprintf(out, n, "%s", g.out);
	return k > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 1 : -1;
}
