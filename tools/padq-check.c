/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The kernel's queue of the handheld's buttons as the menu over a game opens
 * (src/device/padq.h), with a pipe for the device: what came up to the let-go
 * of the game's MENU goes, what came after it is read, in order, by the next
 * poll; a flush for anything else leaves nothing; and a device whose times are
 * the wall clock's is emptied, as they say nothing of the let-go's.
 *
 *     make check-menu-twice */
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

static int clock_ok = 1, clock_was = -1;
static int pq_ioctl(int fd, unsigned long req, ...);
#include <sys/ioctl.h>
#define ioctl pq_ioctl
#include "device/padq.h"
#undef ioctl

static int pq_ioctl(int fd, unsigned long req, ...)
{
	va_list ap;

	(void)fd;
	va_start(ap, req);
	if (req == EVIOCSCLOCKID) clock_was = *va_arg(ap, int *);
	va_end(ap);
	if (clock_ok) return 0;
	errno = EINVAL;
	return -1;
}

static int checks, fails, ups;
static void ck(bool ok, const char *what)
{
	checks++;
	if (!ok) { fails++; printf("  FAIL %s\n", what); }
}
static void gone(int code) { (void)code; ups++; }

static int in, out;
static void put(uint64_t us, int type, int code, int value)
{
	struct input_event ev = { .type = (uint16_t)type, .code = (uint16_t)code, .value = value };

	ev.time.tv_sec = (time_t)(us / 1000000);
	ev.time.tv_usec = (suseconds_t)(us % 1000000);
	if (write(out, &ev, sizeof ev) != (ssize_t)sizeof ev) ck(false, "a pipe");
}
/* A key at `us`, and the report's end the kernel sends with it */
static void button(uint64_t us, int code, int down)
{
	put(us, EV_KEY, code, down);
	put(us, EV_SYN, SYN_REPORT, 0);
}
/* What a poll reads, "M1 M0 ..." */
static const char *poll_all(void)
{
	static char said[256];
	struct input_event ev;
	size_t n = 0;

	said[0] = '\0';
	while (padq_read(in, &ev))
		if (ev.type == EV_KEY)
			n += (size_t)snprintf(said + n, sizeof said - n, "%s%c%d", n ? " " : "",
			                      ev.code == BTN_MODE ? 'M' : ev.code == BTN_SOUTH ? 'A' : '?', (int)ev.value);
	return said;
}

int main(void)
{
	const uint64_t up = 7123456789ull;      /* the game's MENU let go, two hours into a start */
	int p[2];

	if (pipe(p) != 0) return 1;
	in = p[0];
	out = p[1];
	fcntl(in, F_SETFL, O_NONBLOCK);
	padq_open(in);
	ck(clock_was == CLOCK_MONOTONIC && !padq_wall, "a device's times by CLOCK_MONOTONIC");

	/* A game's buttons, its MENU, and MENU again 25 ms after it */
	button(up - 900000, BTN_SOUTH, 1);
	button(up - 800000, BTN_SOUTH, 0);
	button(up - 60000, BTN_MODE, 1);
	button(up, BTN_MODE, 0);
	button(up + 25000, BTN_MODE, 1);
	button(up + 85000, BTN_MODE, 0);
	padq_drop(in, up, gone);
	ck(ups == 2, "each let-go thrown away is told, the second MENU's not");
	ck(padq_waits(), "what is kept needs no wait");
	padq_drop(in, up, gone);
	ck(ups == 2, "a second look throws nothing more away");
	ck(!strcmp(poll_all(), "M1 M0"), "MENU again, pressed while the menu was on its way, is the menu's");
	ck(!padq_waits(), "...once");

	/* Down as the menu opens, let go after */
	button(up, BTN_MODE, 0);
	button(up + 1, BTN_MODE, 1);
	padq_drop(in, up, gone);
	ck(!strcmp(poll_all(), "M1"), "a second MENU a microsecond after, down as the menu opens");
	button(up + 90000, BTN_MODE, 0);
	ck(!strcmp(poll_all(), "M0"), "...and let go in it");

	/* Nothing pressed since */
	button(up - 60000, BTN_MODE, 1);
	button(up, BTN_MODE, 0);
	padq_drop(in, up, gone);
	ck(!padq_waits() && !strcmp(poll_all(), ""), "the MENU that opened the menu is not read in it");

	/* A plain flush, a kept event in it too */
	button(up + 5, BTN_MODE, 1);
	button(up + 6, BTN_MODE, 0);
	padq_drop(in, up, gone);
	padq_drop(in, 0, gone);
	ck(!padq_waits() && !strcmp(poll_all(), ""), "a flush for anything else leaves nothing");

	/* No monotonic clock */
	clock_ok = 0;
	padq_open(in);
	button(1798000000000000ull, BTN_MODE, 1);
	padq_drop(in, up, gone);
	ck(padq_wall && !strcmp(poll_all(), ""), "times of the wall clock's say nothing: emptied");

	printf("padq-check: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
