/* SPDX-License-Identifier: GPL-3.0-only */
/* The input devices of a handheld with a keyboard, an Xbox pad and a
 * Bluetooth pad plugged in, for tools/ownkeys-check.py: open, ioctl, read
 * and /dev/input's listing over them. The keyboard sends POWER and the
 * volume keys, and both pads send POWER, MENU's code and rumble too, so a
 * search that asks for the code alone takes one of them. A case may plug in
 * two more headphone jacks as well: a PS5 pad's, and one of a second sound
 * card. */
#ifndef OWNKEYS_WORLD_H
#define OWNKEYS_WORLD_H

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <linux/input.h>

enum { W_KBD, W_XBOX, W_BT, W_POWER, W_PAD, W_KEYS, W_JACK, W_PSJACK, W_CARDJACK, W_COUNT };

typedef struct {
	const char *name;
	unsigned    bus, vendor;
	int         keys[40];           /* 0 ends them */
	bool        jack, rumble, axes;
} w_dev;

#define W_PADKEYS BTN_SOUTH, 0x131, 0x133, 0x134, 0x136, 0x137, BTN_SELECT, BTN_START, BTN_MODE
static const w_dev w_devs[W_COUNT] = {
	[W_KBD]   = { "A keyboard", 3, 0x04d9, { KEY_ENTER, 1, 25, 30, 44, 45, 103, 105, 106, 108,
	                                         KEY_VOLUMEDOWN, KEY_VOLUMEUP, KEY_POWER, BTN_MODE }, false, false, false },
	[W_XBOX]  = { "An Xbox pad", 3, 0x045e, { W_PADKEYS, 0x2c0, KEY_POWER }, true, true, true },
	[W_BT]    = { "A Bluetooth pad", 5, 0x054c, { W_PADKEYS, 0x2c0, KEY_VOLUMEUP, KEY_POWER }, true, true, true },
	[W_POWER] = { "The power key", 0x19, 0, { KEY_POWER }, false, false, false },
	[W_PAD]   = { "The joypad", 0x19, 1, { W_PADKEYS, 0x2c0 }, false, true, true },
	[W_KEYS]  = { "gpio-keys", 0x19, 1, { KEY_VOLUMEDOWN, KEY_VOLUMEUP }, false, false, false },
	/* ALSA's, with no bus */
	[W_JACK]  = { "Headphones", 0, 0, { 0 }, true, false, false },
	/* The kernel's names, drivers/hid/hid-playstation.c and sound/core/jack.c */
	[W_PSJACK]   = { "DualSense Wireless Controller Headset Jack", 3, 0x054c, { 0 }, true, false, false },
	[W_CARDJACK] = { "A sound card's Headphone Jack", 0, 0, { 0 }, true, false, false },
};

/* Where sysfs has each, as /sys/class/input/eventN points to it; NULL is a
 * device under none of the kernel's sound cards */
static const char *const w_places[W_COUNT] = {
	[W_JACK]     = "../../devices/platform/soc/5096000.codec/sound/card0",
	[W_PSJACK]   = "../../devices/platform/soc/5200000.usb/usb1/1-1/1-1:1.3/0003:054C:0CE6.0001",
	[W_CARDJACK] = "../../devices/platform/soc/5200000.usb/usb1/1-1/1-1:1.0/sound/card1",
};
/* A plug in each jack, and a read of the switches that fails */
static bool w_plug[W_COUNT], w_sw_fails;

/* eventN is w_devs[w_at[N]], the folder listed in the same order */
static int  w_at[W_COUNT];
static bool w_there[W_COUNT], w_open[W_COUNT], w_grab[W_COUNT];
static bool w_refuse;               /* another program holds what is asked for (EVIOCGRAB) */
static bool w_link_fails;           /* no node's place in sysfs can be read */
/* Pulled out and put back since it was opened: that file is dead, the node is there */
static bool w_stale[W_COUNT];
static int  w_opens;
static struct input_event w_q[W_COUNT][32];
static int  w_qn[W_COUNT];
#define W_FD 100
#define W_WATCH 90

