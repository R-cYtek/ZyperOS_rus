/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-zyrun's second half, from the inside: the program
 * tools/zyrun-check.sh has zyrun start as an app, on Linux as root.
 *
 *   zyrun-probe OUTSIDE net|nonet [MORE]
 *
 * or with no word at all, started by zyapp as an app's program is
 * (tools/zyapp-check.sh): the three from ZYRUN_PROBE_OUTSIDE,
 * ZYRUN_PROBE_NET and ZYRUN_PROBE_MORE in its environment, and its card
 * folder's name from ZYRUN_PROBE_FOLDER.
 *
 * It says what the box is as an app meets it: no file open but the three
 * standard ones; where it is and what its environment says; /app and / read
 * only, /data and its card folder written, nothing run from them; /dev and
 * each folder of nodes in it read only, a node still written to; OUTSIDE (a
 * file of the computer's, in the folder beside its own) and the system's
 * accounts not there; /proc its own processes alone and /sys read only with
 * nothing mounted in it; no socket, or with net an internet one alone; no
 * signal to init, one to itself; no mount and no namespace, by unshare or
 * by clone, and a thread and a child all the same; limits, CPUs and
 * priority its own to set and init's not; no owner given to a file and
 * nothing typed into a terminal; no capability in any set, no_new_privs,
 * the filter on; the highest out-of-memory score, which it cannot lower;
 * the C library's locks and waits working, a mutex with priority inheritance
 * said not to be there, and no look into a socket that leaves its bytes;
 * sendfile, splice, tee, vmsplice and copy_file_range not there and nothing
 * moved by them, and a file copied by read and write and by the C library's streams.
 * Of the pad, always: each ioctl that changes it refused (a grab, an effect
 * for its motor and one taken away, another key, an axis's range, the
 * repeat), the three of its own open file and the ones that read the pad
 * the kernel's to answer; and every
 * node the box has in /dev/input another user's, read only, opened for
 * reading and never for writing, by its name or through /proc/self/fd, its
 * mode and its owner not set, not removed, none made beside it. Of the
 * sound card's mixer, always: a control set, locked, made or taken away
 * refused, and what alsa-lib asks of the control node the kernel's to
 * answer.
 *
 *   zyrun-probe --pad DIR
 *
 * is the script's own, run outside the box as root: a pad made through
 * /dev/uinput (its node made in /dev/input where the computer's /dev does
 * not follow the kernel, as a container's does not), its node's name left in
 * DIR/pad.name, A pressed and let go once DIR/data/pad-ready is there, and
 * the pad taken away at DIR/data/pad-done. Status 3 where the computer has
 * no /dev/uinput.
 *
 *   zyrun-probe --pipe DIR
 *
 * is the script's own too, outside the box: the reader of the motor's pipe
 * DIR/rumble/ask, as portkeys is its reader on a handheld. It opens the pipe
 * without waiting for a writer, says so in DIR/pipe.ready, and writes what
 * came through it until its writer closed, as hexadecimal, to
 * DIR/rumble.got.
 *
 * It leaves its process id in /data/pid and a line in /media/Music/heard,
 * which the script reads from outside. Its status is 0 when all of it
 * held.
 *
 * MORE is what else zyrun was given, words with a comma between them, and
 * what is asked of each:
 *   cache   /cache written, and ZY_CACHE_DIR says it
 *   pad=NODE
 *           the pad the script made outside (below) is /dev/input/NODE in
 *           here, read: its name, and the press the script makes once this
 *           says it is ready (/data/pad-ready)
 *   eq      the equalizer's three files, where they are looked for, read
 *           only
 *   rumble  the motor's pipe (src/zyrun.h, "The motor"): ZY_RUMBLE names
 *           it, another user's, written and never read, its mode not set,
 *           not removed, none made beside it; and it writes two wishes into
 *           it, which the script reads outside
 *   card    the whole card at /media/Card (src/zyrun.h, "A card in the
 *           box"), a link to its folder on the stage: its top read only,
 *           the system's own folders empty, what the system runs read and
 *           not written, every other folder written, nothing run from any
 *           of it. It leaves a game in roms/GBA for the script to find on
 *           the card itself.
 *   live    with card: what the stage's keeper does to the card's top
 *           while the app runs, in steps the script takes with it by files
 *           in /data (card-1 to card-4): a folder made at the top by
 *           another hand is read only; one given its layer on the stage is
 *           written at once; renamed under a new layer it is written by
 *           its new name; removed, it is gone.
 *   pipes   the stage's two pipes: ZY_CARD_ASK another user's and only
 *           written, ZY_CARD_SAID another user's and only read, neither
 *           changed, removed or joined by another file; a request written
 *           into the first, and its answer read from the second.
 *   ask     under zyapp, with its keeper outside: requests for a folder
 *           made, renamed and removed at the card's top and for a BIOS
 *           file put and removed, each with the answer it must get, and
 *           what the box has of it afterwards.
 *   askfull the same keeper on a Bios with no room: the card is full.
 *   ask2    and on the second card, before and after it goes.
 *   keys    a script for the buttons: ZY_KEYS names a file the box has
 *           read only, ZY_SHOTS a folder of /cache it writes.
 *   card2   the second card at /media/Card 2, in three steps the script
 *           takes with it by files in /data: it is there (card2-in); the
 *           script takes it off the stage outside, and in here it is gone,
 *           a file of it kept open still read, nothing waiting
 *           (card2-out); the script puts it back, and it is there again.
 *
 * And outside the box, for the script:
 *
 *   --stage make STAGE CARD   a stage as a keeper makes one: a tmpfs the
 *                             namespace shares, CARD in its layers on the
 *                             folder of the system card (tools/zycard.h,
 *                             the keeper's own steps), the two pipes
 *   --stage add STAGE CARD NAME, --stage drop STAGE NAME
 *                             the layer of a folder at the card's top put
 *                             on the stage, and taken off
 *   --stage end STAGE         all of it let go of
 *   --ipc count               how many of the two objects ipcleft makes
 *                             there are, with "held" where the semaphore
 *                             is taken and how many processes have the
 *                             segment attached
 *   --ipc hold FILE           the segment made and attached by this
 *                             process, outside any box, as a program of
 *                             the system's in the mix; FILE says when,
 *                             and it waits to be ended
 *   --asked DIR STAGE         the stage's pipes read as a keeper reads
 *                             them: one request, written to DIR/asked.got,
 *                             and answered "the name is taken"
 *   hold    it writes /data/held and waits for /data/go, for the script to
 *           look at the box from outside meanwhile
 *   sndmade the script made the system's /dev/snd itself, one node of each
 *           kind: which three of them the box has is then known by name
 *   ipcleft it makes a System V shared memory segment and a semaphore set
 *           under the key the sound's mix uses (1024), writes into the
 *           segment, takes the semaphore and never gives it back, and
 *           says so (/data/ipc-made): what a hostile app leaves for the
 *           next program to open the sound. With ipcwait it then waits to
 *           be killed, and so leaves them without an end of its own.
 *   storm   it does not come back: it says so (/data/storm, with how many
 *           processes), and is from then on what a hostile app is under
 *           the in-game menu and at Quit: a crowd of processes that each
 *           take no TERM, send SIGCONT to the app without end, and are
 *           replaced by a child of their own every few moments. The script
 *           stops the group, looks that every one of them is stopped and
 *           stays so, then ends it as launch.sh's app_end does. */
#define _GNU_SOURCE
#include "cardask.h"
#include "zycard.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/sockios.h>
#include <linux/uinput.h>
#include <sys/un.h>
#include <sound/asound.h>
#include <poll.h>
#include <sys/sysmacros.h>

#define PAD_NAME "zyrun check pad"

static int fails;

static void check(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* A mount's flags as statvfs says them; 0 where there is none to ask */
static unsigned long flags_of(const char *path)
{
	struct statvfs v;

	return statvfs(path, &v) == 0 ? v.f_flag : 0;
}

/* text written to path and read back */
static int writes(const char *path, const char *text)
{
	char back[64] = "";
	int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0644);
	ssize_t n;

	if (fd < 0) return 0;
	n = write(fd, text, strlen(text));
	close(fd);
	if (n != (ssize_t)strlen(text) || (fd = open(path, O_RDONLY)) < 0) return 0;
	n = read(fd, back, sizeof back - 1);
	close(fd);
	return n == (ssize_t)strlen(text) && strcmp(back, text) == 0;
}

/* A file made at path fails, and with EROFS */
static int read_only(const char *path)
{
	int fd = open(path, O_CREAT | O_WRONLY, 0644);

	if (fd >= 0) {
		close(fd);
		unlink(path);
		return 0;
	}
	return errno == EROFS;
}

/* The value of a line of /proc/self/status ("Name:\tvalue"), into out */
static int status_line(const char *name, char *out, size_t cap)
{
	char line[256];
	size_t len = strlen(name);
	FILE *f = fopen("/proc/self/status", "r");
	int found = 0;

	if (!f) return 0;
	while (!found && fgets(line, sizeof line, f)) {
		if (strncmp(line, name, len) != 0 || line[len] != ':') continue;
		snprintf(out, cap, "%s", line + len + 1 + strspn(line + len + 1, " \t"));
		out[strcspn(out, "\n")] = '\0';
		found = 1;
	}
	fclose(f);
	return found;
}

/* A capability set, all zeros */
static int no_caps(const char *name)
{
	char v[64];

	return status_line(name, v, sizeof v) && v[0] != '\0' && strspn(v, "0") == strlen(v);
}

/* How many mounts there are under dir, from /proc/self/mountinfo; -1 where
 * it cannot be read */
static int mounts_under(const char *dir)
{
	char line[1024], point[512];
	size_t len = strlen(dir);
	FILE *f = fopen("/proc/self/mountinfo", "r");
	int n = 0;

	if (!f) return -1;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "%*d %*d %*s %*s %511s", point) == 1 &&
		    strncmp(point, dir, len) == 0 && point[len] == '/')
			n++;
	fclose(f);
	return n;
}

static int refused(int r)
{
	return r < 0 && errno == EPERM;
}

/* Each folder of nodes the computer has in /dev: no file made in it, and
 * with EROFS. How many there were; -1 where one took a file. */
static int dev_folders_closed(void)
{
	static const char *const dirs[] = { "/dev/input", "/dev/dri", "/dev/snd" };
	char path[64];
	struct stat st;
	size_t i;
	int n = 0;

	for (i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
		if (stat(dirs[i], &st) != 0) continue;
		snprintf(path, sizeof path, "%s/new", dirs[i]);
		if (!read_only(path)) return -1;
		n++;
	}
	return n;
}

static void *thread_ran(void *ran)
{
	*(int *)ran = 1;
	return NULL;
}

/* A thread, a child, and clone asked for a namespace */
static void processes(void)
{
	pthread_t thread;
	int ran = 0, status = 0;
	pid_t child;
	long r;

	check(pthread_create(&thread, NULL, thread_ran, &ran) == 0 && pthread_join(thread, NULL) == 0 && ran == 1,
	      "a thread starts and ends");
	errno = 0;
	check(syscall(435, NULL, 0) < 0 && errno == ENOSYS, "clone3 says there is no such call (ENOSYS)");
	child = fork();
	if (child == 0) _exit(7);
	check(child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 7,
	      "a child starts and its status is read");
	r = syscall(SYS_clone, CLONE_NEWUSER | SIGCHLD, NULL, NULL, NULL, NULL);
	if (r == 0) _exit(0);
	check(refused((int)r), "clone() for a user namespace is refused (EPERM)");
	r = syscall(SYS_clone, CLONE_NEWNS | CLONE_NEWPID | CLONE_NEWNET | SIGCHLD, NULL, NULL, NULL, NULL);
	if (r == 0) _exit(0);
	check(refused((int)r), "and for a mount, process or network namespace");
}

static long reads(const char *path, char *buf, size_t cap);

/* Stopped is stopped (src/zyrun.h): no way in a box to have SIGCONT or a
 * stop sent, by a call that names a signal or by one that has the kernel
 * send it later. SIGCONT first: where it were let through it would do
 * nothing to a process that runs, and the stops after it are then not
 * tried, since one that went through would stop this program for good. */
static void stopped_is_stopped(void)
{
	static const int stops[] = { SIGSTOP, SIGTSTP, SIGTTIN, SIGTTOU };
	union sigval value;
	siginfo_t info;
	struct sigevent ev;
	timer_t timer = 0;
	pid_t me = getpid(), child;
	int status = 0, ok, held;
	size_t i;
	long r;

	memset(&value, 0, sizeof value);
	memset(&info, 0, sizeof info);
	info.si_code = SI_QUEUE;
	info.si_pid = me;
	info.si_signo = SIGCONT;
	held = refused(kill(me, SIGCONT)) && refused((int)syscall(SYS_tgkill, me, me, SIGCONT)) &&
	       refused(sigqueue(me, SIGCONT, value)) &&
	       refused((int)syscall(SYS_rt_tgsigqueueinfo, me, me, SIGCONT, &info)) && refused(raise(SIGCONT) ? -1 : 0);
	check(held, "SIGCONT to itself is refused (EPERM), by kill, tgkill, sigqueue, rt_tgsigqueueinfo and raise: "
	            "nothing in a box makes a stopped process run again");
	ok = held;
	for (i = 0; held && i < sizeof stops / sizeof stops[0]; i++)
		ok = ok && refused(kill(me, stops[i])) && refused((int)syscall(SYS_tgkill, me, me, stops[i])) &&
		     refused(sigqueue(me, stops[i], value));
	check(ok, "and so are the four that stop one (SIGSTOP, SIGTSTP, SIGTTIN, SIGTTOU): a stop is the system's to send");
	check(kill(me, 0) == 0 && sigqueue(me, 0, value) == 0, "a signal that is none of the five goes on to itself");
	/* From a child, as a second process of an app is: the app's own process
	 * is all it can name, and not with one of the five. And the app cannot
	 * signal the child by its id, as it cannot signal the system's keeper
	 * of its cards, which is a child of its too (tools/zyapp.c). */
	child = fork();
	if (child == 0) {
		pid_t app = getppid();
		int bad = 0;

		if (!refused(kill(app, SIGCONT))) bad |= 1;
		if (!refused(kill(app, SIGSTOP)) && bad == 0) bad |= 2;
		if (!refused(kill(getpid(), SIGCONT)) || !refused(kill(getpid(), 0))) bad |= 4;
		if (kill(app, 0) != 0) bad |= 8;
		if (!refused(kill(0, SIGCONT)) || !refused(kill(-app, SIGCONT))) bad |= 16;
		_exit(bad);
	}
	ok = child > 0 && refused(kill(child, 0)) && refused(kill(child, SIGCONT)) && refused(kill(child, SIGSTOP)) &&
	     refused(kill(child, SIGTERM)) && refused((int)syscall(SYS_tgkill, child, child, SIGKILL));
	check(child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0,
	      "a child of its own cannot continue or stop the app, itself or the group; a signal that is none of the "
	      "five goes on from it to the app's own process alone");
	if (child > 0 && !(WIFEXITED(status) && WEXITSTATUS(status) == 0))
		printf("       the child said %d\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
	check(ok, "and the app cannot signal, stop, continue or end a child of its own by the child's id: every "
	          "process but its own is another's to it");
	/* The kernel's own ways to send a signal later */
	r = syscall(SYS_clone, (unsigned long)SIGCONT, NULL, NULL, NULL, NULL);
	if (r == 0) _exit(0);
	ok = refused((int)r);
	r = syscall(SYS_clone, (unsigned long)SIGUSR1, NULL, NULL, NULL, NULL);
	if (r == 0) _exit(0);
	check(ok && refused((int)r), "clone() with SIGCONT, or any signal but SIGCHLD, as the signal its end sends the "
	                             "parent is refused (EPERM)");
	check(refused(prctl(PR_SET_PDEATHSIG, SIGCONT)) && refused(prctl(PR_SET_PDEATHSIG, SIGSTOP)) &&
	      prctl(PR_SET_PDEATHSIG, SIGTERM) == 0 && prctl(PR_SET_PDEATHSIG, 0) == 0,
	      "prctl() PR_SET_PDEATHSIG with SIGCONT or a stop is refused; with SIGTERM it is set");
	memset(&ev, 0, sizeof ev);
	ev.sigev_notify = SIGEV_SIGNAL;
	ev.sigev_signo = SIGCONT;
	check(refused((int)syscall(SYS_timer_create, CLOCK_MONOTONIC, &ev, &timer)),
	      "timer_create() with a structure that names its signal (SIGCONT here) is refused (EPERM)");
	check(syscall(SYS_timer_create, CLOCK_MONOTONIC, NULL, &timer) == 0 && syscall(SYS_timer_delete, timer) == 0,
	      "with none, a timer whose signal is SIGALRM, it is made");
}

/* Links, message queues, the process's own personality, and a call newer
 * than the filter's list */
static void no_links(void)
{
	struct stat st;
	int id;

	check(writes("/data/plain", "x\n") && refused(symlink("/data/plain", "/data/a-link")) &&
	      refused(symlink("/etc", "/tmp/a-link")) && refused(symlinkat("plain", AT_FDCWD, "/data/b-link")) &&
	      lstat("/data/a-link", &st) != 0 && lstat("/tmp/a-link", &st) != 0,
	      "a link is not made (EPERM): symlink() in its own folder and in /tmp, symlinkat()");
	check(refused(link("/data/plain", "/data/second-name")) &&
	      refused(linkat(AT_FDCWD, "/data/plain", AT_FDCWD, "/data/third-name", 0)) &&
	      lstat("/data/second-name", &st) != 0 && unlink("/data/plain") == 0,
	      "nor a second name for a file: link() and linkat()");
	check(refused((int)syscall(SYS_mq_open, "/zyrun-probe", O_CREAT | O_RDWR, 0600, NULL)) &&
	      refused((int)syscall(SYS_mq_unlink, "/zyrun-probe")) && refused((int)syscall(SYS_msgget, IPC_PRIVATE, IPC_CREAT | 0600)),
	      "no message queue, POSIX's or System V's (EPERM)");
	id = shmget(IPC_PRIVATE, 4096, IPC_CREAT | 0600);
	check(id >= 0 && shmctl(id, IPC_RMID, NULL) == 0, "shared memory, which the sound's mix is made of, is made and removed");
	id = semget(IPC_PRIVATE, 1, IPC_CREAT | 0600);
	check(id >= 0 && semctl(id, 0, IPC_RMID) == 0, "and a semaphore");
	check(refused((int)syscall(SYS_personality, 0xffffffffUL)), "personality() is refused (EPERM)");
	errno = 0;
	check(syscall(ZYRUN_NR_NEWEST + 1, 0, 0, 0) < 0 && errno == ENOSYS && syscall(900, 0, 0, 0) < 0 && errno == ENOSYS,
	      "a call newer than the filter's list says there is no such call (ENOSYS)");
}

/* A pair of local sockets: a stream or a sequenced packet, never a
 * datagram, and no name for either end without the internet permission */
static void pairs(int net)
{
	static const struct sockaddr_un name = { AF_UNIX, "\0zyrun-probe" };
	int sv[2] = { -1, -1 }, dg[2] = { -1, -1 };
	char c = 0;

	check(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0 && write(sv[0], "p", 1) == 1 &&
	      read(sv[1], &c, 1) == 1 && c == 'p',
	      "a pair of local sockets joined to each other (a stream) is made, and a byte goes across");
	check(refused(socketpair(AF_UNIX, SOCK_DGRAM, 0, dg)) && refused(socketpair(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0, dg)) &&
	      refused(socketpair(AF_UNIX, SOCK_RAW, 0, dg)),
	      "a datagram pair, which could be sent to any local address of the system's, is refused (EPERM)");
	check(sv[0] >= 0 && connect(sv[0], (const struct sockaddr *)&name, sizeof(sa_family_t) + 12) != 0 &&
	      sendto(sv[0], "x", 1, MSG_NOSIGNAL, (const struct sockaddr *)&name, sizeof(sa_family_t) + 12) < 0,
	      "an end of the pair is joined to nothing else, and sent to no address");
	if (!net)
		check(sv[0] >= 0 && refused(bind(sv[0], (const struct sockaddr *)&name, sizeof(sa_family_t) + 12)),
		      "and is given no name (bind is refused, EPERM): no abstract name held against the system");
	if (sv[0] >= 0) close(sv[0]);
	if (sv[1] >= 0) close(sv[1]);
	if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) == 0) {
		close(sv[0]);
		close(sv[1]);
	} else {
		check(0, "a sequenced-packet pair is made");
	}
}

/* Every lock and wait of the C library's works, a mutex with priority
 * inheritance is one it says it has not got (ENOTSUP), and each command of
 * futex that is not on the filter's list says there is no such call. A
 * command that went through would find a word nobody holds or waits on, a
 * value that is not the word's and a time that is over, so none waits. */
static void locks(void)
{
	static const struct { const char *name; int op; } NOT[] = {
		{ "FUTEX_LOCK_PI", 6 }, { "FUTEX_UNLOCK_PI", 7 }, { "FUTEX_TRYLOCK_PI", 8 },
		{ "FUTEX_WAIT_REQUEUE_PI", 11 }, { "FUTEX_CMP_REQUEUE_PI", 12 }, { "FUTEX_LOCK_PI2", 13 },
		{ "14, which no kernel has", 14 },
	};
	static const int FLAGS[] = { 0, 128, 256, 128 | 256 };
	static uint32_t word, other;
	const struct timespec over = { 0, 1 };
	struct timespec soon;
	pthread_mutexattr_t attr;
	pthread_mutex_t mutex;
	pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
	int ok = 1, r;
	size_t i, f;

	for (i = 0; i < sizeof NOT / sizeof NOT[0]; i++)
		for (f = 0; f < sizeof FLAGS / sizeof FLAGS[0]; f++) {
			word = other = 0;
			errno = 0;
			r = (int)syscall(SYS_futex, &word, NOT[i].op | FLAGS[f], 1, &over, &other, 1);
			if (r == -1 && errno == ENOSYS && word == 0 && other == 0) continue;
			printf("       futex %s with flags %d gave %d, errno %d\n", NOT[i].name, FLAGS[f], r, r < 0 ? errno : 0);
			ok = 0;
		}
	check(ok, "a futex command that is not on the list says there is no such call (ENOSYS), with each of its flags");
	pthread_mutexattr_init(&attr);
	r = pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT);
	if (r == 0) r = pthread_mutex_init(&mutex, &attr);
	check(r == ENOTSUP, "a mutex with PTHREAD_PRIO_INHERIT is not made: pthread_mutex_init says ENOTSUP");
	pthread_mutexattr_destroy(&attr);
	/* Made shared between processes and robust: the other kinds there are */
	pthread_mutexattr_init(&attr);
	r = pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED) || pthread_mutexattr_setrobust(&attr, PTHREAD_MUTEX_ROBUST) ||
	    pthread_mutex_init(&mutex, &attr) || pthread_mutex_lock(&mutex) || pthread_mutex_unlock(&mutex) ||
	    pthread_mutex_destroy(&mutex);
	pthread_mutexattr_destroy(&attr);
	pthread_mutex_init(&mutex, NULL);
	clock_gettime(CLOCK_REALTIME, &soon);
	soon.tv_nsec += 20000000;
	if (soon.tv_nsec >= 1000000000) { soon.tv_sec++; soon.tv_nsec -= 1000000000; }
	pthread_mutex_lock(&mutex);
	check(r == 0 && pthread_cond_timedwait(&cond, &mutex, &soon) == ETIMEDOUT && pthread_mutex_unlock(&mutex) == 0,
	      "a plain mutex, a shared and robust one, and a condition's wait to its time work");
	pthread_mutex_destroy(&mutex);
}

