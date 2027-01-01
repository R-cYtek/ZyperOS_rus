/* SPDX-License-Identifier: GPL-3.0-only */
/* The holds portkeys judges while it holds the joypad, over a port that reads
 * its copy and over your PICO-8 (tools/portkeys.c): START+SELECT ten seconds
 * makes SELECT held the MENU Button (tools/zychord.h's zyrescue) and MENU+
 * START goes home. zyhome hears nothing of the joypad then. The actual
 * functions, cut out at build time by tools/portkeys-flow-check.py; doubles
 * for the joypad, the copy and PICO-8's pad. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include "ctl.h"
#include "device/devinput.h"
#include "device/evcode.h"
#include "device/pixel2_input.h"
#include "pkcopy.h"
#include "pkhot.h"
#include "pkkeys.h"
#include "zychord.h"
#ifdef __linux__
#include <linux/input.h>
#else
#define EV_SYN 0
#define EV_KEY 1
#define EV_ABS 3
#define SYN_REPORT 0
#define KEY_MAX 0x2ff
#define ABS_MAX 0x3f
#define EVIOCGABS(k) (0x4000 + (k))
struct input_absinfo { int32_t value, minimum, maximum, fuzz, flat, resolution; };
#endif
#ifndef EVIOCGRAB
#define EVIOCGRAB 0x40044590ul
#endif
#define BITS_PER_LONG   (8 * sizeof(long))
#define NLONGS(n)       (((n) + BITS_PER_LONG - 1) / BITS_PER_LONG)
#define HAS(bits, b)    ((bits[(b) / BITS_PER_LONG] >> ((b) % BITS_PER_LONG)) & 1)

static long clock_ms;
static long now_ms(void) { return clock_ms; }
/* Only the repair's code reads it: the check compiles without it too */
static const struct { dev_input input; } DEV __attribute__((unused)) = { PIXEL2_INPUT };
static int menu_code = EVC_BTN_TRIGGER_HAPPY1;
static char home_flag[128], menu_flag[128];
#undef CTL_HOME_FLAG
#define CTL_HOME_FLAG home_flag
#undef CTL_MENU_FLAG
#define CTL_MENU_FLAG menu_flag

static pkhot HOT;
static pkcopy PC = { .fd = 3, .ff = -1 };
static int homes, loads, copied, pressed, let_goes;
static int kill_double(pid_t p, int s) { (void)p; homes += s == SIGUSR2; return 0; }
#define kill kill_double
static int ioctl_double(int fd, unsigned long r, void *p) { (void)fd; (void)r; (void)p; return 0; }
#define ioctl(fd, r, p) ioctl_double(fd, (unsigned long)(r), (void *)(intptr_t)(p))
static bool put_double(const pkcopy *c, uint16_t t, uint16_t code, int32_t v)
{
	(void)c; (void)code;
	copied += t == EV_KEY;
	pressed += t == EV_KEY && v == 1;
	return true;
}
#define pkcopy_put put_double
#define pkcopy_passes(t, c) ((void)(t), (void)(c), true)
/* What portkeys reads again as the MENU Button changes: what the launcher,
 * or the hold, left beside the socket */
static pkkeys K;
static void mk_keys_load(void)
{
	char w[16];

	loads++;
	K.menu_as = ctl_menu_read(ctl_dir(), w, sizeof w) && !strcmp(w, "select") ? IN_SELECT : IN_NONE;
}
/* The copy as the port starts, and launch.sh's FIFO */
static const char *menu_tag;
static bool port_hotkeys(const char *tag) { (void)tag; return false; }
static bool open_double(void) { return true; }
#define pkcopy_open(...) open_double()
#define pkcopy_rumble(c, pct) ((void)(c))
#define pkcopy_hush(c) ((void)(c))
#define pkcopy_close(c) ((void)(c))
#define pkcopy_js_of(p, js, n) ((void)(p), (void)(n), (js)[0] = '\0')
#define pkcopy_line(l, n, p, node, js, cjs) (snprintf(l, n, "%s=%s", p, node) > 0)
static int vpad_fd = 4, vpad_pad = 5;
static bool vpad_held, vpad_home;
static uint32_t vpad_sent;
static long vpad_looked, vpad_since;
static int64_t vpad_grab_ms;
static pid_t vpad_reader;
static bool p8_reads = true;
static zychord ZC;
static zyrescue RESCUE __attribute__((unused));   /* the code before the repair has none */
static bool vpad_read(void) { return p8_reads; }
static bool pad_all_up(void) { return true; }
static bool vpad_stick_rest(int pad) { (void)pad; return true; }
static void vpad_forward(void) { }
static void vpad_let_go(void) { let_goes++; vpad_held = false; }
#define pkhot_tick(h, ms) ((void)(h), (void)(ms))
#define pkhot_wait(h, ms) ((void)(h), (void)(ms), -1)
#define pkhot_resync(h, held) ((void)(h), (void)(held))
#define pkhot_bit(c) ((void)(c), 1u)
static int clock_double(clockid_t c, struct timespec *t)
{
	(void)c;
	t->tv_sec = clock_ms / 1000;
	t->tv_nsec = clock_ms % 1000 * 1000000;
	return 0;
}
#define clock_gettime clock_double
#include "portkeys-hold.inc"
#undef clock_gettime
#undef kill
/* The copy's sticks are pc_start's and the axes' to read, not the holds' */
static bool sticks_unread(void) { return pc_sticks; }