static int w_node(int dev)
{
	int i;

	for (i = 0; i < W_COUNT; i++)
		if (w_at[i] == dev) return i;
	return -1;
}
/* How many are there */
static int w_all(void)
{
	int i, n = 0;

	for (i = 0; i < W_COUNT; i++) n += w_there[i];
	return n;
}
/* The file a program holds for `dev` */
#define FD(dev) (W_FD + (dev))

static void w_set(int first)
{
	static const int out_first[] = { W_PSJACK, W_CARDJACK, W_KBD, W_XBOX, W_BT, W_POWER, W_PAD, W_KEYS, W_JACK };
	static const int out_last[]  = { W_POWER, W_PAD, W_KEYS, W_JACK, W_BT, W_XBOX, W_KBD, W_CARDJACK, W_PSJACK };
	int i;

	for (i = 0; i < W_COUNT; i++) {
		w_at[i] = (first ? out_first : out_last)[i];
		w_there[i] = i != W_PSJACK && i != W_CARDJACK;
		w_open[i] = w_grab[i] = w_stale[i] = w_plug[i] = false;
		w_qn[i] = 0;
	}
	w_opens = 0;
	w_sw_fails = w_link_fails = false;
}

static ssize_t w_readlink(const char *path, char *to, size_t len)
{
	char at[256];
	int n;

	if (w_link_fails || sscanf(path, "/sys/class/input/event%d", &n) != 1 || n < 0 || n >= W_COUNT || !w_there[w_at[n]]) {
		errno = ENOENT;
		return -1;
	}
	snprintf(at, sizeof at, "%s/input%d/event%d",
	         w_places[w_at[n]] ? w_places[w_at[n]] : "../../devices/platform/other", n + 7, n);
	if (len > strlen(at)) len = strlen(at);
	memcpy(to, at, len);
	return (ssize_t)len;
}

static int w_openf(const char *path, int flags, ...)
{
	int n;

	(void)flags;
	if (sscanf(path, "/dev/input/event%d", &n) != 1 || n < 0 || n >= W_COUNT || !w_there[w_at[n]]) {
		errno = ENOENT;
		return -1;
	}
	w_open[w_at[n]] = true;
	w_stale[w_at[n]] = false;
	w_opens++;
	return FD(w_at[n]);
}

static int w_closef(int fd)
{
	if (fd >= W_FD && fd < W_FD + W_COUNT) w_open[fd - W_FD] = false;
	return 0;
}

static void w_bit(void *to, size_t len, int b)
{
	if ((size_t)b / 8 < len) ((unsigned char *)to)[b / 8] |= (unsigned char)(1 << (b % 8));
}

static int w_ioctl(int fd, unsigned long req, ...)
{
	const w_dev *d;
	const size_t len = req & 0xffff;
	const int what = (int)(req >> 16 & 0xfff);
	void *p;
	va_list ap;
	int i;

	if (fd < W_FD || fd >= W_FD + W_COUNT) { errno = EBADF; return -1; }
	if (w_stale[fd - W_FD] || !w_there[fd - W_FD]) { errno = ENODEV; return -1; }
	d = &w_devs[fd - W_FD];
	va_start(ap, req);
	if (what == 0x102) {
		const bool on = va_arg(ap, int) != 0;

		va_end(ap);
		if (on && w_refuse) { errno = EBUSY; return -1; }
		w_grab[fd - W_FD] = on;
		return 0;
	}
	p = va_arg(ap, void *);
	va_end(ap);
	if (what == 0x100) {
		*(struct input_id *)p = (struct input_id){ (uint16_t)d->bus, (uint16_t)d->vendor, 1, 1 };
	} else if (what == 0x101) {
		snprintf(p, len, "%s", d->name);
	} else if (what == 0x105) {
		if (w_sw_fails) { errno = ENODEV; return -1; }
		if (d->jack && w_plug[fd - W_FD]) w_bit(p, len, SW_HEADPHONE_INSERT);
	} else if (what == 0x200 + EV_KEY) {
		for (i = 0; d->keys[i]; i++) w_bit(p, len, d->keys[i]);
	} else if (what == 0x200 + EV_SW) {
		if (d->jack) w_bit(p, len, SW_HEADPHONE_INSERT);
	} else if (what == 0x200 + EV_FF) {
		if (d->rumble) w_bit(p, len, FF_RUMBLE);
	} else if (what == 0x200 + EV_ABS) {
		if (d->axes) for (i = 0; i < 0x12; i++) if (i < 6 || i > 0xf) w_bit(p, len, i);
	} else if (what >= 0x300 && what < 0x340) {
		const int a = what - 0x300;

		if (!d->axes) { errno = EINVAL; return -1; }
		*(struct input_absinfo *)p = a >= 0x10 ? (struct input_absinfo){ 0, -1, 1, 0, 0, 0 }
		                           : a == 2 || a == 5 ? (struct input_absinfo){ 0, 0, 255, 0, 0, 0 }
		                           : (struct input_absinfo){ 0, -32768, 32767, 16, 128, 0 };
	}
	return 0;
}