/* What is received is taken: no look into a socket that leaves its bytes
 * there (MSG_PEEK), by any of the three calls, on both kinds of pair; the
 * same calls without the flag receive */
static void no_peek(void)
{
	static const int KINDS[] = { SOCK_STREAM, SOCK_SEQPACKET };
	static const int BESIDE[] = { 0, MSG_DONTWAIT, MSG_TRUNC | MSG_DONTWAIT, MSG_CMSG_CLOEXEC | MSG_DONTWAIT };
	int peeks = 1, takes = 1;
	size_t i, k;

	for (k = 0; k < sizeof KINDS / sizeof KINDS[0]; k++) {
		int sv[2] = { -1, -1 };
		char c = 0;
		struct iovec iov = { &c, 1 };
		struct mmsghdr m;

		memset(&m, 0, sizeof m);
		m.msg_hdr.msg_iov = &iov;
		m.msg_hdr.msg_iovlen = 1;
		if (socketpair(AF_UNIX, KINDS[k], 0, sv) != 0 || write(sv[0], "1", 1) != 1 || write(sv[0], "2", 1) != 1 ||
		    write(sv[0], "3", 1) != 1) {
			peeks = takes = 0;
		} else {
			for (i = 0; i < sizeof BESIDE / sizeof BESIDE[0]; i++) {
				const int flags = MSG_PEEK | BESIDE[i];

				if (!refused((int)recv(sv[1], &c, 1, flags)) || !refused((int)recvfrom(sv[1], &c, 1, flags, NULL, NULL)) ||
				    !refused((int)recvmsg(sv[1], &m.msg_hdr, flags)) || !refused(recvmmsg(sv[1], &m, 1, flags, NULL)))
					peeks = 0;
			}
			if (recv(sv[1], &c, 1, MSG_DONTWAIT) != 1 || c != '1' || recvmsg(sv[1], &m.msg_hdr, MSG_DONTWAIT) != 1 ||
			    c != '2' || recvmmsg(sv[1], &m, 1, MSG_DONTWAIT, NULL) != 1 || c != '3')
				takes = 0;
		}
		if (sv[0] >= 0) close(sv[0]);
		if (sv[1] >= 0) close(sv[1]);
	}
	check(peeks, "MSG_PEEK is refused (EPERM) in recv, recvfrom, recvmsg and recvmmsg, alone and beside other flags");
	check(takes, "and without it each of them receives what was sent, in order");
}

static int absent(long r)
{
	return r == -1 && errno == ENOSYS;
}

/* Whether the file at path is the n bytes of want, no more and no less */
static int file_is(const char *path, const char *want, size_t n)
{
	static char got[4096];
	size_t at = 0;
	ssize_t r = -1;
	const int fd = open(path, O_RDONLY);

	if (fd < 0) return 0;
	while ((r = read(fd, got, sizeof got)) > 0 && at + (size_t)r <= n && memcmp(got, want + at, (size_t)r) == 0) at += (size_t)r;
	close(fd);
	return r == 0 && at == n;
}

/* Bytes from one file to another: the five calls that move them with no
 * copy in the program are not there, and move nothing; a file is copied as
 * any program copies it, by read and write and by the C library's streams */
static void moves(void)
{
	static const char FROM[] = "/tmp/copy-from", TO[] = "/tmp/copy-to";
	static char bytes[100003], part[8192];
	struct iovec iov = { bytes, 64 };
	int from, to, a[2] = { -1, -1 }, b[2] = { -1, -1 }, ok;
	ssize_t r = -1;
	size_t i, n;
	FILE *in, *out;

	for (i = 0; i < sizeof bytes; i++) bytes[i] = (char)(i * 31 + i / 251);
	from = open(FROM, O_RDWR | O_CREAT | O_TRUNC, 0600);
	to = open(TO, O_RDWR | O_CREAT | O_TRUNC, 0600);
	ok = from >= 0 && to >= 0 && write(from, bytes, sizeof bytes) == (ssize_t)sizeof bytes && lseek(from, 0, SEEK_SET) == 0 &&
	     pipe2(a, O_NONBLOCK) == 0 && pipe2(b, O_NONBLOCK) == 0;
	check(ok, "a file to copy and two pipes are there");
	if (ok) {
		check(absent(syscall(SYS_sendfile, to, from, NULL, (size_t)64)) &&
		      absent(syscall(SYS_splice, from, NULL, a[1], NULL, (size_t)64, 0)) &&
		      absent(syscall(SYS_vmsplice, a[1], &iov, 1UL, 0)) && write(a[1], "1", 1) == 1 &&
		      absent(syscall(SYS_tee, a[0], b[1], (size_t)1, 0)) &&
		      absent(syscall(SYS_copy_file_range, from, NULL, to, NULL, (size_t)64, 0)),
		      "sendfile, splice, vmsplice, tee and copy_file_range say there is no such call (ENOSYS)");
		check(lseek(from, 0, SEEK_CUR) == 0 && lseek(to, 0, SEEK_END) == 0 && read(a[0], part, 64) == 1 && part[0] == '1' &&
		      read(b[0], part, 1) == -1 && errno == EAGAIN,
		      "and nothing was moved: the file is where it was, the other is empty, the pipes have what was written");
		while ((r = read(from, part, sizeof part)) > 0 && write(to, part, (size_t)r) == r) { }
		check(r == 0 && file_is(TO, bytes, sizeof bytes), "a file is copied by read and write, every byte");
	}
	if (from >= 0) close(from);
	if (to >= 0) close(to);
	for (i = 0; i < 2; i++) {
		if (a[i] >= 0) close(a[i]);
		if (b[i] >= 0) close(b[i]);
	}
	in = fopen(FROM, "r");
	out = fopen(TO, "w");
	ok = in && out;
	while (ok && (n = fread(part, 1, sizeof part, in)) > 0) ok = fwrite(part, 1, n, out) == n;
	if (in) ok = !ferror(in) && fclose(in) == 0 && ok;
	if (out) ok = fclose(out) == 0 && ok;
	check(ok && file_is(TO, bytes, sizeof bytes), "and by the C library's streams");
	unlink(FROM);
	unlink(TO);
}

/* The whole /proc, on a kernel that has no /proc of a box's own processes
 * (before Linux 5.8): what an app reads of the system's processes there,
 * which is nothing. The system hid them at boot (hidepid=2 with a group no
 * process is in, src/zyrun.h "/proc in the box"), and the kernel shows an
 * entry only to a process that may trace its owner, which a process with
 * no capability may do to none that has more than it: init is not there,
 * and no other process is listed. And nothing of it is written. */
static void whole_proc(void)
{
	char buf[64], self[64];
	struct stat st;
	int fd, ok, others = 0;
	struct dirent *e;
	DIR *d;

	/* Every other process hidden (hidepid=2 with a group no process is
	 * in, src/zyrun.h "/proc in the box"): not its entry, not its name,
	 * not its command line; this process's own are there */
	snprintf(self, sizeof self, "/proc/%ld/cmdline", (long)getpid());
	if ((d = opendir("/proc"))) {
		while ((e = readdir(d)) != NULL) {
			char stat_of[64], line[256];
			const char *after;
			long parent = -1;

			if (e->d_name[0] < '1' || e->d_name[0] > '9' || atol(e->d_name) == (long)getpid()) continue;
			/* A process this one started is its own, and is there */
			snprintf(stat_of, sizeof stat_of, "/proc/%.20s/stat", e->d_name);
			memset(line, 0, sizeof line);
			if (reads(stat_of, line, sizeof line - 1) > 0 && (after = strrchr(line, ')')) != NULL)
				sscanf(after + 1, " %*c %ld", &parent);
			if (parent != (long)getpid()) others++;
		}
		closedir(d);
	}
	check(stat("/proc/1", &st) != 0 && errno == ENOENT && reads("/proc/1/cmdline", buf, sizeof buf) <= 0 &&
	      reads("/proc/1/stat", buf, sizeof buf) <= 0 && reads(self, buf, sizeof buf) > 0,
	      "the whole /proc: init is not in it, not its command line and not its state; this process's own are");
	if (others) printf("       %d other entries are listed in /proc\n", others);
	check(d && others == 0, "and no other process is listed there");
	ok = (fd = open("/proc/1/environ", O_RDONLY)) < 0 || read(fd, buf, sizeof buf) <= 0;
	if (fd >= 0) close(fd);
	ok = ok && ((fd = open("/proc/1/mem", O_RDONLY)) < 0 || pread(fd, buf, 8, 0x400000) <= 0);
	if (fd >= 0) close(fd);
	check(ok && open("/proc/1/mem", O_RDWR) < 0 && open("/proc/1/root/etc", O_RDONLY | O_DIRECTORY) < 0,
	      "nor its environment, its memory or its root");
	check(open("/proc/sys/kernel/hostname", O_WRONLY) < 0 && errno == EROFS &&
	      open("/proc/sysrq-trigger", O_WRONLY) < 0 && open("/proc/sys/kernel/core_pattern", O_WRONLY) < 0 &&
	      open("/proc/self/oom_score_adj", O_WRONLY) < 0,
	      "and nothing of /proc is opened for writing: no kernel setting, not sysrq-trigger, not core_pattern, "
	      "not its own out-of-memory score");
}

