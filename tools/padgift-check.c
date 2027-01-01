/* SPDX-License-Identifier: GPL-3.0-only */
/* check-padgift: who has the joypad, at each moment of the in-game menu over a
 * port, on a pad made in this computer's own kernel (/dev/uinput).
 *
 * portkeys's own lines (tools/padgift-check.py cuts them out: the read that
 * stops at MENU let go, the menu's start with the buttons' files, the joypad
 * taken and let go of) and the launcher's (src/device/padgift.h, padq.h),
 * between them this file's stand-ins:
 *   - portkeys is this program, the menu the same one started again, half as
 *     slow as an R36S's launcher on its way;
 *   - a reader of its own file beside them is every other program that has the
 *     pad: zyhome, or the port where it has no copy. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <linux/input.h>
#include <linux/uinput.h>

#include "portmenu.h"
#include "portpad.h"
#include "device/padgift.h"
#include "device/padq.h"

static int fails;
static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	fflush(stdout);
	fails += !ok;
}
static int64_t us_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
static void ms(int n) { usleep((useconds_t)n * 1000); }

/* ---- the pad, and another one's file of it */
static int  ui = -1, other = -1;
static char pad_path[64];
static bool node_made;

static void put(int type, int code, int value)
{
	struct input_event e[2] = { { .type = (uint16_t)type, .code = (uint16_t)code, .value = value },
	                            { .type = EV_SYN, .code = SYN_REPORT } };

	if (write(ui, e, sizeof e) != (ssize_t)sizeof e) perror("uinput");
}
static void tap(int code) { put(EV_KEY, code, 1); ms(4); put(EV_KEY, code, 0); }

static int pad_make(void)
{
	const int keys[] = { BTN_SOUTH, BTN_EAST, BTN_SELECT, BTN_START, BTN_MODE };
	char sys[64] = "", dir[160], node[64] = "", line[32] = "";
	struct uinput_setup us = { .id = { .bustype = BUS_HOST, .vendor = 1 }, .name = "The check's joypad" };
	unsigned a = 0, b = 0;
	struct dirent *e;
	DIR *d;
	FILE *f;
	size_t i;

	if ((ui = open("/dev/uinput", O_RDWR | O_CLOEXEC)) < 0) return 77;
	ioctl(ui, UI_SET_EVBIT, EV_KEY);
	for (i = 0; i < sizeof keys / sizeof keys[0]; i++) ioctl(ui, UI_SET_KEYBIT, keys[i]);
	if (ioctl(ui, UI_DEV_SETUP, &us) < 0 || ioctl(ui, UI_DEV_CREATE) < 0 || ioctl(ui, UI_GET_SYSNAME(sizeof sys), sys) < 0) return 77;
	snprintf(dir, sizeof dir, "/sys/devices/virtual/input/%s", sys);
	if (!(d = opendir(dir))) return 77;
	while ((e = readdir(d))) if (!strncmp(e->d_name, "event", 5)) snprintf(node, sizeof node, "%.40s", e->d_name);
	closedir(d);
	snprintf(pad_path, sizeof pad_path, "/dev/input/%.40s", node);
	for (i = 0; i < 50 && access(pad_path, F_OK) != 0; i++) ms(10);   /* udev's */
	if (access(pad_path, F_OK) != 0) {
		snprintf(dir + strlen(dir), sizeof dir - strlen(dir), "/%.40s/dev", node);
		if (!(f = fopen(dir, "r"))) return 77;
		if (!fgets(line, sizeof line, f) || sscanf(line, "%u:%u", &a, &b) != 2) { fclose(f); return 77; }
		fclose(f);
		mkdir("/dev/input", 0755);
		if (mknod(pad_path, S_IFCHR | 0600, makedev(a, b)) != 0) return 77;
		node_made = true;
	}
	return 0;
}

