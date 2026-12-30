/* SPDX-License-Identifier: GPL-3.0-only */
/* POWER pressed while the launcher waits for the update program.
 *
 * The program writes the boot partition there: on the start's own thread for a
 * change of the update channel that a power cut stopped (up_channel_copy), on
 * the main thread for one made in MENU (up_channel_save), which also waits for
 * the first, and for System Update's Roll Back (up_go_back). None may take
 * POWER's press (Power Button on Press, no music): it is the launcher's when
 * it looks at the button again, once.
 * Nor may it end the program halfway, nor leave the watchdog to restart the
 * handheld while the card is slow.
 *
 * The functions are the launcher's own, cut from src/main.c, src/platform.c
 * and src/device/pixel2.c by mk/checks/check-channel-power.mk, with the power
 * key's queue a pipe and the update program a script that waits to be told. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "powerhold.h"
#include "spawn.h"

/* ---- what the launcher has around them ---- */

static char dir[] = "/tmp/channel-power.XXXXXX", userdata[64];
static const char *P_ROOT = dir, *P_CARD = dir, *P_USERDATA = userdata;
static atomic_int held, holds, fed, asked;

static void wdog_hold(const char *what) { (void)what; held++; holds++; }
static void wdog_release(void) { held--; }
static void wdog_feed(void) { fed++; }
static void plat_set_power_pressed(bool on) { if (on) asked++; }

static unsigned now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void nap_ms(int ms) { usleep((useconds_t)ms * 1000); }

/* The key's own rule, and the queue the kernel keeps of it */
static powerhold power;
static bool plat_power_event(bool down) { return powerhold_key(&power, down, now_ms()); }
static bool plat_power_due(void) { return powerhold_due(&power, now_ms()); }
static bool plat_power_clicked(void) { return powerhold_clicked(&power); }

#define EV_KEY 1
#define CODE_POWER 116
enum { IN_NONE, IN_POWER };
struct input_event { struct timeval time; unsigned short type, code; int value; };
static int fd_power = -1, key = -1;
static const void *plat_profile(void) { return NULL; }
static int ie_code(const void *p, int code) { (void)p; return code == CODE_POWER ? IN_POWER : IN_NONE; }
bool device_power_pressed(void);
int plat_run(char *const argv[], const char *const envkv[], const char *workdir);

static void press(void)
{
	struct input_event ev[2] = { { .type = EV_KEY, .code = CODE_POWER, .value = 1 },
	                             { .type = EV_KEY, .code = CODE_POWER, .value = 0 } };

	if (write(key, ev, sizeof ev) != (ssize_t)sizeof ev) perror("the key's queue");
}

static pthread_mutex_t up_channel_lock = PTHREAD_MUTEX_INITIALIZER;
static bool g_up_test, g_up_channel_due;
static unsigned g_up_read_at;
static bool up_have(void) { return true; }
static bool up_running(void) { return false; }
static void up_spawn(const char *cmd) { (void)cmd; (void)g_up_read_at; (void)g_up_channel_due; }
static bool up_channel_store(bool test, bool change);

#include "platform_run.c"
#include "device_power.c"
#include "main_slot.c"
#include "main_copy.c"
#include "main_save.c"
#include "main_back.c"

/* The files and the database are check-startwrites' own; here the step that
 * waits for the program is the whole of it */
static bool up_channel_store(bool test, bool change)
{
	bool ok = up_channel_slot(change ? "prepare-stable" : "finish-channel", test);

	if (ok && change) g_up_test = test;
	return ok;
}

/* ---- the check ---- */

static int fails;