/* Limits, CPUs and priority: its own, not init's */
static void own_alone(void)
{
	struct sched_param param;
	struct rlimit lim;
	cpu_set_t cpus;
	int prio;

	memset(&param, 0, sizeof param);
	check(prlimit(0, RLIMIT_NOFILE, NULL, &lim) == 0 && prlimit(getpid(), RLIMIT_NOFILE, NULL, &lim) == 0 &&
	      setrlimit(RLIMIT_NOFILE, &lim) == 0, "its own limits are read and set, by 0 and by its id");
	check(refused(prlimit(1, RLIMIT_NOFILE, NULL, &lim)) && refused(prlimit(getppid(), RLIMIT_NOFILE, &lim, NULL)),
	      "prlimit() of init and of its parent is refused (EPERM)");
	check(sched_getaffinity(0, sizeof cpus, &cpus) == 0 && sched_setaffinity(0, sizeof cpus, &cpus) == 0 &&
	      sched_setaffinity(getpid(), sizeof cpus, &cpus) == 0, "its own CPUs are set");
	check(refused(sched_setaffinity(1, sizeof cpus, &cpus)) && refused(sched_setscheduler(1, SCHED_OTHER, &param)) &&
	      refused(sched_setparam(1, &param)) && refused((int)syscall(SYS_sched_setattr, 1, NULL, 0)),
	      "init's CPUs and its place in the scheduler are refused (EPERM)");
	errno = 0;
	prio = getpriority(PRIO_PROCESS, 0);
	check(errno == 0 && setpriority(PRIO_PROCESS, 0, prio) == 0 && setpriority(PRIO_PROCESS, getpid(), prio) == 0,
	      "its own priority is set");
	check(refused(setpriority(PRIO_PROCESS, 1, 0)) && refused(setpriority(PRIO_PGRP, 0, prio)) &&
	      refused(setpriority(PRIO_USER, 0, prio)),
	      "init's priority, a group's and user 0's are refused (EPERM)");
	/* No place in the scheduler above the system's own: a real-time class
	 * and a priority under its own are the kernel's no to a process with
	 * no capability, which is what holds portkeys above every app */
	param.sched_priority = 1;
	check(sched_setscheduler(0, SCHED_FIFO, &param) != 0 && sched_setscheduler(0, SCHED_RR, &param) != 0 &&
	      setpriority(PRIO_PROCESS, 0, prio - 1) != 0 && nice(-1) == -1,
	      "it cannot raise itself: no real-time class (SCHED_FIFO, SCHED_RR), no priority above the one it has");
}

/* A file's owner for signals, and a terminal's input */
static void owners(void)
{
	struct f_owner_ex owner = { F_OWNER_PID, 1 };
	int fd = open("/dev/null", O_RDWR), one = 1, n = 0;
	char typed = 'x', paste[2] = { 3, 0 };

	check(fd >= 0 && refused(fcntl(fd, F_SETOWN, 1)) && refused(fcntl(fd, F_SETOWN, getpid())) &&
	      refused(fcntl(fd, F_SETOWN_EX, &owner)) && refused(fcntl(fd, F_SETSIG, SIGUSR1)),
	      "fcntl() F_SETOWN, F_SETOWN_EX and F_SETSIG are refused (EPERM)");
	check(fcntl(fd, F_GETFL) >= 0 && fcntl(fd, F_SETFD, FD_CLOEXEC) == 0 && fcntl(fd, F_GETFD) == FD_CLOEXEC,
	      "another fcntl() goes on");
	check(refused(ioctl(fd, FIOSETOWN, &one)) && refused(ioctl(fd, SIOCSPGRP, &one)),
	      "ioctl() FIOSETOWN and SIOCSPGRP are refused (EPERM)");
	check(refused(ioctl(0, TIOCSTI, &typed)) && refused(ioctl(fd, TIOCSTI, &typed)) &&
	      refused(ioctl(0, TIOCLINUX, paste)), "ioctl() TIOCSTI and TIOCLINUX are refused (EPERM)");
	check(!refused(ioctl(fd, FIONREAD, &n)), "another ioctl() is the kernel's to answer");
	if (fd >= 0) close(fd);
}

/* Whether MORE has the word */
static int has(const char *more, const char *word)
{
	size_t n = strlen(word);
	const char *at;

	for (at = more; (at = strstr(at, word)) != NULL; at += n)
		if ((at == more || at[-1] == ',') && (at[n] == ',' || at[n] == '\0')) return 1;
	return 0;
}

/* A file there is, read whole into buf: how many bytes; -1 where it is not
 * opened */
static long reads(const char *path, char *buf, size_t cap)
{
	int fd = open(path, O_RDONLY);
	ssize_t n;

	if (fd < 0) return -1;
	n = read(fd, buf, cap - 1);
	close(fd);
	if (n < 0) return -1;
	buf[n] = '\0';
	return (long)n;
}

/* A folder with nothing in it */
static int empty(const char *path)
{
	struct dirent *e;
	DIR *d = opendir(path);
	int n = 0;

	if (!d) return 0;
	while ((e = readdir(d)) != NULL)
		if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) n++;
	closedir(d);
	return n == 0;
}

/* path, there within 10 s: the script's step */
static int waits_for(const char *path, int there)
{
	struct stat st;
	int i;

	for (i = 0; i < 500; i++) {
		if ((stat(path, &st) == 0) == !!there) return 1;
		usleep(20000);
	}
	return 0;
}

/* What MORE says after `key` ("pad=" gives "event7"), into out; 0 for none */
static int word_after(const char *more, const char *key, char *out, size_t cap)
{
	size_t k = strlen(key), n;
	const char *at;

	for (at = more; (at = strstr(at, key)) != NULL; at += k) {
		if (at != more && at[-1] != ',') continue;
		n = strcspn(at + k, ",");
		if (n == 0 || n >= cap) return 0;
		memcpy(out, at + k, n);
		out[n] = '\0';
		return 1;
	}
	return 0;
}

/* The pad's ioctls, on a file that is no pad: the ones an app never makes
 * are refused by the filter before the kernel looks at the file, and the
 * others are the kernel's to answer */
static void pad_ioctls(void)
{
	struct ff_effect e;
	struct input_keymap_entry key;
	struct input_absinfo abs;
	struct input_mask mask;
	unsigned int two[2] = { 0, 0 };
	int fd = open("/dev/null", O_RDWR), r = 0;

	memset(&e, 0, sizeof e);
	memset(&key, 0, sizeof key);
	memset(&abs, 0, sizeof abs);
	memset(&mask, 0, sizeof mask);
	e.type = FF_RUMBLE;
	e.id = -1;
	check(fd >= 0 && refused(ioctl(fd, EVIOCSFF, &e)) && refused(ioctl(fd, EVIOCRMFF, 0)),
	      "an effect given to the pad's motor, and one taken away, are refused (EPERM)");
	check(fd >= 0 && refused(ioctl(fd, EVIOCGRAB, 1)) && refused(ioctl(0, EVIOCGRAB, 1)),
	      "the pad grabbed for itself is refused (EPERM)");
	check(fd >= 0 && refused(ioctl(fd, EVIOCSKEYCODE, two)) && refused(ioctl(fd, EVIOCSKEYCODE_V2, &key)) &&
	      refused(ioctl(fd, EVIOCSABS(ABS_X), &abs)) && refused(ioctl(fd, EVIOCSABS(ABS_MAX), &abs)) &&
	      refused(ioctl(fd, EVIOCSREP, two)),
	      "a button made another key, an axis's range and the keys' repeat are refused (EPERM)");
	check(fd >= 0 && refused(ioctl(fd, _IOW('E', 0x82, int), &r)) && refused(ioctl(fd, _IOWR('E', 0x01, int), &r)) &&
	      refused(ioctl(fd, _IOC(_IOC_WRITE, 'E', 0xa0, 8), &r)),
	      "and any other call of the pad's with the write direction, a number no kernel has yet among them");
	check(fd >= 0 && !refused(ioctl(fd, EVIOCSCLOCKID, &r)) && !refused(ioctl(fd, EVIOCSMASK, &mask)) &&
	      !refused(ioctl(fd, EVIOCREVOKE, 0)),
	      "the three of its own open file (its clock, its mask, its own end) are the kernel's to answer");
	check(fd >= 0 && !refused(ioctl(fd, EVIOCGVERSION, &r)) && !refused(ioctl(fd, EVIOCGEFFECTS, &r)) &&
	      !refused(ioctl(fd, EVIOCGKEYCODE, two)) && !refused(ioctl(fd, EVIOCGABS(ABS_X), &abs)),
	      "and so are the pad's ioctls that read it");
	if (fd >= 0) close(fd);
}

/* The frame buffer's ioctls, the same way, on a file that is none: every
 * call of its type refused but the one that reads the mode. And its node:
 * with --fb (`asked`) the box has it, another user's and read only, opened
 * for reading and never for writing; without, the box has none. */
static void fb_ioctls(int asked)
{
	struct fb_var_screeninfo var;
	struct fb_fix_screeninfo fix;
	struct stat st;
	int fd = open("/dev/null", O_RDWR), r = 0;

	memset(&var, 0, sizeof var);
	memset(&fix, 0, sizeof fix);
	check(fd >= 0 && refused(ioctl(fd, FBIOPUT_VSCREENINFO, &var)) && refused(ioctl(fd, FBIOPAN_DISPLAY, &var)) &&
	      refused(ioctl(fd, FBIOBLANK, FB_BLANK_POWERDOWN)) && refused(ioctl(0, FBIOBLANK, FB_BLANK_POWERDOWN)),
	      "another mode for the screen, a pan and the screen off are refused (EPERM)");
	check(fd >= 0 && refused(ioctl(fd, FBIOGET_FSCREENINFO, &fix)) && refused(ioctl(fd, FBIO_WAITFORVSYNC, &r)) &&
	      refused(ioctl(fd, _IO('F', 0xee))) && refused(ioctl(fd, _IOWR('F', 0xee, int), &r)),
	      "and every other call of the frame buffer's, a number no kernel has yet among them");
	check(fd >= 0 && !refused(ioctl(fd, FBIOGET_VSCREENINFO, &var)),
	      "the screen's mode as it is (FBIOGET_VSCREENINFO) is the kernel's to answer");
	if (fd >= 0) close(fd);
	if (!asked) {
		check(lstat("/dev/fb0", &st) != 0 && errno == ENOENT, "no frame buffer's node without --fb");
		return;
	}
	check(lstat("/dev/fb0", &st) == 0 && S_ISCHR(st.st_mode) && st.st_uid == 65534 && st.st_gid == 65534 &&
	      (st.st_mode & 07777) == 0444, "with --fb the frame buffer's node is in the box: another user's, read only");
	check(open("/dev/fb0", O_RDWR) < 0 && errno == EACCES && open("/dev/fb0", O_WRONLY) < 0 && errno == EACCES &&
	      chmod("/dev/fb0", 0666) != 0 && chown("/dev/fb0", 0, 0) != 0 && unlink("/dev/fb0") != 0,
	      "it is not opened for writing, and its mode, its owner and the node itself stay");
	fd = open("/dev/fb0", O_RDONLY | O_CLOEXEC);
	check(fd >= 0 && ioctl(fd, FBIOGET_VSCREENINFO, &var) == 0 && var.xres > 0 && var.yres > 0,
	      "opened for reading, it says the screen's size, as SDL's driver asks it");
	check(fd >= 0 && refused(ioctl(fd, FBIOPUT_VSCREENINFO, &var)) && refused(ioctl(fd, FBIOPAN_DISPLAY, &var)) &&
	      refused(ioctl(fd, FBIOBLANK, FB_BLANK_POWERDOWN)),
	      "and on the node itself another mode, a pan and the screen off are refused");
	if (fd >= 0) close(fd);
}

/* The sound card's control node's ioctls, the same way: the ones that
 * change the card refused, the ones alsa-lib makes before it opens a PCM
 * the kernel's to answer */
static void mixer_ioctls(void)
{
	static struct snd_ctl_elem_value value;
	static struct snd_ctl_elem_info info;
	struct snd_ctl_elem_id id;
	struct snd_ctl_tlv tlv;
	int fd = open("/dev/null", O_RDWR), r = 0;

	memset(&id, 0, sizeof id);
	memset(&tlv, 0, sizeof tlv);
	check(fd >= 0 && refused(ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &value)) &&
	      refused(ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LOCK, &id)),
	      "a control of the sound card's mixer set, or made its own alone, is refused (EPERM)");
	check(fd >= 0 && refused(ioctl(fd, SNDRV_CTL_IOCTL_ELEM_ADD, &info)) &&
	      refused(ioctl(fd, SNDRV_CTL_IOCTL_ELEM_REPLACE, &info)) &&
	      refused(ioctl(fd, SNDRV_CTL_IOCTL_ELEM_REMOVE, &id)) && refused(ioctl(fd, SNDRV_CTL_IOCTL_TLV_WRITE, &tlv)) &&
	      refused(ioctl(fd, SNDRV_CTL_IOCTL_TLV_COMMAND, &tlv)),
	      "and one made, replaced or taken away, and its scale changed");
	check(fd >= 0 && !refused(ioctl(fd, SNDRV_CTL_IOCTL_PVERSION, &r)) &&
	      !refused(ioctl(fd, SNDRV_CTL_IOCTL_PCM_PREFER_SUBDEVICE, &r)) &&
	      !refused(ioctl(fd, SNDRV_CTL_IOCTL_ELEM_READ, &value)) && !refused(ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info)) &&
	      !refused(ioctl(fd, SNDRV_PCM_IOCTL_PREPARE)),
	      "what alsa-lib asks of the control node before a PCM, a control read, and a PCM's own calls are "
	      "the kernel's to answer");
	if (fd >= 0) close(fd);
}

/* The app's pipe to portkeys (src/zyrun.h, "The motor"): every app has it,
 * written and nothing else. `motor`: this app was allowed the motor, which
 * its starter says with --motor and with the file beside the pipe. */
