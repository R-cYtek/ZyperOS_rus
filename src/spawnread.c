/* SPDX-License-Identifier: GPL-3.0-only */
/* See spawnread.h. */
#include "spawnread.h"
#include "spawn.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

static unsigned ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)t.tv_sec * 1000u + (unsigned)(t.tv_nsec / 1000000);
}

bool spawn_read_begin(spawn_read *r, char *const argv[], int timeout_s)
{
#ifdef __linux__
	const pid_t self = getpid();
#endif
	struct rlimit lim;
	int fd[2], maxfd, i;
	pid_t pid;

	memset(r, 0, sizeof *r);
	maxfd = getrlimit(RLIMIT_NOFILE, &lim) == 0 && lim.rlim_cur != RLIM_INFINITY &&
	        lim.rlim_cur < 65536 ? (int)lim.rlim_cur : 65536;
	if (pipe(fd) < 0) return false;
	/* Ours alone: a program started while this one runs must not hold it */
	fcntl(fd[0], F_SETFD, FD_CLOEXEC);
	fcntl(fd[1], F_SETFD, FD_CLOEXEC);
	fcntl(fd[0], F_SETFL, O_NONBLOCK);
	pid = fork();
	if (pid < 0) { close(fd[0]); close(fd[1]); return false; }
	if (pid == 0) {
		/* Only system calls from here: the launcher has threads */
		int null;

#ifdef __linux__
		/* It ends with the launcher, which alone holds its deadline */
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		if (getppid() != self) _exit(1);
#endif
		null = open("/dev/null", O_RDONLY);
		if (null >= 0) dup2(null, 0);
		dup2(fd[1], 1);
		dup2(fd[1], 2);
		for (i = 3; i < maxfd; i++) close(i);
		spawn_unblock();
		execv(argv[0], argv);
		_exit(127);
	}
	close(fd[1]);
	r->pid = (long)pid;
	r->fd = fd[0];
	r->until = ms_now() + (unsigned)timeout_s * 1000u;
	return true;
}

/* All there is now. A pipe holds 64 KB at most, so this ends. */
static void take(spawn_read *r)
{
	char rest[512];

	for (;;) {
		const size_t room = sizeof r->out - 1 - r->used;
		const ssize_t n = read(r->fd, room ? r->out + r->used : rest, room ? room : sizeof rest);

		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		if (room) r->used += (size_t)n;
	}
	r->out[r->used] = '\0';
}

bool spawn_read_ended(spawn_read *r, int *status)
{
	int st = 0;
	pid_t got;

	if (r->pid <= 0) return true;
	/* Its end first and its words after it, so none are missed. And before
	 * its deadline: one that ended in time may be asked about much later, as
	 * nobody looks while its screen is closed */
	got = waitpid((pid_t)r->pid, &st, WNOHANG);
	take(r);
	if (got == 0 || (got < 0 && errno == EINTR)) {
		if ((int)(ms_now() - r->until) >= 0) spawn_read_stop(r);
		return false;
	}
	close(r->fd);
	r->pid = 0;
	if (status) *status = r->killed ? -2 : got > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	return true;
}

void spawn_read_stop(spawn_read *r)
{
	if (r->pid <= 0 || r->killed) return;
	/* SIGKILL, as spawn_capture's: a bluetoothctl that waits on a controller
	 * does not leave for less */
	kill((pid_t)r->pid, SIGKILL);
	r->killed = true;
}

bool spawn_alive(long pid)
{
	if (pid <= 0 || (kill((pid_t)pid, 0) != 0 && errno == ESRCH)) return false;
#ifdef __linux__
	{
		char path[64], stat[512], *end;
		size_t n;
		FILE *f;

		snprintf(path, sizeof path, "/proc/%ld/stat", pid);
		if (!(f = fopen(path, "r"))) return false;
		n = fread(stat, 1, sizeof stat - 1, f);
		fclose(f);
		stat[n] = '\0';
		/* "pid (name) S ...", and the name may hold a bracket of its own */
		end = strrchr(stat, ')');
		return end && end[1] == ' ' && end[2] && end[2] != 'Z' && end[2] != 'X';
	}
#else
	return true;
#endif
}