static int fails;
static void ck(bool ok, const char *what)
{
	if (!ok) { printf("FAIL: %s\n", what); fails++; }
}
static const unsigned long nothing[NLONGS(KEY_MAX + 1)];   /* no key down */
static bool over_port;                    /* the copy's side, else PICO-8's */
static int turn(void)
{
	return over_port ? (pc_wait = pc_poll(clock_ms, 5)) : vpad_poll(clock_ms, clock_ms, 5, CLOCK_MONOTONIC);
}
static void key(uint16_t code, int down)
{
	if (over_port) pc_event(EV_KEY, code, down);
	else vpad_event(code, down, clock_ms);
}
/* Time on, the loop's way: never asleep longer than the last turn asked */
static void on(long ms)
{
	const long end = clock_ms + ms;

	while (clock_ms < end) {
		const int w = turn();

		clock_ms = w < 0 || clock_ms + w > end ? end : clock_ms + (w > 0 ? w : 1);
	}
	turn();
}
static const char *word(void)
{
	static char w[16];

	ctl_menu_read(ctl_dir(), w, sizeof w);
	return w;
}
static void start(const char *as)
{
	unlink(home_flag);
	unlink(menu_flag);
	ctl_menu_write(ctl_dir(), as);
	mk_keys_load();
	homes = loads = copied = pressed = let_goes = 0;
	vpad_home = pc_held = vpad_held = false;
	clock_ms += 100000;
	pc_pad = 5;
	p8_reads = true;
	turn();                           /* the joypad taken */
	on(20);
}
static void both(const char *side)
{
	char what[160];
#define SAY(t) (snprintf(what, sizeof what, "%s: %s", side, t), what)

	start("menu");
	ck(over_port ? pc_held : vpad_held, SAY("the joypad is held"));
	key(EVC_BTN_SELECT, 1);
	on(30);
	key(EVC_BTN_START, 1);
	on(ZYRESCUE_MS - 50);
	ck(!strcmp(word(), "menu") && access(menu_flag, F_OK) != 0, SAY("START+SELECT for less than ten seconds is nothing"));
	on(60);
	ck(!strcmp(word(), "select"), SAY("START+SELECT held ten seconds makes SELECT held the MENU Button"));
	ck(access(menu_flag, F_OK) == 0, SAY("and it is left for the next launcher"));
	ck(loads == 1, SAY("and portkeys goes by it at once"));
	unlink(menu_flag);
	on(ZYRESCUE_MS + 1000);
	ck(loads == 1 && access(menu_flag, F_OK) != 0, SAY("once a hold"));
	key(EVC_BTN_START, 0);
	key(EVC_BTN_SELECT, 0);
	ck(!homes, SAY("and nothing goes home"));
	if (over_port) ck(copied == 4 && pressed == 2, SAY("the port has both presses and both let-gos"));
	key(EVC_BTN_SELECT, 1);
	on(ZYCHORD_HOLD_MS + 50);
	key(EVC_BTN_START, 1);
	on(HOME_HOLD_MS + 100);
	ck(homes == 1, SAY("SELECT held is MENU then: with START it goes home"));
	key(EVC_BTN_START, 0);
	key(EVC_BTN_SELECT, 0);
	key(EVC_BTN_SELECT, 1);
	on(30);
	key(EVC_BTN_START, 1);
	on(HOME_HOLD_MS + 2000);
	ck(homes == 1, SAY("START under a SELECT not held yet is their chord, not MENU's"));

	start("select");
	key(EVC_BTN_START, 1);
	key(EVC_BTN_SELECT, 1);
	on(ZYRESCUE_MS + 100);
	ck(!strcmp(word(), "select") && access(menu_flag, F_OK) != 0 && !loads, SAY("SELECT held MENU already: nothing is written"));

	/* zyhome judged a hold before the joypad was taken, and wrote it */
	start("menu");
	ctl_menu_write(ctl_dir(), "select");
	key(EVC_BTN_START, 1);
	key(EVC_BTN_SELECT, 1);
	on(ZYRESCUE_MS + 100);
	ck(loads == 1 && K.menu_as == IN_SELECT, SAY("SELECT held written by zyhome since: portkeys goes by it"));

	start("menu");
	key(EVC_BTN_START, 1);
	key(EVC_BTN_SELECT, 1);
	on(5000);
	key(EVC_BTN_SOUTH, 1);
	key(EVC_BTN_SOUTH, 0);
	on(ZYRESCUE_MS - 1000);
	ck(!strcmp(word(), "menu"), SAY("another button with them starts the wait again"));

	/* The joypad let go of mid-hold and taken again: the lift was not seen */
	start("menu");
	key(EVC_BTN_START, 1);
	key(EVC_BTN_SELECT, 1);
	on(5000);
	if (over_port) pc_rest();
	else vpad_let_go();
	vpad_looked = 0;
	on(ZYRESCUE_MS + 3000);
	ck(!strcmp(word(), "menu"), SAY("a hold from before the joypad was let go of is over"));

	/* Events lost, a let-go among them, and the joypad read again */
	start("menu");
	key(EVC_BTN_START, 1);
	key(EVC_BTN_SELECT, 1);
	on(5000);
	if (over_port) pc_resync(5, nothing);
	else vpad_resync();
	on(ZYRESCUE_MS + 3000);
	ck(!strcmp(word(), "menu"), SAY("a hold whose let-go was lost is over"));

	/* ...MENU's among them: START alone goes nowhere */
	start("menu");
	key((uint16_t)menu_code, 1);
	on(100);
	if (over_port) pc_resync(5, nothing);
	else vpad_resync();
	key(EVC_BTN_START, 1);
	on(HOME_HOLD_MS + 2000);
	ck(!homes, SAY("a MENU whose let-go was lost is up"));

	start("menu");
	key((uint16_t)menu_code, 1);
	key(EVC_BTN_START, 1);
	on(HOME_HOLD_MS + 100);
	ck(homes == 1 && access(home_flag, F_OK) == 0, SAY("MENU+START held still goes home"));
}
int main(void)
{
	char dir[] = "/tmp/portkeys-hold.XXXXXX", p[160];

	(void)sticks_unread();
	if (!mkdtemp(dir)) return 1;
	setenv("ZYPEROS_CTL_DIR", dir, 1);
	snprintf(home_flag, sizeof home_flag, "%s/home", dir);
	snprintf(menu_flag, sizeof menu_flag, "%s/select", dir);
	if (!freopen("/dev/null", "w", stderr)) return 1;
	over_port = true;
	both("over a port");
	over_port = false;
	both("over your PICO-8");

	/* Taken as the port starts (pc_start): from nothing held */
	over_port = true;
	start("menu");
	key((uint16_t)menu_code, 1);
	key(EVC_BTN_START, 1);
	on(100);
	pc_held = false;
	pc_start("/dev/null", 5, "/dev/input/event3");
	ck(pc_held, "the port's pad: the joypad is held");
	on(ZYRESCUE_MS + 100);
	ck(!homes && !strcmp(word(), "menu"), "the port's pad: a hold from before it was made is over");

	/* Not held: zyhome hears the joypad, and judges the hold alone */
	start("menu");
	pc_rest();
	pc_pad = 7;                       /* and never taken: another joypad */
	key(EVC_BTN_START, 1);
	key(EVC_BTN_SELECT, 1);
	on(ZYRESCUE_MS + 100);
	ck(!pc_held && !strcmp(word(), "menu"), "a port's joypad not held: the hold is zyhome's");
	over_port = false;
	start("menu");
	vpad_let_go();
	p8_reads = false;
	key(EVC_BTN_START, 1);
	key(EVC_BTN_SELECT, 1);
	on(ZYRESCUE_MS + 100);
	ck(!vpad_held && !strcmp(word(), "menu"), "PICO-8's joypad not held: the hold is zyhome's");
	unlink(home_flag);
	unlink(menu_flag);
	snprintf(p, sizeof p, "%s/%s", dir, CTL_MENU_NAME);
	unlink(p);
	rmdir(dir);
	if (!fails) printf("portkeys: START+SELECT held and MENU+START over a port and over your PICO-8\n");
	return fails != 0;
}