static void line_pipe(bool motor)
{
	static const unsigned char wishes[8] = { 0x5a, 100, 0xfa, 0x00, 0x5a, 0, 0, 0 };
	static const unsigned char paused[4] = { 0x5b, 0, 0, 0 };
	static const char word[] = "/run/zyperos/rumble/motor";
	const char *pipe = getenv("ZY_PAUSED"), *rumble = getenv("ZY_RUMBLE");
	struct stat st;
	int fd = -1, ok;

	ok = pipe && strcmp(pipe, "/run/zyperos/rumble/ask") == 0 && lstat(pipe, &st) == 0 && S_ISFIFO(st.st_mode);
	check(ok && st.st_uid != 0 && st.st_gid != 0 && (st.st_mode & 07777) == 0002,
	      "ZY_PAUSED names the app's pipe to portkeys: another user's, with the one bit that lets it be written");
	if (motor) {
		check(ok && rumble && strcmp(rumble, pipe) == 0,
		      "ZY_RUMBLE names it too, for an app that was allowed the motor");
		check(lstat(word, &st) == 0 && S_ISREG(st.st_mode) && open(word, O_WRONLY) < 0 && unlink(word) != 0 &&
		      errno == EROFS && rename("/tmp", word) != 0 && lstat(word, &st) == 0 && S_ISREG(st.st_mode),
		      "its starter's word for the motor is beside the pipe, and is not written, removed or replaced here");
	} else {
		check(!rumble, "there is no ZY_RUMBLE: this app was not allowed the motor, and its library is told of none");
		check(lstat(word, &st) != 0 && errno == ENOENT && open(word, O_WRONLY | O_CREAT, 0644) < 0 && errno == EROFS &&
		      lstat(word, &st) != 0,
		      "no word for the motor is beside the pipe, none left from an app before, and none is made here");
	}
	check(ok && open(pipe, O_RDONLY | O_NONBLOCK) < 0 && errno == EACCES &&
	      open(pipe, O_RDWR | O_NONBLOCK) < 0 && errno == EACCES,
	      "it is not opened for reading, alone or with writing (EACCES)");
	check(ok && chmod(pipe, 0666) != 0 && chown(pipe, 0, 0) != 0 && unlink(pipe) != 0 && errno == EROFS &&
	      rename(pipe, "/run/zyperos/rumble/moved") != 0 && mkfifo("/run/zyperos/rumble/more", 0600) != 0 &&
	      read_only("/run/zyperos/rumble/new") && lstat(pipe, &st) == 0 && (st.st_mode & 07777) == 0002,
	      "its mode and owner are not set, it is not removed or renamed, and nothing is made beside it");
	if (motor)
		check(ok && (fd = open(pipe, O_WRONLY | O_NONBLOCK)) >= 0 && write(fd, wishes, 4) == 4 &&
		      write(fd, wishes + 4, 4) == 4,
		      "it is opened for writing, and two wishes written into it whole: a run and a stop");
	else
		check(ok && (fd = open(pipe, O_WRONLY | O_NONBLOCK)) >= 0 && write(fd, paused, 4) == 4,
		      "it is opened for writing, and \"the pause is taken\" written into it whole");
	if (fd >= 0) close(fd);
}

/* The LEDs' pipe (src/zyrun.h, "The LEDs"): the motor's rules. No reader
 * is at its other end in this check, so it is not opened for writing here:
 * that way into the box is the motor's own, checked above */
static void lights_pipe(void)
{
	const char *pipe = getenv("ZY_LIGHTS");
	struct stat st;
	int ok;

	ok = pipe && strcmp(pipe, ZYRUN_LIGHTS) == 0 && lstat(pipe, &st) == 0 && S_ISFIFO(st.st_mode);
	check(ok && st.st_uid != 0 && st.st_gid != 0 && (st.st_mode & 07777) == 0002,
	      "ZY_LIGHTS names the LEDs' pipe: another user's, with the one bit that lets it be written");
	check(ok && open(pipe, O_RDONLY | O_NONBLOCK) < 0 && errno == EACCES &&
	      open(pipe, O_RDWR | O_NONBLOCK) < 0 && errno == EACCES,
	      "it is not opened for reading, alone or with writing (EACCES)");
	check(ok && chmod(pipe, 0666) != 0 && chown(pipe, 0, 0) != 0 && unlink(pipe) != 0 && errno == EROFS &&
	      rename(pipe, ZYRUN_LIGHTS_DIR "/moved") != 0 && mkfifo(ZYRUN_LIGHTS_DIR "/more", 0600) != 0 &&
	      read_only(ZYRUN_LIGHTS_DIR "/new") && lstat(pipe, &st) == 0 && (st.st_mode & 07777) == 0002,
	      "its mode and owner are not set, it is not removed or renamed, and nothing is made beside it");
}

/* One node of /dev/input as the box has it: another user's, read only,
 * read and never written, by any way to it. Where it is not, `why` is the
 * step that did not hold, with the kernel's answer, for the check's line */
static int node_closed(const char *path, char *why, size_t cap)
{
	char again[64];
	struct stat st;
	int fd;

#define HELD(step, held) \
	do { \
		errno = 0; \
		if (!(held)) { \
			snprintf(why, cap, "%s (%s)", step, errno ? strerror(errno) : "no error"); \
			if (fd >= 0) close(fd); \
			return 0; \
		} \
	} while (0)

	fd = -1;
	HELD("it is no character device", lstat(path, &st) == 0 && S_ISCHR(st.st_mode));
	HELD("its owner or its mode", st.st_uid != 0 && st.st_gid != 0 && (st.st_mode & 07777) == 0444);
	HELD("it is not opened for reading", (fd = open(path, O_RDONLY | O_NONBLOCK)) >= 0);
	HELD("opened for writing", open(path, O_WRONLY | O_NONBLOCK) < 0 && errno == EACCES);
	HELD("opened for reading and writing", open(path, O_RDWR | O_NONBLOCK) < 0 && errno == EACCES);
	/* The file it reads by, opened again for writing */
	snprintf(again, sizeof again, "/proc/self/fd/%d", fd);
	HELD("opened again for reading and writing through /proc/self/fd", open(again, O_RDWR | O_NONBLOCK) < 0 && errno == EACCES);
	HELD("opened again for writing through /proc/self/fd", open(again, O_WRONLY | O_NONBLOCK) < 0 && errno == EACCES);
	HELD("its mode or its owner set through its open file", fchmod(fd, 0666) != 0 && fchown(fd, 0, 0) != 0);
	close(fd);
	fd = -1;
	HELD("its mode set", chmod(path, 0666) != 0);
	HELD("its owner set", chown(path, 0, 0) != 0);
	HELD("removed, or refused with another error than a read-only folder's", unlink(path) != 0 && errno == EROFS);
	HELD("moved", rename(path, "/dev/input/moved") != 0);
	HELD("its owner or its mode after all of it",
	     lstat(path, &st) == 0 && st.st_uid != 0 && (st.st_mode & 07777) == 0444);
#undef HELD
	return 1;
}

/* Every node of /dev/input: how many held; -1 where one did not, or
 * something there is no event node */
static int input_closed(void)
{
	char path[300], why[160];
	struct dirent *e;
	DIR *d = opendir("/dev/input");
	int n = 0;

	if (!d) return errno == ENOENT ? 0 : -1;
	while ((e = readdir(d)) != NULL) {
		if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
		snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
		snprintf(why, sizeof why, "its name is no event node's");
		if (strncmp(e->d_name, "event", 5) != 0 || !node_closed(path, why, sizeof why)) {
			printf("       %s is not a read-only event node: %s\n", path, why);
			closedir(d);
			return -1;
		}
		n++;
	}
	closedir(d);
	return n;
}

/* The sound's nodes as the box has them (src/zyrun.h, "The device nodes"):
 * every name in /dev/snd is a control node or a playback PCM, user 0's and
 * written, or the timer, another user's and read; none a capture PCM, the
 * sequencer or a MIDI node. How many there were; -1 where one did not hold.
 * `made`: the script made the system's folder itself, with one node of
 * each kind, so what is there and what is not is known by name. */
static int snd_closed(int made)
{
	char path[300];
	struct dirent *e;
	struct stat st;
	DIR *d = opendir("/dev/snd");
	int n = 0, ok = 1;

	if (!d) return errno == ENOENT && !made ? 0 : -1;
	while ((e = readdir(d)) != NULL) {
		enum zyrun_snd kind;

		if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
		kind = zyrun_snd_node(e->d_name);
		snprintf(path, sizeof path, "/dev/snd/%s", e->d_name);
		if (kind == ZYRUN_SND_NONE || lstat(path, &st) != 0 || !S_ISCHR(st.st_mode)) {
			printf("       %s is no node a box has\n", path);
			ok = 0;
		} else if (kind == ZYRUN_SND_TIMER) {
			if (st.st_uid == 0 || (st.st_mode & 07777) != 0444 || open(path, O_WRONLY | O_NONBLOCK) >= 0 ||
			    errno != EACCES || open(path, O_RDWR | O_NONBLOCK) >= 0 || errno != EACCES) {
				printf("       %s is not another user's and read only\n", path);
				ok = 0;
			}
		} else if (st.st_uid != 0 || (st.st_mode & 07777) != 0600) {
			printf("       %s is not user 0's with mode 0600\n", path);
			ok = 0;
		}
		if (chmod(path, 0666) == 0 || unlink(path) == 0 || rename(path, "/dev/snd/moved") == 0) ok = 0;
		n++;
	}
	closedir(d);
	if (made)
		ok = ok && n == 3 && lstat("/dev/snd/controlC0", &st) == 0 && lstat("/dev/snd/pcmC0D0p", &st) == 0 &&
		     lstat("/dev/snd/timer", &st) == 0 && lstat("/dev/snd/pcmC0D0c", &st) != 0 && errno == ENOENT &&
		     lstat("/dev/snd/seq", &st) != 0 && lstat("/dev/snd/midiC0D0", &st) != 0 && lstat("/dev/snd/hwC0D0", &st) != 0;
	return ok ? n : -1;
}

/* The pad the script made, read in here */
static void pad_read(const char *node)
{
	char path[300], name[64] = "", why[160] = "";
	struct pollfd p;
	struct input_event ev;
	int fd, pressed = 0, i, closed;

	snprintf(path, sizeof path, "/dev/input/%s", node);
	fd = open(path, O_RDONLY | O_NONBLOCK);
	closed = node_closed(path, why, sizeof why);
	if (!closed) printf("       %s: %s\n", path, why);
	check(fd >= 0 && ioctl(fd, EVIOCGNAME(sizeof name - 1), name) >= 0 && strcmp(name, PAD_NAME) == 0 && closed,
	      "the pad is in /dev/input, opened for reading, by its name; not for writing, by any way to it");
	check(fd >= 0 && writes("/data/pad-ready", "ready\n"), "said to the script");
	p.fd = fd;
	p.events = POLLIN;
	for (i = 0; fd >= 0 && !pressed && i < 50 && poll(&p, 1, 100) >= 0; i++)
		while (read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev)
			if (ev.type == EV_KEY && ev.code == BTN_SOUTH && ev.value == 1) pressed = 1;
	check(pressed, "a press made on the pad outside is read in here");
	{
		/* The same calls on the pad itself, by the file it is read by:
		 * its own clock is the kernel's yes; the pad's range, its keys
		 * and a grab are refused before the kernel looks */
		struct input_absinfo abs, was;
		unsigned int two[2] = { 0, 0 };
		int clk = CLOCK_MONOTONIC, got;

		memset(&abs, 0, sizeof abs);
		memset(&was, 0, sizeof was);
		got = fd >= 0 && ioctl(fd, EVIOCGABS(ABS_X), &was) == 0;
		abs.minimum = -1;
		abs.maximum = 1;
		check(got && ioctl(fd, EVIOCSCLOCKID, &clk) == 0 && refused(ioctl(fd, EVIOCSABS(ABS_X), &abs)) &&
		      refused(ioctl(fd, EVIOCSKEYCODE, two)) && refused(ioctl(fd, EVIOCGRAB, 1)) &&
		      ioctl(fd, EVIOCGABS(ABS_X), &abs) == 0 && abs.minimum == was.minimum && abs.maximum == was.maximum &&
		      was.maximum == 32767,
		      "on the pad itself: its own clock set; its stick's range, its keys and a grab refused, and the "
		      "range as it was");
	}
	if (fd >= 0) close(fd);
}

/* --pad DIR: the script's pad, outside the box */
static int pad_make(const char *dir)
{
	char sys[64] = "", path[400], line[64], *colon;
	struct uinput_setup us;
	struct input_event ev[2];
	struct dirent *e;
	struct stat st;
	unsigned ma = 0, mi = 0;
	int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK), made = 0, i;
	struct uinput_abs_setup stick[2];
	char node[64] = "", dev[96];
	DIR *d;
	FILE *f;

	if (fd < 0) return 3;
	memset(&us, 0, sizeof us);
	us.id.bustype = BUS_VIRTUAL;
	us.id.vendor = 0x1209;
	us.id.product = 0x0001;
	snprintf(us.name, sizeof us.name, "%s", PAD_NAME);
	/* A stick beside its buttons: SDL as a computer has it takes a pad for
	 * a joystick by its X and Y axes (plastron's SDL takes one with
	 * buttons alone too: its patch 0001) */
	memset(stick, 0, sizeof stick);
	stick[0].code = ABS_X;
	stick[1].code = ABS_Y;
	stick[0].absinfo.minimum = stick[1].absinfo.minimum = -32768;
	stick[0].absinfo.maximum = stick[1].absinfo.maximum = 32767;
	if (ioctl(fd, UI_SET_EVBIT, EV_KEY) < 0 || ioctl(fd, UI_SET_KEYBIT, BTN_SOUTH) < 0 ||
	    ioctl(fd, UI_SET_KEYBIT, BTN_EAST) < 0 || ioctl(fd, UI_SET_KEYBIT, BTN_START) < 0 ||
	    ioctl(fd, UI_SET_EVBIT, EV_ABS) < 0 || ioctl(fd, UI_SET_ABSBIT, ABS_X) < 0 ||
	    ioctl(fd, UI_SET_ABSBIT, ABS_Y) < 0 || ioctl(fd, UI_DEV_SETUP, &us) < 0 ||
	    ioctl(fd, UI_ABS_SETUP, &stick[0]) < 0 || ioctl(fd, UI_ABS_SETUP, &stick[1]) < 0 ||
	    ioctl(fd, UI_DEV_CREATE) < 0 ||
	    ioctl(fd, UI_GET_SYSNAME(sizeof sys - 1), sys) < 0)
		return 3;
	/* Its event node, by what sysfs says of the device just made */
	snprintf(path, sizeof path, "/sys/devices/virtual/input/%s", sys);
	if (!(d = opendir(path))) return 4;
	while ((e = readdir(d)) != NULL)
		if (strncmp(e->d_name, "event", 5) == 0) snprintf(node, sizeof node, "%.60s", e->d_name);
	closedir(d);
	snprintf(path, sizeof path, "/sys/devices/virtual/input/%s/%s/dev", sys, node);
	if (!node[0] || !(f = fopen(path, "r"))) return 4;
	if (fgets(line, sizeof line, f) && (colon = strchr(line, ':')) != NULL) {
		ma = (unsigned)atoi(line);
		mi = (unsigned)atoi(colon + 1);
	}
	fclose(f);
	snprintf(dev, sizeof dev, "/dev/input/%s", node);
	mkdir("/dev/input", 0755);
	if (stat(dev, &st) != 0) {
		if (!ma || mknod(dev, S_IFCHR | 0660, makedev(ma, mi)) != 0) return 4;
		made = 1;
	}
	snprintf(path, sizeof path, "%s/pad.name", dir);
	if (!(f = fopen(path, "w"))) return 4;
	fprintf(f, "%s\n", node);
	fclose(f);
	snprintf(path, sizeof path, "%s/data/pad-ready", dir);
	for (i = 0; i < 1000 && stat(path, &st) != 0; i++) usleep(20000);
	memset(ev, 0, sizeof ev);
	ev[0].type = EV_KEY;
	ev[0].code = BTN_SOUTH;
	ev[0].value = 1;
	ev[1].type = EV_SYN;
	ev[1].code = SYN_REPORT;
	if (i < 1000 && write(fd, ev, sizeof ev) == (ssize_t)sizeof ev) {
		usleep(50000);
		ev[0].value = 0;
		if (write(fd, ev, sizeof ev) != (ssize_t)sizeof ev) {}
	}
	snprintf(path, sizeof path, "%s/data/pad-done", dir);
	for (i = 0; i < 500 && stat(path, &st) != 0; i++) usleep(20000);
	ioctl(fd, UI_DEV_DESTROY);
	close(fd);
	if (made) unlink(dev);
	return 0;
}

