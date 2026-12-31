/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's follower asked to stand while the in-game menu is up over your PICO-8 (tools/portkeys.c,
 * follow_hold), and never taken for the port, whose group is led as its own is (port_group,
 * gpu_holder): the actual functions, cut out at build time by tools/portkeys-flow-check.py, on
 * processes of this check's own that take the word as the real one does (src/main.c, follow_asks
 * and follow_nap; tools/pico8-mp4-check.py asks the real one, in the middle of a write). On Linux:
 * it reads /proc. Every wait is for what the other process did. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}
#ifdef __linux__
#define PORT_STATES_FILE "/nonexistent/port-states"      /* no port with states here */
static const char *ps_sock(void) { return PORT_STATES_FILE; }
static bool uses_gpu(int pid);
#include "portkeys-follow.inc"

/* What the follower did, for both to see */
static volatile struct { int ready, writing, rounds, release, end; } *f;
static int fails;
static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	fails += !ok;
}
static void ms(int n) { usleep((useconds_t)n * 1000); }
static void done(pid_t p)
{
	kill(p, SIGKILL);
	waitpid(p, NULL, 0);
}
static bool comes(volatile int *what, int least)
{
	for (int i = 0; i < 5000 && *what < least; i++) ms(1);
	return *what >= least;
}

/* Which process is the port, asked as portkeys asks: a child of launch.sh, beside the follower
 * and the port. Here launch.sh is a child of this check: it starts the two in the order given,
 * each the leader of a group of its own, and then the one that asks. Every one of them has the
 * GPU open, as far as gpu_holder can tell; none of the machine's others has. */
static volatile struct { pid_t follow, port; int up, group, gpu; } *b;
static bool uses_gpu(int pid) { return pid == b->follow || pid == b->port; }
static void leader(volatile pid_t *who)
{
	const int up = b->up;
	const pid_t p = fork();

	if (p == 0) {
		setpgid(0, 0);
		b->up = up + 1;
		for (;;) pause();
	}
	*who = p;
	while (b->up == up) ms(1);
}
static bool beside(const char *order, bool port)      /* "fp", "pf", "f" or "p" */
{
	pid_t sh, asks;
	bool ok;

	memset((void *)b, 0, sizeof *b);
	fflush(stdout);
	if ((sh = fork()) == 0) {
		for (; *order; order++) leader(*order == 'f' ? &b->follow : &b->port);
		if ((asks = fork()) == 0) {
			follow_pid = b->follow;
			b->group = port_group();
			b->gpu = gpu_holder();
			_exit(0);
		}
		waitpid(asks, NULL, 0);
		if (b->follow) done(b->follow);
		if (b->port) done(b->port);
		_exit(0);
	}
	waitpid(sh, NULL, 0);
	ok = b->group == (port ? b->port : 0) && b->gpu == (port ? b->port : 0);
	if (!ok) printf("       the follower %d, the port %d; found %d by its group, %d by the GPU\n", b->follow, b->port, b->group, b->gpu);
	return ok;
}

enum { ROUNDS, OLD, DIES, SLOW };
/* ROUNDS writes for 60 ms in each round; OLD knows nothing of the word; DIES ends in its round as
 * it is asked; SLOW is in one write until `release` */
static pid_t follower(int how)
{
	pid_t p;

	memset((void *)f, 0, sizeof *f);
	fflush(stdout);
	if ((p = fork()) == 0) {
		const struct timespec nap = { 0, 20 * 1000000L };
		sigset_t ask, open;

		sigemptyset(&ask);
		sigaddset(&ask, SIGTSTP);
		if (how != OLD) {
			sigprocmask(SIG_BLOCK, &ask, &open);
			setpgid(0, 0);
		} else {
			sigprocmask(SIG_SETMASK, NULL, &open);
		}
		for (;;) {
			f->writing = 1;
			f->ready = 1;
			if (how == SLOW) while (!f->release) ms(1);
			ms(60);
			if (how == DIES) {
				sigset_t due;

				for (sigpending(&due); !sigismember(&due, SIGTSTP); sigpending(&due)) ms(1);
				_exit(0);
			}
			f->writing = 0;
			f->rounds++;
			pselect(0, NULL, NULL, NULL, &nap, &open);
		}
	}
	follow_pid = p;
	comes(&f->ready, 1);
	return p;
}

int main(void)
{
	bool stood = true, free_ = true, on = true;
	char said[200] = "";
	int i, r, saved, log;
	pid_t p;
	long t;

	f = mmap(NULL, sizeof *f, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	b = mmap(NULL, sizeof *b, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	ck(beside("p", true), "the port alone: found");
	ck(beside("fp", true), "MP4's follower started before the port, as launch.sh does: the port is found");
	ck(beside("pf", true), "  and after it");
	ck(beside("f", false), "MP4's follower alone, the port not there yet: none");

	log = fileno(tmpfile());
	saved = dup(2);
	dup2(log, 2);

	p = follower(ROUNDS);
	for (i = 0; i < 40; i++) {
		follow_hold(true);
		stood = stood && proc_state(p) == 'T';
		free_ = free_ && !f->writing;
		r = f->rounds;
		follow_hold(false);
		/* Every other time asked again at once, before it could go on */
		if (i % 2 == 0) on = on && comes(&f->rounds, r + 1);
	}
	ck(stood, "asked 40 times, it stands each time");
	ck(free_, "  and never in a write");
	ck(on, "  and goes on after each");
	done(p);

	p = follower(OLD);
	follow_hold(true);
	ck(proc_state(p) == 'T', "one that cannot be asked is stopped as it is");
	follow_hold(false);
	r = f->rounds;
	ck(comes(&f->rounds, r + 1), "  and goes on");
	done(p);
	ck(lseek(log, 0, SEEK_END) == 0, "nothing to say of these");

	p = follower(DIES);
	t = now_ms();
	follow_hold(true);
	ck(now_ms() - t < FOLLOW_STANDS_MS && lseek(log, 0, SEEK_END) == 0, "one that ends as it is asked: no wait for it");
	done(p);
	follow_hold(true);
	ck(lseek(log, 0, SEEK_END) == 0, "one that is gone: none either");

	p = follower(SLOW);
	follow_hold(true);
	lseek(log, 0, SEEK_SET);
	if (read(log, said, sizeof said - 1) < 0) said[0] = '\0';
	ck(f->writing && proc_state(p) != 'T' && strstr(said, "does not stand yet"), "one in a long write is not stopped in it, and it is said");
	f->release = 1;
	for (i = 0; i < 5000 && proc_state(p) != 'T'; i++) ms(1);
	ck(proc_state(p) == 'T' && !f->writing, "  and it stands once that is written");
	follow_hold(false);
	r = f->rounds;
	ck(comes(&f->rounds, r + 1), "  and goes on");
	done(p);

	p = follower(SLOW);
	follow_hold(true);
	follow_hold(false);            /* the menu closed before the write ended */
	f->release = 1;
	ck(comes(&f->rounds, 3), "the menu gone before that: it never stands");
	done(p);

	dup2(saved, 2);
	printf("portkeys-follow: %s\n", fails ? "FAILED" : "ok");
	return fails != 0;
}
#else
int main(void)
{
	(void)now_ms;
	printf("portkeys-follow: skipped, needs Linux's /proc\n");
	return 0;
}
#endif