/* What the other one's file got since the last look: the last key pressed, 0 */
static int others(void)
{
	struct input_event e;
	int k = 0;

	while (read(other, &e, sizeof e) == (ssize_t)sizeof e)
		if (e.type == EV_KEY && e.value == 1) k = e.code;
	return k;
}

/* ---- portkeys: what its cut lines name */
#define PK_DEVICES 16
#define PK_PASS_MAX 64
typedef struct { int64_t us; int code, value; } pk_key;
static int K;
static bool pkkeys_menu(void *k, int code) { (void)k; return code == BTN_MODE; }
static bool pkkeys_relevant(void *k, int code, int value) { (void)k; (void)value; return code == BTN_MODE; }
static struct pollfd fds[PK_DEVICES];
static int  n, powfd = -1;
static bool has_menu[PK_DEVICES], dropped[PK_DEVICES], resync[PK_DEVICES], idle_input;
static clockid_t ev_clock = CLOCK_MONOTONIC;
static char buzz_node[300];
static int64_t menu_up_us, menu_since;
static const char *menu_elf, *menu_tag = "PORTS", *menu_game = "game", *menu_arg2;
static bool net_wanted(pid_t pg) { (void)pg; return false; }
static bool usb_own(const struct input_event *e) { (void)e; return true; }
static void key_seen(int i, const struct input_event *e) { (void)i; (void)e; }
static void vpad_axis(int code, int value) { (void)code; (void)value; }
/* The port's pad, portkeys's copy: the last thing it was told */
static int copy_code, copy_value, copy_reports;
static void pc_event(int type, int code, int value)
{
	if (type == EV_KEY) { copy_code = code; copy_value = value; }
	if (type == EV_SYN) copy_reports++;
}
static bool pads_name(char *v, size_t len);
static void pads_give(void);
static void pads_free(void);
/* A kernel with no pidfds (the Brick's), while `old` */
static bool old;
#define syscall(nr, a, b) (old ? (errno = ENOSYS, -1L) : syscall(nr, a, b))
#include "padgift.inc"
#undef syscall

/* A pass of its loop over the joypad: true for MENU let go in it */
static bool pass(void)
{
	pk_key keys[PK_PASS_MAX];
	int nk = 0;
	bool unreliable = false, plugged = false;
	int64_t cutoff = us_now();

	menu_up_us = 0;
	if (!read_device(0, keys, &nk, &unreliable, &plugged, &cutoff)) return false;
	return menu_up_us != 0;
}

/* ---- the menu: this program again. argv[4] says what it does:
 *   listen   reads 300 ms, writes what it got to $PADGIFT_SAID, ends
 *   alone    the same, the pad held by it (the Brick's launcher)
 *   die      holds the pad, then a crash
 *   stay     holds the pad until it is told to end */
static int g_ups;
static void gone(int code) { g_ups += code == BTN_MODE; }
static int menu_main(const char *how)
{
	const char *said = getenv("PADGIFT_SAID");
	const uint64_t up = plat_input_given();
	int fd = -1, i, node, downs = 0, ups = 0, flags;
	struct input_event e;
	FILE *f;

	ms(170);                       /* the loader, the display */
	sscanf(getenv("PADGIFT_PAD"), "/dev/input/event%d", &node);
	fd = padgift_open(getenv("PADGIFT_PAD"), node);
	if (fd < 0) return 9;
	flags = fcntl(fd, F_GETFD);
	padq_open(fd);
	if (strcmp(how, "listen") != 0) ioctl(fd, EVIOCGRAB, 1);
	ms(60);
	padq_drop(fd, up, gone);
	for (i = 0; i < 30; i++, ms(10))
		while (padq_read(fd, &e)) {
			downs += e.type == EV_KEY && e.code == BTN_MODE && e.value == 1;
			ups += e.type == EV_KEY && e.code == BTN_MODE && e.value == 0;
		}
	if ((f = fopen(said, "w"))) {
		fprintf(f, "%d %d %d %d %d\n", downs, ups, g_ups, up != 0, flags & FD_CLOEXEC);
		fclose(f);
	}
	if (!strcmp(how, "die")) raise(SIGKILL);
	if (!strcmp(how, "stay")) pause();
	return 0;
}
/* What it wrote, all 0 for nothing */
static struct { int downs, ups, dropped, told, shut; } S;
static void said_read(const char *path)
{
	FILE *f = fopen(path, "r");

	memset(&S, 0, sizeof S);
	if (!f) return;
	if (fscanf(f, "%d %d %d %d %d", &S.downs, &S.ups, &S.dropped, &S.told, &S.shut) != 5) S.downs = -1;
	fclose(f);
	unlink(path);
}