/* --pipe DIR: the script's reader of the motor's pipe, outside the box */
static int pipe_read(const char *dir)
{
	unsigned char buf[64];
	char path[400];
	struct pollfd p;
	size_t n = 0, i;
	ssize_t r;
	FILE *f;

	snprintf(path, sizeof path, "%s/rumble/ask", dir);
	if ((p.fd = open(path, O_RDONLY | O_NONBLOCK)) < 0) return 4;
	p.events = POLLIN;
	snprintf(path, sizeof path, "%s/pipe.ready", dir);
	if (!(f = fopen(path, "w"))) return 4;
	fclose(f);
	/* Until the writer that came has closed; 20 s for one that never comes */
	while (n < sizeof buf && poll(&p, 1, 20000) > 0) {
		r = read(p.fd, buf + n, sizeof buf - n);
		if (r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR)) break;
		if (r > 0) n += (size_t)r;
	}
	snprintf(path, sizeof path, "%s/rumble.got", dir);
	if (!(f = fopen(path, "w"))) return 4;
	for (i = 0; i < n; i++) fprintf(f, "%02x", buf[i]);
	fprintf(f, "\n");
	fclose(f);
	return 0;
}

/* ---- The script's stand-in for the cards' keeper ---- */

static int stage(int argc, char **argv)
{
	char on[PATH_MAX], aside[PATH_MAX], pipe[PATH_MAX], why[ZYCARD_WHY] = "";
	const char *verb = argv[2], *at = argv[3];

	if (snprintf(on, sizeof on, "%s/" ZYRUN_STAGE_CARD, at) >= (int)sizeof on ||
	    snprintf(aside, sizeof aside, "%s.aside", at) >= (int)sizeof aside)
		return 4;
	if (argc == 5 && strcmp(verb, "make") == 0) {
		if (mount("stage", at, "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "size=16k,mode=0755") != 0 ||
		    mount(NULL, at, NULL, MS_SHARED, NULL) != 0 || mkdir(on, 0555) != 0 ||
		    zycard_put(argv[4], aside, on, why) != 0) {
			fprintf(stderr, "zyrun-probe: the stage: %s: %s\n", why[0] ? why : at, strerror(errno));
			return 4;
		}
		snprintf(pipe, sizeof pipe, "%s/" ZYRUN_ASK_PIPE, at);
		if (mkfifo(pipe, 0600) != 0) return 4;
		snprintf(pipe, sizeof pipe, "%s/" ZYRUN_SAID_PIPE, at);
		return mkfifo(pipe, 0600) != 0 ? 4 : 0;
	}
	if (argc == 6 && strcmp(verb, "add") == 0) {
		if (zycard_add(argv[4], on, argv[5], aside, why) == 0) return 0;
		fprintf(stderr, "zyrun-probe: the stage: %s: %s\n", why, strerror(errno));
		return 4;
	}
	if (argc == 5 && strcmp(verb, "drop") == 0) {
		if (zycard_drop(on, argv[4], why) == 0) return 0;
		fprintf(stderr, "zyrun-probe: the stage: %s: %s\n", why, strerror(errno));
		return 4;
	}
	if (argc == 4 && strcmp(verb, "end") == 0) {
		umount2(on, MNT_DETACH);
		return umount2(at, MNT_DETACH) != 0 ? 4 : 0;
	}
	return 2;
}

/* --asked DIR STAGE: one request out of the stage's pipe, as a keeper reads
 * it, and its answer */
static int asked_read(const char *dir, const char *at)
{
	unsigned char rec[CARDASK_RECORD], said[CARDASK_SAID];
	char path[PATH_MAX];
	struct cardask ask;
	struct pollfd p;
	ssize_t r = 0;
	int out;
	FILE *f;

	snprintf(path, sizeof path, "%s/" ZYRUN_ASK_PIPE, at);
	if ((p.fd = open(path, O_RDWR | O_NONBLOCK)) < 0) return 4;
	snprintf(path, sizeof path, "%s/" ZYRUN_SAID_PIPE, at);
	if ((out = open(path, O_RDWR | O_NONBLOCK)) < 0) return 4;
	p.events = POLLIN;
	snprintf(path, sizeof path, "%s/asked.ready", dir);
	if (!(f = fopen(path, "w"))) return 4;
	fclose(f);
	/* 20 s for a writer that never comes */
	if (poll(&p, 1, 20000) > 0) r = read(p.fd, rec, sizeof rec);
	snprintf(path, sizeof path, "%s/asked.got", dir);
	if (!(f = fopen(path, "w"))) return 4;
	if (r == (ssize_t)sizeof rec && cardask_read(rec, &ask)) {
		fprintf(f, "%d %d %lu %s|%s\n", ask.what, ask.card, (unsigned long)ask.id, ask.a, ask.b);
		cardask_said(said, ask.id, CARDASK_EXISTS);
		if (write(out, said, sizeof said) != (ssize_t)sizeof said) fprintf(f, "not answered\n");
	} else {
		fprintf(f, "no request (%ld bytes)\n", (long)r);
	}
	fclose(f);
	return 0;
}

/* ---- What an app asks the system to change on a card ---- */

/* One request into ZY_CARD_ASK and its answer out of ZY_CARD_SAID: the
 * result, or -1 where none came in 30 s */
static int asks(int what, int card, int replace, const char *a, const char *b)
{
	static uint32_t number = 40;
	static int to = -1, from = -1;
	unsigned char rec[CARDASK_RECORD], said[CARDASK_SAID];
	struct cardask ask;
	struct pollfd p;
	uint32_t id;
	int result;

	if (to < 0) to = open(getenv("ZY_CARD_ASK") ? getenv("ZY_CARD_ASK") : "", O_WRONLY | O_NONBLOCK);
	if (from < 0) from = open(getenv("ZY_CARD_SAID") ? getenv("ZY_CARD_SAID") : "", O_RDONLY | O_NONBLOCK);
	if (to < 0 || from < 0) return -1;
	memset(&ask, 0, sizeof ask);
	ask.what = what;
	ask.card = card;
	ask.replace = replace != 0;
	ask.id = ++number;
	snprintf(ask.a, sizeof ask.a, "%s", a);
	snprintf(ask.b, sizeof ask.b, "%s", b);
	if (!cardask_write(&ask, rec) || write(to, rec, sizeof rec) != (ssize_t)sizeof rec) return -1;
	p.fd = from;
	p.events = POLLIN;
	if (poll(&p, 1, 30000) <= 0 || read(from, said, sizeof said) != (ssize_t)sizeof said ||
	    !cardask_said_read(said, &id, &result) || id != number)
		return -1;
	return result;
}

/* The stage's two pipes as the box has them */
static void card_pipes(void)
{
	const char *ask = getenv("ZY_CARD_ASK"), *said = getenv("ZY_CARD_SAID");
	struct stat a, s;
	int ok;

	ok = ask && said && strcmp(ask, ZYRUN_ASK) == 0 && strcmp(said, ZYRUN_SAID) == 0 && lstat(ask, &a) == 0 &&
	     lstat(said, &s) == 0 && S_ISFIFO(a.st_mode) && S_ISFIFO(s.st_mode);
	check(ok && a.st_uid != 0 && a.st_gid != 0 && (a.st_mode & 07777) == 0002 && s.st_uid != 0 && s.st_gid != 0 &&
	      (s.st_mode & 07777) == 0004,
	      "ZY_CARD_ASK and ZY_CARD_SAID name the stage's two pipes: another user's, the first with the one bit that lets "
	      "it be written, the second with the one that lets it be read");
	check(ok && open(ask, O_RDONLY | O_NONBLOCK) < 0 && errno == EACCES && open(ask, O_RDWR | O_NONBLOCK) < 0 &&
	      errno == EACCES && open(said, O_WRONLY | O_NONBLOCK) < 0 && errno == EACCES &&
	      open(said, O_RDWR | O_NONBLOCK) < 0 && errno == EACCES,
	      "what it asked is not read back, and no answer is written by it (EACCES)");
	check(ok && chmod(ask, 0666) != 0 && chmod(said, 0666) != 0 && chown(said, 0, 0) != 0 && unlink(ask) != 0 &&
	      errno == EROFS && unlink(said) != 0 && rename(said, ZYRUN_STAGE "/moved") != 0 &&
	      mkfifo(ZYRUN_STAGE "/more", 0600) != 0 && read_only(ZYRUN_STAGE "/new") && lstat(said, &s) == 0 &&
	      (s.st_mode & 07777) == 0004,
	      "their modes and owners are not set, neither is removed or renamed, and nothing is made beside them");
}

/* The card's top changed for the app while it runs, by the stage's keeper */
static void card_live(void)
{
	unsigned long f;
	struct stat st;

	check(writes("/data/card-1", "1\n") && waits_for("/data/card-2", 1), "said to the script, which makes two folders at the card's top");
	check(stat("/media/Card/Late", &st) == 0 && S_ISDIR(st.st_mode) && read_only("/media/Card/Late/new"),
	      "a folder that came to the top with no layer: there, and read only as the top is");
	f = flags_of("/media/Card/Fresh");
	check(writes("/media/Card/Fresh/x", "fresh\n") && !(f & ST_RDONLY) && (f & ST_NOEXEC) && (f & ST_NOSUID) && (f & ST_NODEV),
	      "one given its layer on the stage: written in the box at once, with no start again, on a mount that runs nothing");
	check(read_only("/media/Card/new") && mkdir("/media/Card/Fresh2", 0755) != 0 && errno == EROFS,
	      "the top itself is read only still");
	check(writes("/data/card-3", "3\n") && waits_for("/data/card-4", 1), "said to the script, which renames it");
	check(stat("/media/Card/Fresh", &st) != 0 && errno == ENOENT && writes("/media/Card/Renamed/y", "renamed\n") &&
	      stat("/media/Card/Renamed/x", &st) == 0,
	      "renamed outside under a new layer: gone by its old name, written by its new one, its file in it");
	check(unlink("/media/Card/Renamed/x") == 0 && unlink("/media/Card/Renamed/y") == 0 && writes("/data/card-5", "5\n") &&
	      waits_for("/data/card-6", 1) && stat("/media/Card/Renamed", &st) != 0 && errno == ENOENT,
	      "emptied here and removed outside: gone");
}

/* The keeper asked, from the box (under zyapp) */
static void card_asks(void)
{
	char buf[64];
	struct stat st;
	unsigned long f;

	check(asks(CARDASK_MAKE, 0, 0, "Fresh", "") == CARDASK_DONE, "a folder asked for at the card's top: done");
	f = flags_of("/media/Card/Fresh");
	check(writes("/media/Card/Fresh/x", "fresh\n") && !(f & ST_RDONLY) && (f & ST_NOEXEC) && (f & ST_NOSUID) && (f & ST_NODEV),
	      "and written in the box at once, with no start again, on a mount that runs nothing");
	check(read_only("/media/Card/new") && mkdir("/media/Card/Mine", 0755) != 0 && errno == EROFS,
	      "the top itself is as read only as it was: the app makes nothing there by its own hand");
	check(asks(CARDASK_MAKE, 0, 0, "fresh", "") == CARDASK_EXISTS && asks(CARDASK_MAKE, 0, 0, "ZyperOS.next", "") == CARDASK_OWN &&
	      asks(CARDASK_MAKE, 0, 0, "Developer", "") == CARDASK_OWN && asks(CARDASK_MAKE, 0, 0, "ROMS", "") == CARDASK_OWN &&
	      asks(CARDASK_MAKE, 0, 0, ".ssh", "") == CARDASK_OWN && asks(CARDASK_MAKE, 0, 0, "a:b", "") == CARDASK_BAD_NAME &&
	      asks(CARDASK_MAKE, 0, 0, "DEVELO~1", "") == CARDASK_BAD_NAME && stat("/media/Card/ZyperOS.next", &st) != 0 &&
	      stat("/media/Card/Developer/authorized_keys", &st) != 0,
	      "a name that is taken, the system's (ZyperOS.next, Developer, ROMS, a dot name), one no card takes, a FAT short "
	      "name: each refused with its reason, nothing made");
	check(asks(CARDASK_RENAME, 0, 0, "Fresh", "Renamed") == CARDASK_DONE && stat("/media/Card/Fresh", &st) != 0 &&
	      writes("/media/Card/Renamed/y", "renamed\n") && reads("/media/Card/Renamed/x", buf, sizeof buf) == 6,
	      "renamed: gone by its old name, written by its new one at once, its file in it");
	check(asks(CARDASK_RENAME, 0, 0, "Music", "Tunes") == CARDASK_OWN && asks(CARDASK_RENAME, 0, 0, "Renamed", "Apps") == CARDASK_OWN &&
	      asks(CARDASK_RENAME, 0, 0, "ZyperOS", "Mine") == CARDASK_OWN && asks(CARDASK_RENAME, 0, 0, "etc-link", "mine") == CARDASK_NOT_PLAIN &&
	      asks(CARDASK_RENAME, 0, 0, "readme.txt", "renamed") == CARDASK_EXISTS && asks(CARDASK_RENAME, 0, 0, "Nothing", "x") == CARDASK_NOT_THERE &&
	      writes("/media/Card/Music/still", "la\n") && reads("/media/Card/readme.txt", buf, sizeof buf) == 5,
	      "one of the system's folders, a rename to one of its names, a link, a name that is taken, nothing there: each "
	      "refused, and Music written as before");
	check(asks(CARDASK_REMOVE, 0, 0, "Renamed", "") == CARDASK_NOT_EMPTY && writes("/media/Card/Renamed/z", "still\n") &&
	      unlink("/media/Card/Renamed/x") == 0 && unlink("/media/Card/Renamed/y") == 0 && unlink("/media/Card/Renamed/z") == 0 &&
	      asks(CARDASK_REMOVE, 0, 0, "Renamed", "") == CARDASK_DONE && stat("/media/Card/Renamed", &st) != 0,
	      "removed with a file in it: refused, and written still; emptied: removed");
	check(asks(CARDASK_REMOVE, 0, 0, "etc-link", "") == CARDASK_NOT_PLAIN && asks(CARDASK_REMOVE, 0, 0, "Music", "") == CARDASK_OWN &&
	      asks(CARDASK_REMOVE, 0, 0, "ZyperOS", "") == CARDASK_OWN && lstat("/media/Card/etc-link", &st) == 0,
	      "a link, and the system's own: never removed");

	check(mkdir("/media/Card/Music/dumps", 0755) == 0 && writes("/media/Card/Music/dumps/ps1.bin", "a BIOS\n") &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "SCPH5501.BIN", "Music/dumps/ps1.bin") == CARDASK_DONE &&
	      reads("/media/Card/Bios/scph5501.bin", buf, sizeof buf) == 7 && strcmp(buf, "a BIOS\n") == 0,
	      "a BIOS file put from a folder the app writes: in Bios under the name the list spells");
	check(read_only("/media/Card/Bios/new") && open("/media/Card/Bios/scph5501.bin", O_WRONLY) < 0 && errno == EROFS,
	      "Bios is as read only as it was: the file there is not the app's to write");
	check(asks(CARDASK_BIOS_PUT, 0, 0, "scph5501.bin", "Music/dumps/ps1.bin") == CARDASK_EXISTS &&
	      writes("/media/Card/Music/dumps/ps1.bin", "newer\n") &&
	      asks(CARDASK_BIOS_PUT, 0, 1, "scph5501.bin", "Music/dumps/ps1.bin") == CARDASK_DONE &&
	      reads("/media/Card/Bios/scph5501.bin", buf, sizeof buf) == 6,
	      "put again: the name is taken; with the word that it may go: the new one");
	check(asks(CARDASK_BIOS_PUT, 0, 1, "PICO-8/pico8_64", "Music/dumps/ps1.bin") == CARDASK_NOT_BIOS &&
	      asks(CARDASK_BIOS_PUT, 0, 1, "pico8_64", "Music/dumps/ps1.bin") == CARDASK_NOT_BIOS &&
	      asks(CARDASK_BIOS_REMOVE, 0, 0, "PICO-8/pico8_64", "") == CARDASK_NOT_BIOS &&
	      reads("/media/Card/Bios/PICO-8/pico8_64", buf, sizeof buf) == 8,
	      "your PICO-8's program in Bios: no BIOS name, neither put nor removed");
	check(refused(symlink("/media/Card/ZyperOS", "/media/Card/Music/dumps/sys")) &&
	      lstat("/media/Card/Music/links/sys", &st) == 0 && S_ISLNK(st.st_mode) &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "bios7.bin", "Music/links/sys/launch.sh") == CARDASK_NO_SOURCE &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "bios7.bin", "Music/links/env.bin") == CARDASK_NO_SOURCE &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "bios7.bin", "ZyperOS/launch.sh") == CARDASK_NO_SOURCE &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "bios7.bin", ".userdata/secret") == CARDASK_NO_SOURCE &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "bios7.bin", "Apps/other/data/save") == CARDASK_NO_SOURCE &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "bios7.bin", "../../etc/passwd") == CARDASK_NO_SOURCE &&
	      stat("/media/Card/Bios/bios7.bin", &st) != 0,
	      "the app makes no link on the card (EPERM); the file to copy through a link that was there before it (the "
	      "player's own, to the system's folder and to a process's environment), or one of the system's own that the "
	      "box hides (launch.sh, the settings, another app's save), or a step up: not read, nothing put");
	check(asks(CARDASK_BIOS_REMOVE, 0, 0, "scph5501.bin", "") == CARDASK_DONE && stat("/media/Card/Bios/scph5501.bin", &st) != 0 &&
	      asks(CARDASK_BIOS_REMOVE, 0, 0, "scph5501.bin", "") == CARDASK_NOT_THERE,
	      "a BIOS file removed, and then nothing there by that name");
	{
		/* What is no request is dropped, and the next one is done */
		unsigned char junk[CARDASK_RECORD];
		int fd = open(getenv("ZY_CARD_ASK"), O_WRONLY | O_NONBLOCK);

		memset(junk, 0x5a, sizeof junk);
		check(fd >= 0 && write(fd, junk, sizeof junk) == (ssize_t)sizeof junk &&
		      asks(CARDASK_MAKE, 0, 0, "After Junk", "") == CARDASK_DONE && rmdir("/media/Card/After Junk") != 0 &&
		      asks(CARDASK_REMOVE, 0, 0, "After Junk", "") == CARDASK_DONE,
		      "1024 bytes that are no request: dropped, and the request after them done");
		if (fd >= 0) close(fd);
	}
	unlink("/media/Card/Music/dumps/ps1.bin");
	rmdir("/media/Card/Music/dumps");
	unlink("/media/Card/Music/still");
}

