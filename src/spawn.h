/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SPAWN_H
#define ZYPEROS_SPAWN_H

#include <signal.h>
#include <stdbool.h>
#include <stddef.h>

/* In the child of a fork, before its exec: no signal blocked. The mask goes
 * through fork and exec, and SDL blocks SIGTERM (and SIGHUP, SIGINT, SIGCHLD)
 * in every thread it makes, so a program started from one never saw the
 * SIGTERM of a power-off: a curl still fetching a game's badges ran on, the
 * card could not be unmounted under it, and the next start checked the whole
 * card. Every program the launcher starts goes through here:
 * make check-spawn reads src/ for one that does not. */
static inline void spawn_unblock(void)
{
	sigset_t none;

	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
}

/* Run argv[0] with argv, by fork and execv and never a shell: what reaches
 * here is an SSID or a device name from the air, and this process is root
 * (src/wifi.c says why). Its stdout and stderr go into `out`, which is always
 * NUL-terminated (none kept when out is NULL); the rest is read and dropped.
 *
 * Returns its exit status, -1 if it could not be run, and -2 if it was still
 * going `timeout_s` seconds on and was killed. 0 or less is no deadline, for
 * a tool that always exits on its own. */
int spawn_capture(char *const argv[], char *out, size_t cap, int timeout_s);

/* Start argv[0] with argv beside this process and leave it running: a
 * server the launcher owns for a while (NES Player 2's p2d). Never a shell,
 * as above. Its stdin is /dev/null and its stdout and stderr are this
 * process's, so its lines are in the launcher's log; nothing else of this
 * process's is open in it (the display, the sockets), every signal is as a
 * fresh process has it, and on Linux it is sent SIGTERM if this process dies
 * first. Returns its pid, or -1 if it could not be started. */
long spawn_child(char *const argv[]);

/* As spawn_child, with exactly one listening socket passed as descriptor
 * 3. The server runs until its clients leave, including across a launcher
 * exit. Its creator need not wait for startup to send the first request. */
long spawn_server(char *const argv[], int listener);

/* Start argv[0] with argv, and with envp when one is given (this process's
 * environment otherwise), as a process of its own that outlives this one and
 * leaves no zombie: forked twice, the middle child reaped here and the
 * program inherited by init, in a session of its own, in workdir when one is
 * given. Never a shell. Its stdin, stdout and stderr are this process's;
 * nothing else of this process's is open in it.
 *
 * Returns the program's pid once its exec is done, or -1 when it could not
 * be started (errno the exec's, when that is what failed), so a caller can
 * write the pid down as the program's: the resident Diatom the launcher
 * starts again after a crash (src/launch_screen.c), whose pid launch.sh and
 * src/resident.c find in /tmp/diatom.pid. */
long spawn_detached(char *const argv[], char *const envp[], const char *workdir);

/* The same, with one descriptor of this process's, `keep`, open in the program
 * under its own number; -1 for none. Share Screen's senders are given the read
 * end of a pipe so, by which they know when the launcher is gone
 * (src/screenshare.h). Set close-on-exec here, so no other program has it. */
long spawn_detached_with(char *const argv[], char *const envp[], const char *workdir, int keep);

/* The same, but this process's own child, not init's: its number stays its
 * own from its end until spawn_ended has said so here, so a signal sent
 * before that can reach no other process. For a program this process stops,
 * continues and ends by its number for as long as it runs (Syncthing,
 * src/syncd.c). The caller asks spawn_ended until it is true, or a zombie
 * stays. */
long spawn_own(char *const argv[], char *const envp[], const char *workdir);

/* Whether the child `pid` has ended, reaped if so, with its exit status in
 * `*status` (-1 for one a signal ended). Never waits. */
bool spawn_ended(long pid, int *status);

/* Wait for the end of the child `pid`, as long as it takes, and reap it: its
 * exit status, or -1 (one a signal ended, or no child). Nothing else is done
 * meanwhile: no button is read (plat_run reads POWER's, for a program that
 * has the screen) and no watchdog fed, so on the main thread the caller holds
 * it (src/wdog.h). */
int spawn_wait(long pid);

#endif