/* The kernel's time of what is put next, in microseconds */
static uint64_t w_us;

static void w_put(int dev, int type, int code, int value)
{
	w_q[dev][w_qn[dev]++] = (struct input_event){ .time = { (time_t)(w_us / 1000000), (suseconds_t)(w_us % 1000000) },
	                                              .type = (uint16_t)type, .code = (uint16_t)code, .value = value };
}

/* The watch's queue: the nodes made since */
static int w_made[8], w_nmade;

struct inotify_event;
static ssize_t w_plugs(void *to, size_t len);

static ssize_t w_read(int fd, void *to, size_t len)
{
	const int dev = fd - W_FD;
	size_t n;

	if (fd == W_WATCH) return w_plugs(to, len);
	if (dev < 0 || dev >= W_COUNT || !w_there[dev] || w_stale[dev]) { errno = ENODEV; return -1; }
	n = len / sizeof w_q[0][0];
	if ((int)n > w_qn[dev]) n = (size_t)w_qn[dev];
	if (!n) { errno = EAGAIN; return -1; }
	memcpy(to, w_q[dev], n * sizeof w_q[0][0]);
	w_qn[dev] -= (int)n;
	memmove(w_q[dev], w_q[dev] + n, (size_t)w_qn[dev] * sizeof w_q[0][0]);
	return (ssize_t)(n * sizeof w_q[0][0]);
}

/* /dev/input, in w_at's order after "mice" */
static int w_dirat;
static struct dirent w_ent;
static DIR *w_opendir(const char *p)
{
	w_dirat = -1;
	return strcmp(p, "/dev/input") ? NULL : (DIR *)&w_ent;
}
static struct dirent *w_readdir(DIR *d)
{
	(void)d;
	if (w_dirat < 0) snprintf(w_ent.d_name, sizeof w_ent.d_name, "mice");
	else if (w_dirat < W_COUNT) snprintf(w_ent.d_name, sizeof w_ent.d_name, "event%d", w_dirat);
	else return NULL;
	w_dirat++;
	return &w_ent;
}
static void w_rewinddir(DIR *d) { (void)d; w_dirat = -1; }
static int w_closedir(DIR *d) { (void)d; return 0; }

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("  FAIL " __VA_ARGS__); printf(" (%s)\n", #cond); } } while (0)

#define open(...)     w_openf(__VA_ARGS__)
#define close(fd)     w_closef(fd)
#define ioctl(...)    w_ioctl(__VA_ARGS__)
#define read(f, t, n) w_read(f, t, n)
#define readlink(p, t, n) w_readlink(p, t, n)
#define opendir(p)    w_opendir(p)
#define readdir(d)    w_readdir(d)
#define rewinddir(d)  w_rewinddir(d)
#define closedir(d)   w_closedir(d)

#endif