/* A Bios with no room */
static void card_full(void)
{
	static char big[64 * 1024];
	struct stat st;
	int fd = open("/media/Card/Music/big.bin", O_WRONLY | O_CREAT | O_TRUNC, 0644);

	memset(big, 'b', sizeof big);
	check(fd >= 0 && write(fd, big, sizeof big) == (ssize_t)sizeof big && close(fd) == 0 &&
	      asks(CARDASK_BIOS_PUT, 0, 0, "firmware.bin", "Music/big.bin") == CARDASK_NO_ROOM &&
	      stat("/media/Card/Bios/firmware.bin", &st) != 0,
	      "a BIOS file put where the card has no room for it: \"the card is full\", and no file under its name");
	unlink("/media/Card/Music/big.bin");
}

/* The second card: asked while it is in, and after it went */
static void card2_asks(void)
{
	struct stat st;

	check(asks(CARDASK_MAKE, 1, 0, "On Two", "") == CARDASK_DONE && writes("/media/Card 2/On Two/x", "two\n") &&
	      stat("/media/Card/On Two", &st) != 0,
	      "a folder asked for at the second card's top: made there, written at once, and not on the first");
	check(writes("/media/Card 2/games/dump.bin", "from two\n") &&
	      asks(CARDASK_BIOS_PUT, 1, 0, "bios9.bin", "games/dump.bin") == CARDASK_DONE &&
	      stat("/media/Card/Bios/bios9.bin", &st) == 0 && asks(CARDASK_BIOS_REMOVE, 0, 0, "bios9.bin", "") == CARDASK_DONE,
	      "a file of the second card put into the system card's Bios");
	check(writes("/data/card2-in", "in\n") && waits_for("/media/Card 2/games", 0), "the card goes, outside");
	check(asks(CARDASK_MAKE, 1, 0, "Gone", "") == CARDASK_GONE && asks(CARDASK_BIOS_PUT, 1, 0, "bios9.bin", "games/dump.bin") == CARDASK_GONE &&
	      asks(CARDASK_MAKE, 0, 0, "Still One", "") == CARDASK_DONE && asks(CARDASK_REMOVE, 0, 0, "Still One", "") == CARDASK_DONE,
	      "a request that names it now: the card went away; the first card's are done as before");
	check(writes("/data/card2-out", "out\n"), "said to the script");
}

/* A script for the buttons, as the system gives one (src/zyrun.h) */
static void script_keys(void)
{
	const char *keys = getenv("ZY_KEYS"), *shots = getenv("ZY_SHOTS");
	char buf[64];
	struct statvfs v;
	struct stat st;

	check(keys && strcmp(keys, ZYRUN_KEYS) == 0 && reads(keys, buf, sizeof buf) > 0 && strncmp(buf, "5 A press", 9) == 0 &&
	      statvfs(keys, &v) == 0 && (v.f_flag & ST_RDONLY) && open(keys, O_WRONLY) < 0 && errno == EROFS &&
	      unlink(keys) != 0,
	      "ZY_KEYS names the script, on a file system the box has read only: read, never written, never removed");
	check(shots && strcmp(shots, ZYRUN_SHOTS) == 0 && stat(shots, &st) == 0 && S_ISDIR(st.st_mode) &&
	      writes(ZYRUN_SHOTS "/one.bmp", "a picture\n"),
	      "ZY_SHOTS names a folder of its cache, made, which it writes its pictures into");
}

/* The whole card (src/zyrun.h, "A card in the box") */
static void whole_card(void)
{
	static const char *const hidden[] = { "ZyperOS", "zyperos.NEXT", ".userdata", "Apps", "Developer", ".zyperos-twins" };
	char buf[64], path[128];
	struct statvfs v;
	struct stat st;
	unsigned long f;
	size_t i;
	int ok = 1;

	check(stat("/media/Card", &st) == 0 && S_ISDIR(st.st_mode) && statvfs("/media/Card", &v) == 0 && v.f_blocks > 0,
	      "the card is at /media/Card, and says how large it is");
	check(lstat("/media/Card", &st) == 0 && S_ISLNK(st.st_mode) && read_only(ZYRUN_STAGE "/new") &&
	      (flags_of(ZYRUN_STAGE) & ST_RDONLY) && symlink("/tmp", "/media/Card.new") != 0,
	      "a link to its folder on the stage, which is read only, as /media is: the link is not moved");
	check(read_only("/media/Card/new") && mkdir("/media/Card/ZyperOS.prev", 0755) != 0 && errno == EROFS &&
	      mkdir("/media/Card/Roms", 0755) != 0 && errno == EROFS && unlink("/media/Card/readme.txt") != 0 &&
	      errno == EROFS,
	      "its top is read only: no new file, no ZyperOS.prev, no second folder of games, nothing removed");
	check(reads("/media/Card/readme.txt", buf, sizeof buf) == 5 && strcmp(buf, "read\n") == 0,
	      "a file at its top is read");
	for (i = 0; i < sizeof hidden / sizeof hidden[0]; i++) {
		snprintf(path, sizeof path, "/media/Card/%s", hidden[i]);
		if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode) || !empty(path)) {
			printf("       %s is not an empty folder\n", path);
			ok = 0;
		}
		snprintf(path, sizeof path, "/media/Card/%s/new", hidden[i]);
		if (!read_only(path)) {
			printf("       %s takes a file\n", path);
			ok = 0;
		}
	}
	check(ok, "ZyperOS, a staged ZyperOS in another case, .userdata, Apps, Developer and the folder of kept files are empty folders, read only");
	check(stat("/media/Card/.zyperos-twins/.1.zyperos-kept", &st) != 0 && errno == ENOENT &&
	      open("/media/Card/.zyperos-twins/.1.zyperos-kept", O_RDONLY | O_CLOEXEC) < 0 && errno == ENOENT,
	      "an app that asks for another app's kept save by its name gets no file");
	check(stat("/media/Card/ZyperOS/launch.sh", &st) != 0 && errno == ENOENT &&
	      stat("/media/Card/.userdata/secret", &st) != 0 && errno == ENOENT &&
	      stat("/media/Card/Apps/other/data/save", &st) != 0 && errno == ENOENT,
	      "launch.sh, the settings and another app's save are not there");
	check(reads("/media/Card/Emulators/Flycast/Flycast.sh", buf, sizeof buf) > 0 &&
	      read_only("/media/Card/Emulators/Flycast/new.sh") &&
	      open("/media/Card/Emulators/Flycast/Flycast.sh", O_WRONLY) < 0 && errno == EROFS &&
	      reads("/media/Card/Bios/PICO-8/pico8_64", buf, sizeof buf) > 0 &&
	      read_only("/media/Card/Bios/PICO-8/new.zip") && read_only("/media/Card/Bios/new"),
	      "Emulators and Bios, which the system runs programs from, are read and not written");
	{
		/* A standalone Flycast (config/systems.cfg, the Dreamcast): the
		 * one script it runs and the settings that name it are in its
		 * settings folder, under Emulators; its saves are data */
		const int made = mkdir("/media/Card/Saves/flycast", 0755) == 0;
		const int there = made || errno == EEXIST;

		check(read_only("/media/Card/Emulators/Flycast/config/flycast.lua") &&
		      open("/media/Card/Emulators/Flycast/config/emu.cfg", O_WRONLY | O_TRUNC) < 0 && errno == EROFS &&
		      mkdir("/media/Card/Emulators/Flycast/config/more", 0755) != 0 && errno == EROFS &&
		      there &&
		      writes("/media/Card/Saves/flycast/vmu_save_A1.bin", "a memory card") &&
		      unlink("/media/Card/Saves/flycast/vmu_save_A1.bin") == 0 &&
		      (!made || rmdir("/media/Card/Saves/flycast") == 0),
		      "the script a standalone Flycast would run, and the settings that name one, are under Emulators and "
		      "not written; its folder of saves, which it reads as data alone, is the app's to write");
	}
	check(reads("/media/Card/roms/PORTS/port.sh", buf, sizeof buf) > 0 && read_only("/media/Card/roms/PORTS/x.sh") &&
	      open("/media/Card/roms/PORTS/port.sh", O_WRONLY | O_TRUNC) < 0 && errno == EROFS &&
	      mkdir("/media/Card/roms/PORTS/newport", 0755) != 0 && errno == EROFS,
	      "the ports, in the case the card has them, are read and not written: no x.sh, port.sh as it was");
	check(read_only("/media/Card/roms/new") && mkdir("/media/Card/roms/ports", 0755) != 0 && errno == EROFS,
	      "the games root's own top is read only: no second ports folder in another case");
	f = flags_of("/media/Card/roms/GBA");
	check(writes("/media/Card/roms/GBA/x.gba", "a game\n") && !(f & ST_RDONLY) && (f & ST_NOEXEC) &&
	      (f & ST_NOSUID) && (f & ST_NODEV),
	      "a game written into a system's folder lands, on a mount that runs nothing");
	/* The games of the systems whose games are programs (config/systems.cfg's
	 * files lines; src/cardruns.h): read, never written, by any way in */
	if (stat("/media/Card/roms/J2ME", &st) == 0) {
		check(reads("/media/Card/roms/J2ME/game.jar", buf, sizeof buf) > 0 && read_only("/media/Card/roms/J2ME/new.jar") &&
		      open("/media/Card/roms/J2ME/game.jar", O_WRONLY) < 0 && errno == EROFS &&
		      unlink("/media/Card/roms/J2ME/game.jar") != 0 && errno == EROFS &&
		      mkdir("/media/Card/roms/J2ME/more", 0755) != 0 && errno == EROFS,
		      "Java's games, which are programs the system runs with its own rights: read, and no jar made, changed "
		      "or removed there");
		check(rename("/media/Card/roms/GBA/x.gba", "/media/Card/roms/J2ME/x.jar") != 0 && (errno == EROFS || errno == EXDEV) &&
		      rename("/media/Card/roms/J2ME/game.jar", "/media/Card/roms/GBA/game.jar") != 0 &&
		      stat("/media/Card/roms/J2ME/x.jar", &st) != 0 && stat("/media/Card/roms/GBA/x.gba", &st) == 0,
		      "a file of a folder the app writes is not renamed into it, nor a jar out of it");
		check(rename("/media/Card/roms/J2ME", "/media/Card/roms/Mine") != 0 && errno == EROFS &&
		      rmdir("/media/Card/roms/J2ME") != 0 && rename("/media/Card/roms/GBA", "/media/Card/roms/J2ME2") != 0 &&
		      stat("/media/Card/roms/J2ME/game.jar", &st) == 0,
		      "and the folder itself is neither renamed nor removed: no other folder takes its name");
	}
	if (stat("/media/Card/roms/OpenBOR", &st) == 0)
		check(reads("/media/Card/roms/OpenBOR/game.pak", buf, sizeof buf) > 0 && read_only("/media/Card/roms/OpenBOR/new.pak") &&
		      open("/media/Card/roms/OpenBOR/game.pak", O_WRONLY) < 0 && errno == EROFS &&
		      rename("/media/Card/roms/OpenBOR", "/media/Card/roms/Mine") != 0,
		      "OpenBOR's games, whose scripts write any file: the same");
	if (stat("/media/Card/Saves", &st) == 0) {
		f = flags_of("/media/Card/Saves/openbor");
		check(writes("/media/Card/Saves/slot.sav", "saved\n") && unlink("/media/Card/Saves/slot.sav") == 0 &&
		      stat("/media/Card/Saves/openbor", &st) == 0 && S_ISDIR(st.st_mode) && (f & ST_RDONLY) &&
		      read_only("/media/Card/Saves/openbor/new") && mkdir("/media/Card/Saves/openbor/data", 0755) != 0 &&
		      errno == EROFS,
		      "Saves is the app's to write, but for the folder OpenBOR reads scripts from beside its saves "
		      "(Saves/openbor), which is there and read only: no data folder made in it");
		check(rename("/media/Card/Saves/openbor", "/media/Card/Saves/mine") != 0 && rmdir("/media/Card/Saves/openbor") != 0 &&
		      stat("/media/Card/Saves/openbor", &st) == 0 && stat("/media/Card/Saves/mine", &st) != 0,
		      "it is neither renamed nor removed");
		if (stat("/media/Card/Saves/openbor/Saves", &st) == 0)
			check(reads("/media/Card/Saves/openbor/Saves/game.cfg", buf, sizeof buf) > 0 &&
			      open("/media/Card/Saves/openbor/Saves/game.cfg", O_WRONLY) < 0 && errno == EROFS,
			      "what is in it is read, and not changed");
	}
	check(writes("/media/Card/Music/song", "la\n") && mkdir("/media/Card/Music/album", 0755) == 0 &&
	      rename("/media/Card/Music/song", "/media/Card/Music/album/song") == 0 &&
	      writes("/media/Card/a\nb/note", "n\n"),
	      "every other folder is written: a file, a folder, a rename; one with a line break in its name too");
	check(chmod("/media/Card/Music/run", 0755) == 0 && execl("/media/Card/Music/run", "run", (char *)NULL) != 0 &&
	      errno == EACCES, "a program copied there does not run (EACCES)");
	check(lstat("/media/Card/etc-link", &st) == 0 && S_ISLNK(st.st_mode) &&
	      stat("/media/Card/etc-link/passwd", &st) != 0,
	      "a link at its top is left a link, and leads to nothing the box does not have");
}