/* MENU tapped at the port, a second MENU `gap` ms after it, the menu `how` over it */
static int menu_round(const char *how, int gap)
{
	int64_t t = us_now();
	pid_t m;
	int st = 0;

	tap(BTN_SOUTH);                /* the port's */
	tap(BTN_MODE);
	if (gap == 0) tap(BTN_MODE);   /* both in the queue before portkeys looks */
	ck(pass(), "MENU let go is where the read stops");
	ck(menu_up_us > t && menu_up_us <= us_now(), "  its time is the kernel's");
	ck(copy_code == BTN_MODE && copy_value == 0, "  the port's own pad has the let-go, and nothing after it");
	menu_since = menu_up_us;
	m = menu_spawn(0, how);
	menu_since = 0;
	if (gap) { ms(gap); tap(BTN_MODE); }
	while (waitpid(m, &st, 0) < 0 && errno == EINTR) {}
	return st;
}

int main(int argc, char **argv)
{
	char said[64];
	int st;
	bool whole;
	pid_t p, m = 0;
	FILE *f;

	if (argc > 4 && !strcmp(argv[1], PORT_MENU_ARG)) return menu_main(argv[4]);
	if ((st = pad_make()) != 0) {
		printf("  skipped: no pad can be made here (no /dev/uinput, or not root)\n");
		return 0;
	}
	menu_elf = "/proc/self/exe";
	snprintf(said, sizeof said, "/tmp/padgift.%d", (int)getpid());
	setenv("PADGIFT_SAID", said, 1);
	setenv("PADGIFT_PAD", pad_path, 1);
	fds[0].fd = open(pad_path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	other = open(pad_path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fds[0].fd < 0 || other < 0) { perror(pad_path); return 1; }
	n = 1;
	has_menu[0] = true;
	padq_open(fds[0].fd);

	printf("a port with a copy of the joypad:\n");
	ck(pad_take(fds[0].fd), "portkeys holds the joypad");
	tap(BTN_SOUTH);
	ck(others() == 0, "  and it is nobody else's");
	pass();
	menu_round("listen", 60);
	said_read(said);
	ck(S.told && S.downs == 1 && S.ups == 1, "a second MENU 60 ms after the first is the menu's, though it was not there yet");
	ck(S.dropped == 0, "  and the first is not: portkeys read it");
	ck(S.shut, "  the file closed for what the menu starts");
	menu_round("listen", 0);
	said_read(said);
	ck(S.downs == 1 && S.ups == 1, "and one that came before portkeys read the first");
	menu_round("listen", 200);
	said_read(said);
	ck(S.downs == 1 && S.ups == 1, "and one while the menu looks for its buttons");

	printf("after the menu, Continue or Quit:\n");
	others();
	pads_free();
	tap(BTN_EAST);
	ck(others() == BTN_EAST, "the joypad is everybody's");
	ck(pad_take(fds[0].fd), "portkeys holds it again");
	pass();
	tap(BTN_SOUTH);
	pass();
	ck(copy_code == BTN_SOUTH && others() == 0, "and what is pressed goes to the port, through its copy");

	printf("a menu that holds the joypad itself (no pidfds in the kernel):\n");
	menu_round("alone", 60);
	said_read(said);
	ck(S.downs == 1 && S.ups == 1, "a second MENU is the menu's");
	pads_free();
	tap(BTN_EAST);
	ck(others() == BTN_EAST, "the joypad is everybody's after it");
	ck(pad_take(fds[0].fd), "and portkeys's again");
	pass();

	/* Where the devices went back to the wall clock no file is given */
	old = true;
	ev_clock = CLOCK_REALTIME;
	ck(!has_pidfds(), "the same kernel, and the menu with none of the files");
	/* 380: it is there from about 230 ms on, and listens for 300 */
	menu_round("alone", 380);
	said_read(said);
	ck(S.downs == 1 && S.ups == 1 && !S.told, "it opens its own, and a MENU pressed over it is its own");
	old = false;
	ev_clock = CLOCK_MONOTONIC;
	pads_free();
	ck(pad_take(fds[0].fd), "and portkeys's again after it");
	pass();

	printf("a menu that crashed with the joypad held:\n");
	st = menu_round("die", 60);
	said_read(said);
	ck(WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL, "it ended by a signal");
	others();
	ck(pad_take(fds[0].fd), "portkeys takes the joypad though its own file holds it still");
	tap(BTN_SOUTH);
	pass();
	ck(copy_code == BTN_SOUTH, "and has what is pressed");
	pads_free();
	tap(BTN_EAST);
	ck(others() == BTN_EAST, "let go of, it is everybody's");

	printf("a joypad that another program holds:\n");
	pass();
	ck(ioctl(other, EVIOCGRAB, 1) == 0 && !pad_take(fds[0].fd), "it is not taken from it");
	tap(BTN_SOUTH);
	ck(others() == BTN_SOUTH, "  and stays that one's");
	pads_free();
	tap(BTN_EAST);
	ck(others() == BTN_EAST, "  through pads_free too");
	ioctl(other, EVIOCGRAB, 0);
	ck(pad_take(fds[0].fd), "portkeys's once it is let go of");

	printf("portkeys killed while the menu is up:\n");
	fflush(stdout);
	if ((p = fork()) == 0) {
		char pidfile[80];

		tap(BTN_MODE);
		pass();
		menu_since = menu_up_us;
		m = menu_spawn(0, "stay");
		snprintf(pidfile, sizeof pidfile, "%s.pid", said);
		if ((f = fopen(pidfile, "w"))) { fprintf(f, "%d\n", (int)m); fclose(f); }
		ms(400);
		raise(SIGKILL);
	}
	waitpid(p, &st, 0);
	{
		char pidfile[80];

		snprintf(pidfile, sizeof pidfile, "%s.pid", said);
		if ((f = fopen(pidfile, "r"))) { if (fscanf(f, "%d", (int *)&m) != 1) m = 0; fclose(f); }
		unlink(pidfile);
	}
	for (st = 0; st < 100 && m > 0 && kill(m, 0) == 0; st++) ms(10);
	ck(m > 0 && st < 100, "the menu ends with it");
	/* This process stands for launch.sh, so its copy of the file goes too */
	close(fds[0].fd);
	others();
	tap(BTN_EAST);
	ck(others() == BTN_EAST, "and the joypad is everybody's");
	unlink(said);

	printf("the joypad gone while the menu is up:\n");
	fds[0].fd = open(pad_path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	padq_open(fds[0].fd);
	ck(pad_take(fds[0].fd), "portkeys holds it");
	tap(BTN_MODE);
	pass();
	m = menu_spawn(0, "alone");
	ms(260);
	ioctl(ui, UI_DEV_DESTROY);
	whole = waitpid(m, &st, 0) == m && WIFEXITED(st) && WEXITSTATUS(st) == 0;
	ck(whole, "the menu goes on without it");
	st = (int)(us_now() / 1000);
	pads_free();
	ck((int)(us_now() / 1000) - st < 500 && !pass(), "and portkeys sees that it went");
	unlink(said);
	if (node_made) unlink(pad_path);
	printf(fails ? "check-padgift: %d failed\n" : "check-padgift: PASS\n", fails);
	return fails != 0;
}