static void check(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

static void put(const char *name, const char *text, int mode)
{
	char p[128];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", dir, name);
	if (!(f = fopen(p, "w"))) { perror(p); exit(1); }
	fputs(text, f);
	fclose(f);
	if (chmod(p, (mode_t)mode)) perror(p);
}

static void gone(const char *name)
{
	char p[128];

	snprintf(p, sizeof p, "%s/%s", dir, name);
	unlink(p);
}

/* What the program said of itself so far */
static bool said(const char *what)
{
	char p[128], text[1024];
	size_t n;
	FILE *f;

	snprintf(p, sizeof p, "%s/said", dir);
	if (!(f = fopen(p, "r"))) return false;
	n = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[n] = '\0';
	return strstr(text, what) != NULL;
}

/* At most `ms`: the ceiling of what must come, or how long what must not come
 * is waited for */
static bool until_said(const char *what, int ms)
{
	unsigned t0 = now_ms();

	while (!said(what))
		if (now_ms() - t0 > (unsigned)ms) return false;
		else nap_ms(10);
	return true;
}

/* MENU's thread at its wait: under the hold, which it takes once before it */
static bool until_held(int ms)
{
	unsigned t0 = now_ms();

	while (holds != 1)
		if (now_ms() - t0 > (unsigned)ms) return false;
		else nap_ms(1);
	return true;
}

static void *the_start(void *arg) { (void)arg; up_channel_copy(); return NULL; }

typedef struct { bool to, saved; } choice;
static void *the_menu(void *arg) { choice *c = arg; c->saved = up_channel_save(c->to); return NULL; }

/* The program's own "go" let go, POWER looked at as the launcher does next */
static void after(const char *what, int held_was)
{
	char line[160];
	int n = 0;

	while (n < 5 && device_power_pressed()) n++;
	snprintf(line, sizeof line, "  ...and POWER's press is the launcher's after it, once (%d)", n);
	check(n == 1, line);
	snprintf(line, sizeof line, "  ...%s waited under the watchdog's hold, let go at the end", what);
	check(held_was == 1 && held == 0, line);
	check(asked == 0, "  ...and no power-off was asked for by the wait");
	power = (powerhold){ 0 };
	asked = 0;
}

static void both(void)
{
	choice c = { true, false };
	pthread_t s, m;
	int h;

	gone("go");
	gone("said");
	g_up_test = false;
	fed = holds = 0;
	pthread_create(&s, NULL, the_start, NULL);
	check(until_said("finish-channel stable", 20000), "a start finishes a change that a cut stopped, on its own thread");
	pthread_create(&m, NULL, the_menu, &c);
	h = until_held(20000) ? (int)held : 0;
	check(fed == 0, "  ...and does not feed the watchdog in the main loop's place");
	press();
	/* plat_run looks at the button ten times a second */
	check(!until_said("TERM", 1500), "POWER pressed meanwhile does not end the program");
	put("go", "", 0644);
	pthread_join(s, NULL);
	pthread_join(m, NULL);
	check(said("finish-channel: whole"), "  ...which writes to its end");
	check(c.saved && g_up_test, "  ...and MENU's own change, which waited for it, is made");
	after("MENU", h);
}

static void menu(void)
{
	choice c = { false, false };
	pthread_t m;
	int h;

	gone("go");
	gone("said");
	g_up_test = true;
	pthread_create(&m, NULL, the_menu, &c);
	check(until_said("prepare-stable stable", 20000), "a change in MENU waits for the program");
	h = held;
	press();
	check(!until_said("TERM", 1500), "POWER pressed meanwhile does not end it");
	put("go", "", 0644);
	pthread_join(m, NULL);
	check(said("prepare-stable: whole") && c.saved && !g_up_test, "  ...and the change is made");
	after("MENU", h);
}

static void *the_page(void *arg) { (void)arg; up_go_back(); return NULL; }

static void back(void)
{
	pthread_t m;
	int h;

	gone("go");
	gone("said");
	g_up_read_at = 1;
	pthread_create(&m, NULL, the_page, NULL);
	check(until_said("rollback", 20000), "Roll Back waits for the program");
	h = held;
	press();
	check(!until_said("TERM", 1500), "POWER pressed meanwhile does not end it");
	put("go", "", 0644);
	pthread_join(m, NULL);
	check(said("rollback: whole"), "  ...it writes the way back to its end");
	check(g_up_read_at == 0, "  ...and the page reads at once how that went");
	after("the page", h);
}

int main(void)
{
	int q[2];

	printf("check-channel-power:\n");
	if (!mkdtemp(dir) || pipe(q)) { perror("channel-power-check"); return 1; }
	snprintf(userdata, sizeof userdata, "%s/r36s", dir);
	fd_power = q[0];
	key = q[1];
	fcntl(fd_power, F_SETFL, O_NONBLOCK);
	put("zyperos-update",
	    "#!/bin/sh\n"
	    "trap 'echo \"$1: TERM\" >> said; exit 1' TERM\n"
	    "echo \"$1 $7\" >> said\n"
	    "while [ ! -e go ]; do sleep 0.05; done\n"
	    "echo \"$1: whole\" >> said\n"
	    "[ ! -e code ] || exit \"$(cat code)\"\n", 0700);
	both();
	menu();
	back();
	put("code", "2\n", 0644);
	check(!up_channel_slot("finish-channel", true), "a program that says no is a no");
	gone("code");
	check(up_channel_slot("finish-channel", true), "  ...one that says yes a yes");
	gone("zyperos-update");
	check(!up_channel_slot("finish-channel", true), "  ...and one that is not there a no");
	gone("go");
	gone("said");
	rmdir(dir);
	printf(fails ? "check-channel-power: %d FAILED\n" : "check-channel-power: all passed\n", fails);
	return fails != 0;
}