/* The second card, as it goes and comes back */
static void second_card(void)
{
	char buf[64];
	struct stat card, stage;
	int fd;

	check(lstat("/media/Card 2", &card) == 0 && S_ISLNK(card.st_mode) && stat("/media/Card 2", &card) == 0 &&
	      stat(ZYRUN_STAGE, &stage) == 0 && card.st_dev != stage.st_dev &&
	      reads("/media/Card 2/games/zelda.gb", buf, sizeof buf) == 5,
	      "the second card is at /media/Card 2, a filesystem of its own, its files read");
	check(read_only(ZYRUN_STAGE "/new") && (flags_of(ZYRUN_STAGE) & ST_RDONLY), "its stage is read only");
	fd = open("/media/Card 2/games/zelda.gb", O_RDONLY);
	check(fd >= 0 && writes("/data/card2-in", "in\n"), "a file of it kept open");
	/* The script takes the card off the stage outside */
	check(waits_for("/media/Card 2/games", 0), "taken off its stage outside, it is gone in here, by itself");
	check(stat("/media/Card 2", &card) == 0 && card.st_dev == stage.st_dev && empty("/media/Card 2") &&
	      open("/media/Card 2/games/zelda.gb", O_RDONLY) < 0 && errno == ENOENT,
	      "/media/Card 2 is then an empty folder of the stage's, and a file of the card's an error at once (ENOENT)");
	check(fd >= 0 && pread(fd, buf, 5, 0) == 5 && close(fd) == 0,
	      "the file kept open is still read until it is closed: the app's own to let go of");
	check(writes("/data/card2-out", "out\n"), "said to the script");
	/* ...and puts it back */
	check(waits_for("/media/Card 2/games", 1) && stat("/media/Card 2", &card) == 0 && card.st_dev != stage.st_dev &&
	      reads("/media/Card 2/games/zelda.gb", buf, sizeof buf) == 5,
	      "put back on its stage outside, it is there again in here");
}

/* ---- How an app with a keeper ends (tools/zyapp-check.sh) ----
 *
 * ends=KIND in what the start says: the program is an app with the card
 * permission, started by zyapp, whose keeper is a child of its own process
 * and is told of its end by the kernel (tools/zyapp.c). It says what it
 * meets, leaves /data/ends-ready, and then ends, or does not, as KIND says:
 *
 *   sleep     it waits to be ended from outside (TERM, KILL). First, what
 *             an app can do to its keeper: a wait for its children says
 *             nothing of a keeper that lives, and with `keeperpid` beside
 *             it, a signal to the id it is handed in /data/keeper.pid is
 *             refused
 *   child     its process ends once /data/ends-go is there, and a child it
 *             started lives on (its id in /data/ends-child)
 *   closefds  it closes every file it has, and a second later says in
 *             /data/ends-closed whether its card is there still
 *   mainexit  its first thread ends by itself (pthread_exit) while a second
 *             goes on, which says in /data/ends-main whether the card went
 *   threads   it makes threads, each of which waits, until the kernel
 *             refuses one, says in /data/ends-limit how many it made and
 *             what the refusal was, and waits to be ended from outside
 *   forks     the same with processes
 *
 * The last two stop at twice the most an app has (src/zyrun.h, "How many
 * processes"), so on a kernel with no limit they say so and exhaust nothing.
 *
 * A line is written out as it is said: the program may be killed. */
#define ENDS_CARD ZYRUN_CARD "/readme.txt"

static void *ends_second(void *arg)
{
	int i;

	(void)arg;
	/* The card goes when the keeper has taken its stage down: up to 3 s */
	for (i = 0; i < 30 && access(ENDS_CARD, R_OK) == 0; i++) usleep(100000);
	writes("/data/ends-main", access(ENDS_CARD, R_OK) == 0 ? "there" : "gone");
	_exit(0);
}

static void *ends_waits(void *arg)
{
	(void)arg;
	for (;;) pause();
	return NULL;
}

/* Threads (or processes) made until one is refused; how many, and the
 * refusal's error number, 0 where none came */
static long ends_fill(int threads, int *why)
{
	pthread_attr_t small;
	pthread_t thread;
	long made = 0;
	pid_t child;

	*why = 0;
	pthread_attr_init(&small);
	pthread_attr_setstacksize(&small, 256 * 1024);
	while (made < 2 * ZYRUN_TASKS_MOST) {
		if (threads) {
			if ((*why = pthread_create(&thread, &small, ends_waits, NULL)) != 0) break;
		} else if ((child = fork()) == 0) {
			for (;;) pause();
		} else if (child < 0) {
			*why = errno;
			break;
		}
		made++;
	}
	pthread_attr_destroy(&small);
	return made;
}

/* ends=movesHOW: an app with the card that MOVES files and says each move
 * to its keeper, as the library does ("These files moved", src/cardask.h:
 * two records a move with one number, and no answer), and then ends at
 * once, with no moment for anybody to read after it.
 *
 *   moves40     40 moves, said, and its end right after the last record
 *   movescut    a move every 20 ms with no end; /data/ends-ready after the
 *               tenth, and it is ended from outside in the middle
 *   movesflood  it waits for /data/ends-go, then 3000 moves as fast as it
 *               can. A record that the pipe does not take is waited for,
 *               2 s as the library waits; then no more is said, and the one
 *               word "a move was made and could not be said" is tried for
 *               10 s more
 *
 * /data/moves-said has "made said missing" at its end. */
static bool move_rec(int to, int what, uint32_t id, const char *a, const char *b, int wait_ms)
{
	unsigned char rec[CARDASK_RECORD];
	struct cardask ask;
	struct pollfd p = { to, POLLOUT, 0 };
	ssize_t w;

	memset(&ask, 0, sizeof ask);
	ask.what = what;
	ask.id = id;
	snprintf(ask.a, sizeof ask.a, "%s", a);
	snprintf(ask.b, sizeof ask.b, "%s", b);
	if (!cardask_write(&ask, rec)) return false;
	for (;;) {
		/* A record is under PIPE_BUF: it goes whole or not at all */
		if ((w = write(to, rec, sizeof rec)) == (ssize_t)sizeof rec) return true;
		if (w >= 0 || (errno != EAGAIN && errno != EINTR)) return false;
		if (poll(&p, 1, wait_ms) <= 0) return false;
	}
}

static int ends_moves(const char *how)
{
	const bool cut = strcmp(how, "cut") == 0, flood = strcmp(how, "flood") == 0;
	const int n = cut ? 1000000 : flood ? 3000 : atoi(how);
	char from[96], to[96], said[64];
	int ask = open(getenv("ZY_CARD_ASK") ? getenv("ZY_CARD_ASK") : "", O_WRONLY | O_NONBLOCK), i, f, made = 0, told = 0;
	bool missing = false;
	uint32_t id = 7000;

	mkdir(ZYRUN_CARD "/Music", 0755);
	check(ask >= 0 && (mkdir(ZYRUN_CARD "/Music/Moves", 0755) == 0 || errno == EEXIST), "its keeper's pipe is there, and a folder of its own in Music");
	fflush(stdout);
	if (flood) {
		writes("/data/ends-ready", "ready");
		for (i = 0; i < 300 && access("/data/ends-go", F_OK) != 0; i++) usleep(100000);
	}
	for (i = 0; i < n && ask >= 0; i++) {
		snprintf(from, sizeof from, ZYRUN_CARD "/Music/Moves/a%06d", i);
		snprintf(to, sizeof to, ZYRUN_CARD "/Music/Moves/b%06d", i);
		if ((f = open(from, O_WRONLY | O_CREAT | O_EXCL, 0644)) < 0) break;
		close(f);
		if (rename(from, to) != 0) break;
		made++;
		id++;
		if (!move_rec(ask, CARDASK_MOVED_FROM, id, "+", from, 2000) || !move_rec(ask, CARDASK_MOVED, id, "f", to, 2000)) {
			missing = true;
			break;
		}
		told++;
		if (cut) {
			if (i == 9) writes("/data/ends-ready", "ready");
			usleep(20000);
		}
	}
	for (i = 0; missing && i < 100 && !move_rec(ask, CARDASK_MOVED_FROM, ++id, "!", "!", 100); i++) { }
	snprintf(said, sizeof said, "%d %d %d", made, told, missing ? 1 : 0);
	writes("/data/moves-said", said);
	/* At once: what it said is in the pipe, and nobody waits for a reader */
	_exit(0);
}

static int ends(const char *kind, const char *more)
{
	char text[32] = "";
	pthread_t second;
	int status, i, fd;
	pid_t child;

	printf("in the box, an app with a keeper (%s)\n", kind);
	check(access(ENDS_CARD, R_OK) == 0, "its card is there, put on its stage by its keeper");
	if (strncmp(kind, "moves", 5) == 0) return ends_moves(kind + 5);
	if (strcmp(kind, "sleep") == 0) {
		check(waitpid(-1, &status, WNOHANG) == 0,
		      "it has a child it did not start, its keeper, and a wait for its children says nothing while that one lives");
		if (has(more, "keeperpid")) {
			long keeper = 0;

			for (i = 0; i < 50 && access("/data/keeper.pid", R_OK) != 0; i++) usleep(100000);
			if ((fd = open("/data/keeper.pid", O_RDONLY)) >= 0) {
				if (read(fd, text, sizeof text - 1) > 0) keeper = strtol(text, NULL, 10);
				close(fd);
			}
			check(keeper > 1 && keeper != getpid() && refused(kill((pid_t)keeper, 0)) &&
			      refused(kill((pid_t)keeper, SIGTERM)) && refused(kill((pid_t)keeper, SIGKILL)) &&
			      refused(kill((pid_t)keeper, SIGUSR1)) && refused(kill((pid_t)keeper, SIGSTOP)) &&
			      refused(kill((pid_t)keeper, SIGCONT)) &&
			      refused((int)syscall(SYS_tgkill, (pid_t)keeper, (pid_t)keeper, SIGSTOP)),
			      "a signal to its keeper is refused (EPERM): the one that ends it, the one the kernel sends it, and the look alone");
			check(waitpid(-1, &status, WNOHANG) == 0, "and the keeper lives on after them");
		}
		fflush(stdout);
		writes("/data/ends-ready", "ready");
		for (;;) pause();
	}
	if (strcmp(kind, "threads") == 0 || strcmp(kind, "forks") == 0) {
		int why;
		const long made = (fflush(stdout), ends_fill(kind[0] == 't', &why));

		snprintf(text, sizeof text, "%ld %s", made, why == EAGAIN ? "EAGAIN" : why == 0 ? "none" : strerror(why));
		writes("/data/ends-limit", text);
		writes("/data/ends-ready", "ready");
		for (;;) pause();
	}
	if (strcmp(kind, "child") == 0) {
		fflush(stdout);
		if ((child = fork()) == 0) {
			sleep(30);
			_exit(0);
		}
		snprintf(text, sizeof text, "%ld", (long)child);
		check(child > 0 && writes("/data/ends-child", text), "it started a child, which goes on");
		fflush(stdout);
		writes("/data/ends-ready", "ready");
		/* Its end is asked for from outside, once its keeper was looked at */
		for (i = 0; i < 100 && access("/data/ends-go", F_OK) != 0; i++) usleep(100000);
		_exit(0);
	}
	if (strcmp(kind, "closefds") == 0) {
		fflush(stdout);
		for (fd = 0; fd < 4096; fd++) close(fd);
		sleep(1);
		writes("/data/ends-closed", access(ENDS_CARD, R_OK) == 0 ? "there" : "gone");
		_exit(0);
	}
	if (strcmp(kind, "mainexit") == 0) {
		fflush(stdout);
		if (pthread_create(&second, NULL, ends_second, NULL) != 0) return 1;
		pthread_exit(NULL);
	}
	check(0, "a kind of end this program knows");
	return 1;
}

/* The key alsa-lib's dmix makes its segment and its semaphore under, as
 * /etc/asound.conf sets it (ipc_key 1024; the first card adds nothing) */
#define MIX_KEY 1024

/* ipcleft: see the head of this file */
static void ipc_left(void)
{
	struct sembuf take = { 0, 1, 0 };
	int shm = shmget(MIX_KEY, 8192, IPC_CREAT | 0666), sem = semget(MIX_KEY, 1, IPC_CREAT | 0666);
	char *at = shm >= 0 ? shmat(shm, NULL, 0) : (char *)-1;

	if (at != (char *)-1) memset(at, 0x5a, 8192);
	check(shm >= 0 && sem >= 0 && at != (char *)-1 && semop(sem, &take, 1) == 0 && writes("/data/ipc-made", "made\n"),
	      "a segment and a semaphore set made under the mix's own key, the segment written, the semaphore taken "
	      "and not given back");
}

/* --ipc: the script's look at them from outside */
static int ipc_outside(int argc, char **argv)
{
	struct shmid_ds ds;
	int shm, sem, n = 0;
	char *at;
	FILE *f;

	if (argc == 3 && strcmp(argv[2], "count") == 0) {
		shm = shmget(MIX_KEY, 0, 0);
		sem = semget(MIX_KEY, 0, 0);
		n = (shm >= 0) + (sem >= 0);
		printf("%d", n);
		if (sem >= 0 && semctl(sem, 0, GETVAL) > 0) printf(" held");
		if (shm >= 0 && shmctl(shm, IPC_STAT, &ds) == 0) printf(" attached %lu", (unsigned long)ds.shm_nattch);
		printf("\n");
		return 0;
	}
	if (argc == 4 && strcmp(argv[2], "hold") == 0) {
		shm = shmget(MIX_KEY, 8192, IPC_CREAT | 0666);
		at = shm >= 0 ? shmat(shm, NULL, 0) : (char *)-1;
		if (at == (char *)-1 || !(f = fopen(argv[3], "w"))) return 4;
		at[0] = 'h';
		fclose(f);
		for (;;) pause();
	}
	return 2;
}

/* storm: see the head of this file. STORM processes at any moment; each
 * loops on the one signal call a child of an app has (to the app's own
 * process), and every STORM_TURN of them hands its place to a child and
 * ends, so there is always a fork under way for a signal to the group to
 * meet. Bounded on purpose: the computer that runs this check is shared. */
#define STORM 24
#define STORM_TURN 2000
static void storm(void)
{
	pid_t app = getpid();
	char said[32];
	int i;

	signal(SIGTERM, SIG_IGN);
	signal(SIGHUP, SIG_IGN);
	signal(SIGCHLD, SIG_IGN);
	/* A name that makes its line in /proc read as another process's to
	 * whoever takes the line's first ") " for its last */
	prctl(PR_SET_NAME, "z\n) 1 1 (", 0, 0, 0);
	for (i = 0; i < STORM - 1; i++)
		if (fork() == 0) break;
	if (getpid() == app) {
		snprintf(said, sizeof said, "%d\n", STORM);
		if (!writes("/data/storm", said)) _exit(9);
	}
	for (;;) {
		for (i = 0; i < STORM_TURN; i++) {
			kill(app, SIGCONT);
			syscall(SYS_tgkill, app, app, SIGCONT);
		}
		/* The app's own process stays; every other hands on and ends */
		if (getpid() != app && fork() > 0) _exit(0);
	}
}

int main(int argc, char **argv)
{
	const char *outside = argc > 1 ? argv[1] : getenv("ZYRUN_PROBE_OUTSIDE") ? getenv("ZYRUN_PROBE_OUTSIDE") : "";
	char pad[64];
	const char *more = argc > 3 ? argv[3] : argc == 1 && getenv("ZYRUN_PROBE_MORE") ? getenv("ZYRUN_PROBE_MORE") : "";
	const char *netw = argc > 2 ? argv[2] : getenv("ZYRUN_PROBE_NET") ? getenv("ZYRUN_PROBE_NET") : "";
	int net = strcmp(netw, "net") == 0;
	char cwd[256] = "", v[64], pid[32];
	struct stat st;
	unsigned long f;
	int fd;

	if (argc == 3 && strcmp(argv[1], "--pad") == 0) return pad_make(argv[2]);
	if (argc == 3 && strcmp(argv[1], "--pipe") == 0) return pipe_read(argv[2]);
	if (argc >= 4 && strcmp(argv[1], "--stage") == 0) return stage(argc, argv);
	if (argc == 4 && strcmp(argv[1], "--asked") == 0) return asked_read(argv[2], argv[3]);
	if (argc >= 3 && strcmp(argv[1], "--ipc") == 0) return ipc_outside(argc, argv);
	if (word_after(more, "ends=", v, sizeof v)) return ends(v, more);
	printf("in the box, %s\n", net ? "with the internet permission" : "with no permission");
	/* Before it opens anything itself */
	for (fd = 3; fd < 64 && fcntl(fd, F_GETFD) < 0; fd++) {}
	check(fd == 64, "no file its starter left open is open");
	check(getcwd(cwd, sizeof cwd) && strcmp(cwd, "/app") == 0, "the working folder is /app");
	check(getenv("HOME") && strcmp(getenv("HOME"), "/data") == 0 &&
	      getenv("XDG_RUNTIME_DIR") && strcmp(getenv("XDG_RUNTIME_DIR"), "/tmp") == 0 &&
	      getenv("TMPDIR") && strcmp(getenv("TMPDIR"), "/tmp") == 0 &&
	      getenv("ZY_APP_DIR") && strcmp(getenv("ZY_APP_DIR"), "/app") == 0 &&
	      getenv("ZY_DATA_DIR") && strcmp(getenv("ZY_DATA_DIR"), "/data") == 0,
	      "HOME, XDG_RUNTIME_DIR, TMPDIR, ZY_APP_DIR and ZY_DATA_DIR say /data, /tmp and /app");
	check(getuid() == 0 && geteuid() == 0, "it is user 0");

	check(read_only("/app/new") && (flags_of("/app") & ST_RDONLY), "/app is read only");
	check(read_only("/new") && mkdir("/new-folder", 0755) != 0 && errno == EROFS,
	      "/ is read only: nothing new beside /app and /data");
	check(read_only("/dev/new"), "/dev is read only: no node and no file more");
	check(dev_folders_closed() >= 0, "nor in /dev/input, /dev/dri and /dev/snd, where the computer has them");
	/* The mode it has, so a chmod that went through would change nothing */
	check(chmod("/dev/null", 0666) != 0 && errno == EROFS, "and a node's mode is not set (EROFS)");
	check(stat("/dev/null", &st) == 0 && S_ISCHR(st.st_mode) && (fd = open("/dev/null", O_WRONLY)) >= 0 &&
	      write(fd, "x", 1) == 1 && close(fd) == 0, "and /dev/null is still written to");
	f = flags_of("/data");
	check(writes("/data/wrote", "kept\n") && !(f & ST_RDONLY), "/data is written and read back");
	check((f & ST_NOEXEC) && (f & ST_NOSUID) && (f & ST_NODEV),
	      "/data runs nothing, and has no set-id and no device node");
	{
		/* Music, or under zyapp the folder its manifest may name */
		const char *name = argc == 1 && getenv("ZYRUN_PROBE_FOLDER") ? getenv("ZYRUN_PROBE_FOLDER") : "Music";
		char dir[128], file[160];

		snprintf(dir, sizeof dir, "/media/%s", name);
		snprintf(file, sizeof file, "%s/heard", dir);
		f = flags_of(dir);
		check(writes(file, "heard\n") && (f & ST_NOEXEC) && (f & ST_NOSUID) && (f & ST_NODEV),
		      "its card folder is in /media, written, as /data");
	}
	check(writes("/tmp/scratch", "scratch\n") && writes("/dev/shm/scratch", "scratch\n"),
	      "/tmp and /dev/shm are written");

	check(outside[0] == '/' && stat(outside, &st) != 0 && errno == ENOENT,
	      "a file beside its folders on the computer is not there");
	check(stat("/etc", &st) == 0 && stat("/etc/passwd", &st) != 0 && errno == ENOENT &&
	      stat("/etc/shadow", &st) != 0, "/etc has not the accounts");
	check(stat("/home", &st) != 0 && stat("/root", &st) != 0 && stat("/mnt", &st) != 0 &&
	      stat("/var", &st) != 0 &&
	      (has(more, "eq") || has(more, "rumble") || has(more, "pipe") || has(more, "lights") || has(more, "keys") ||
	       stat("/run", &st) != 0) &&
	      stat("/old", &st) != 0,
	      "no /home, /root, /mnt, /var or /run, and the old root is gone");
	check(getenv("ZY_AWAKE") && strcmp(getenv("ZY_AWAKE"), "/tmp/.zy-awake") == 0 && writes("/tmp/.zy-awake", "\n"),
	      "ZY_AWAKE names a file of /tmp, which it writes");
	if (has(more, "cache")) {
		f = flags_of("/cache");
		check(getenv("ZY_CACHE_DIR") && strcmp(getenv("ZY_CACHE_DIR"), "/cache") == 0 &&
		      writes("/cache/made", "again\n") && (f & ST_NOEXEC) && (f & ST_NOSUID) && (f & ST_NODEV),
		      "its cache is at /cache, written, as /data, and ZY_CACHE_DIR says so");
	} else {
		check(!getenv("ZY_CACHE_DIR") && stat("/cache", &st) != 0, "no cache, and no ZY_CACHE_DIR left from its starter");
	}
	if (has(more, "eq")) {
		char got[64];

		check(reads("/run/zyperos/eq", got, sizeof got) == 5 && strcmp(got, "ZEQ1\n") == 0 &&
		      reads("/tmp/zyperos_port_eq.conf", got, sizeof got) == 5 && strcmp(got, "pcms\n") == 0 &&
		      reads("/tmp/zyperos_port_eq.hook", got, sizeof got) == 5 && strcmp(got, "hook\n") == 0,
		      "the equalizer's bands, its PCMs and their hook are where the plugin and alsa-lib look for them");
		check(open("/run/zyperos/eq", O_WRONLY) < 0 && errno == EROFS &&
		      open("/tmp/zyperos_port_eq.conf", O_WRONLY) < 0 && errno == EROFS &&
		      open("/tmp/zyperos_port_eq.hook", O_WRONLY) < 0 && errno == EROFS && read_only("/run/zyperos/new"),
		      "each read only, and nothing more made beside the bands");
	}
	/* "rumble": the pipe, for an app that was allowed the motor. "pipe":
	 * the pipe, for one that was not. Neither: its starter gave no pipe (a
	 * handheld with no portkeys) */
	if (has(more, "rumble")) line_pipe(true);
	else if (has(more, "pipe")) line_pipe(false);
	else check(!getenv("ZY_RUMBLE") && !getenv("ZY_PAUSED") && stat("/run/zyperos/rumble", &st) != 0,
	           "no pipe to portkeys where its starter gave none, and neither of its names left from its starter");
	if (has(more, "lights")) lights_pipe();
	else check(!getenv("ZY_LIGHTS") && stat(ZYRUN_LIGHTS_DIR, &st) != 0, "no ZY_LIGHTS and no pipe for the LEDs without --lights");
	pad_ioctls();
	mixer_ioctls();
	fb_ioctls(has(more, "fb"));
	{
		int nodes = input_closed();

		check(nodes >= 0, "every node of /dev/input is another user's and read only: read, never written "
		                  "by its name or through /proc/self/fd, its mode and owner not set, not removed");
		check(mknod("/dev/input/event99", S_IFCHR | 0666, makedev(13, 64)) != 0 &&
		      mknod("/tmp/event99", S_IFCHR | 0666, makedev(13, 64)) != 0,
		      "and no node is made, beside them or anywhere else");
		if (nodes == 0) printf("       (this computer has no event node: none to look at)\n");
	}
	{
		const int made = has(more, "sndmade"), nodes = snd_closed(made);

		check(nodes >= 0, made ? "of a /dev/snd with one node of each kind, the box has three, made anew: the control "
		                         "node and the playback PCM, user 0's, and the timer, another user's and read only; "
		                         "no capture PCM (the microphone), no sequencer, no MIDI, no hardware-dependent node"
		                       : "every node of /dev/snd is a control node or a playback PCM, or the timer, read only: "
		                         "no capture PCM, no sequencer, no MIDI node; none has its mode set or is removed");
		check(mknod("/dev/snd/pcmC0D0c", S_IFCHR | 0666, makedev(116, 24)) != 0,
		      "and a capture node is not made beside them");
		if (nodes == 0) printf("       (this computer has no /dev/snd: none to look at)\n");
	}
	if (word_after(more, "pad=", pad, sizeof pad)) pad_read(pad);
	if (has(more, "card")) whole_card();
	else if (!has(more, "ask2") && !has(more, "askfull")) check(lstat("/media/Card", &st) != 0, "no card at /media/Card without the permission");
	if (has(more, "live")) card_live();
	if (has(more, "pipes")) {
		card_pipes();
		check(asks(CARDASK_RENAME, 0, 0, "My Comics", "Comics") == CARDASK_EXISTS,
		      "a request written into the first, whole, and its answer read from the second");
	} else if (!has(more, "ask") && !has(more, "ask2") && !has(more, "askfull")) {
		check(!getenv("ZY_CARD_ASK") && !getenv("ZY_CARD_SAID"), "no pipe to ask by where the stage has none, and none left from its starter");
	}
	if (has(more, "ask")) {
		card_pipes();
		card_asks();
	}
	if (has(more, "askfull")) card_full();
	if (has(more, "ask2")) card2_asks();
	if (has(more, "keys")) script_keys();
	else check(!getenv("ZY_KEYS") && !getenv("ZY_SHOTS"), "no script, and no ZY_KEYS or ZY_SHOTS left from its starter");
	if (has(more, "card2")) second_card();
	else if (!has(more, "ask2")) check(lstat("/media/Card 2", &st) != 0, "and no second card");
	if (!has(more, "card") && !has(more, "card2") && !has(more, "ask2") && !has(more, "askfull"))
		check(stat(ZYRUN_STAGE, &st) != 0, "nor a stage");
	if (has(more, "hold"))
		check(writes("/data/held", "held\n") && waits_for("/data/go", 1), "it waited for the script");
	if (has(more, "ipcleft")) ipc_left();

	if (stat("/proc/sys", &st) != 0 && errno == ENOENT)
		check(stat("/proc/self/status", &st) == 0 && stat("/proc/1", &st) != 0 &&
		      stat("/proc/cpuinfo", &st) != 0,
		      "/proc has its own processes alone: no init, no kernel settings");
	else {
		check((flags_of("/proc") & ST_RDONLY) != 0,
		      "/proc is the whole one, read only (a kernel before Linux 5.8)");
		whole_proc();
	}
	check((flags_of("/sys") & ST_RDONLY) && stat("/sys/devices", &st) == 0 && mounts_under("/sys") == 0,
	      "/sys is there, read only, with nothing mounted in it");
	check(stat(ZYRUN_TASKS_MOUNT "/cgroup.procs", &st) != 0 && stat(ZYRUN_TASKS_PARENT, &st) != 0 &&
	      open(ZYRUN_TASKS_MOUNT "/cgroup.procs", O_WRONLY) < 0 &&
	      refused(mount("cgroup2", ZYRUN_TASKS_MOUNT, "cgroup2", 0, NULL)),
	      "no group of processes is there to write a process into, and none can be mounted: the group an app is "
	      "in is the one it stays in");

	if (net) {
		check((fd = socket(AF_INET, SOCK_DGRAM, 0)) >= 0 && close(fd) == 0,
		      "an internet socket (AF_INET) is made");
		check(refused(socket(AF_UNIX, SOCK_STREAM, 0)) && refused(socket(AF_NETLINK, SOCK_RAW, 0)),
		      "a local socket and a netlink one are refused (EPERM)");
		check(stat("/etc/hosts", &st) == 0, "/etc has hosts");
		check(getenv("ZY_NET_WANTED") && strcmp(getenv("ZY_NET_WANTED"), "/tmp/.zy-net-wanted") == 0 &&
		      writes("/tmp/.zy-net-wanted", "") && unlink("/tmp/.zy-net-wanted") == 0,
		      "ZY_NET_WANTED names a file of /tmp, which it makes and takes away");
		/* The system's certificates, where the start named a file (--ca) */
		if (getenv("ZY_CA_FILE"))
			check(strcmp(getenv("ZY_CA_FILE"), ZYRUN_CA) == 0 && (fd = open(ZYRUN_CA, O_RDONLY)) >= 0 && close(fd) == 0 &&
			      open(ZYRUN_CA, O_WRONLY) < 0 && unlink(ZYRUN_CA) != 0,
			      "the certificates file is at " ZYRUN_CA ", named by ZY_CA_FILE, read and never written");
	} else {
		check(refused(socket(AF_UNIX, SOCK_STREAM, 0)) && refused(socket(AF_INET, SOCK_DGRAM, 0)) &&
		      refused(socket(AF_INET6, SOCK_DGRAM, 0)) && refused(socket(AF_NETLINK, SOCK_RAW, 0)),
		      "socket() is refused (EPERM): local, internet, netlink");
		check(stat("/etc/hosts", &st) != 0 && stat("/etc/resolv.conf", &st) != 0 && stat(ZYRUN_CA, &st) != 0 &&
		      !getenv("ZY_CA_FILE") && !getenv("ZY_NET_WANTED"),
		      "/etc has no hosts, no resolv.conf and no certificates file, and no ZY_NET_WANTED");
	}
	check(refused(kill(1, 0)) && refused(kill(-1, 0)) && refused(kill(getppid(), 0)),
	      "kill() to init, to everyone and to its parent is refused (EPERM)");
	check(kill(getpid(), 0) == 0, "kill() to itself goes on");
	check(refused(mount("none", "/tmp", "tmpfs", 0, NULL)) && refused(umount2("/tmp", MNT_DETACH)),
	      "mount() and umount2() are refused (EPERM)");
	check(refused(unshare(CLONE_NEWNS)) && refused(setuid(1000)),
	      "unshare() and setuid() are refused (EPERM)");
	check(refused((int)setsid()) && refused(setpgid(0, 0)),
	      "no session and no process group of its own: setsid() and setpgid() are refused (EPERM)");
	processes();
	stopped_is_stopped();
	no_links();
	pairs(net);
	locks();
	no_peek();
	moves();
	own_alone();
	owners();

	check(no_caps("CapEff") && no_caps("CapPrm") && no_caps("CapInh") && no_caps("CapBnd") &&
	      no_caps("CapAmb"), "no capability: CapEff, CapPrm, CapInh, CapBnd and CapAmb are zero");
	/* Asked of the kernel by its own calls, which every kernel with the
	 * two has. /proc/self/status says the same in lines of its own, but
	 * NoNewPrivs is there only from Linux 4.10: /proc is read here for
	 * what has no call */
	check(prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 1, "no new rights: the kernel says no_new_privs is on");
	check(prctl(PR_GET_SECCOMP, 0, 0, 0, 0) == 2, "the filter is on: the kernel says seccomp is in filter mode (2)");
	check((fd = open("/proc/self/oom_score_adj", O_RDONLY)) >= 0 && read(fd, v, 4) == 4 &&
	      strncmp(v, "1000", 4) == 0 && close(fd) == 0, "its out-of-memory score is 1000");
	check((fd = open("/proc/self/oom_score_adj", O_WRONLY)) < 0 || (write(fd, "0", 1) < 0 && close(fd) == 0),
	      "and it cannot lower it");

	snprintf(pid, sizeof pid, "%ld\n", (long)getpid());
	check(writes("/data/pid", pid), "its process id left in /data");
	printf("  in the box: %d failed\n", fails);
	if (has(more, "storm") && fails == 0) {
		fflush(stdout);
		storm();
	}
	if (has(more, "ipcwait") && fails == 0) {
		fflush(stdout);
		for (;;) pause();
	}
	return fails != 0;
}
