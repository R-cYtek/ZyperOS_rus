/* SPDX-License-Identifier: GPL-3.0-only */
/* The pads and keyboards plugged into the handheld: what each button is, is
 * src/outpad.h's; this opens, reads and lets go of the devices. Included, not
 * linked, by each program that reads them: the launcher (src/device/outdev.c),
 * Diatom (diatom/port/usbpad.c) and portkeys, each with its own.
 *
 * Found by the kernel's own word for a node (its bus, in sysfs), so none of
 * the handheld's own is opened and closed again for it, which costs 10 to 50
 * ms each while the boot is busy (input_scan). A plug and an unplug come from
 * an inotify watch on /dev/input, in the poll set the shelf rests on, so one
 * is seen at once and nothing looks for it. A pad's nodes that say nothing of
 * use (its motion sensors, its touchpad) are left alone.
 *
 * USB alone: a Bluetooth headset's keys are not a pad's, and no handheld here
 * takes a Bluetooth pad yet. */
#include <sys/inotify.h>

#include "evown.h"
#include "padq.h"
#include "../outpad.h"

#define OUTDEV_DIR   "/dev/input"
#define OUTDEV_NODES 64
#define OUTDEV_LONGS ((KEY_MAX + 8 * (int)sizeof(long)) / (8 * (int)sizeof(long)))

_Static_assert(PADQ_MAX >= 3 + OUTPAD_MAX, "a kept event for each of the handheld's files and these");

static outpads outdev;
static int  outdev_fd[OUTPAD_MAX], outdev_node[OUTPAD_MAX];
static int  outdev_watch = -1;
static bool outdev_started;
static bool outdev_port_copy;          /* a port can mirror the copy through uinput */
static unsigned outdev_held_alone;      /* the kinds this process holds alone, bits of 1 << OUTPAD_* */
static bool outdev_mine[OUTPAD_MAX];   /* and whether each one is: a grab may be refused */
static uint64_t outdev_at;              /* the kernel's time of the event that is said, padq_us */
static bool outdev_full;                /* the reader's to set as an edge is said: the rest is the next poll's */
static bool outdev_busy;                /* a key of one went down or up, whatever it is; the reader's to clear */

static void outdev_hush(void *ctx, in_button b, bool down) { (void)ctx; (void)b; (void)down; }

/* Whether eventN is a USB device's */
static bool outdev_usb(int node)
{
	char path[64];
	unsigned bus = 0;
	FILE *f;

	snprintf(path, sizeof path, "/sys/class/input/event%d/device/id/bustype", node);
	if (!(f = fopen(path, "re"))) return false;
	if (fscanf(f, "%x", &bus) != 1) bus = 0;
	fclose(f);
	return bus == EVOWN_BUS_USB;
}

/* A uinput pad can call itself USB, with the very same id as the real
 * pad. Its sysfs parent, unlike its bus and name, is the kernel's own. */
static bool outdev_virtual(int node)
{
	char path[64], target[256];
	ssize_t n;

	snprintf(path, sizeof path, "/sys/class/input/event%d", node);
	n = readlink(path, target, sizeof target - 1);
	if (n < 0) {
		/* A pad removed during discovery no longer has a node. */
		if (errno != ENOENT) fprintf(stderr, "input: cannot check %s: %s\n", path, strerror(errno));
		return false;
	}
	target[n] = 0;
	return strstr(target, "/devices/virtual/input/") != NULL;
}

/* One of them held by this process alone, or let go of */
static void outdev_grab(int i, bool on)
{
	if (on == outdev_mine[i]) return;
	if (ioctl(outdev_fd[i], EVIOCGRAB, on ? 1 : 0) == 0 || !on) outdev_mine[i] = on;
}

static void outdev_take(int node)
{
	unsigned long keys[OUTDEV_LONGS], abs[ABS_MAX / (8 * sizeof(long)) + 1];
	struct input_id id;
	char path[32], name[64] = "";
	int i, fd, code;

	for (i = 0; i < OUTPAD_MAX; i++)
		if (outdev.p[i].kind != OUTPAD_NONE && outdev_node[i] == node) return;
	if (node < 0 || node >= OUTDEV_NODES || !outdev_usb(node)) return;
	snprintf(path, sizeof path, OUTDEV_DIR "/event%d", node);
	if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) return;
	padq_open(fd);
	memset(keys, 0, sizeof keys);
	memset(abs, 0, sizeof abs);
	memset(&id, 0, sizeof id);
	ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
	ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
	ioctl(fd, EVIOCGID, &id);
	ioctl(fd, EVIOCGNAME(sizeof name), name);
	if (outdev_port_copy && outpad_kind(keys, OUTDEV_LONGS) == OUTPAD_PAD && outdev_virtual(node)) {
		close(fd);
		return;
	}
	if ((i = outpad_add(&outdev, keys, OUTDEV_LONGS, id.vendor)) < 0) {
		fprintf(stderr, "input: %s event%d, USB %04x:%04x \"%s\"\n",
		        outpad_kind(keys, OUTDEV_LONGS) == OUTPAD_NONE ? "nothing to read on" : "no place left for",
		        node, id.vendor, id.product, name);
		close(fd);
		return;
	}
	for (code = 0; code <= ABS_MAX; code++) {
		struct input_absinfo ai;

		if (outpad_wants(code) && (abs[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long)))) & 1 &&
		    ioctl(fd, EVIOCGABS(code), &ai) == 0)
			outpad_axis(&outdev, i, code, ai.value, ai.minimum, ai.maximum, ai.flat);
	}
	outdev_fd[i] = fd;
	outdev_node[i] = node;
	outdev_mine[i] = false;
	outdev_grab(i, outdev_held_alone >> outdev.p[i].kind & 1);
	fprintf(stderr, "input: a USB %s on event%d, %04x:%04x \"%s\"\n",
	        outdev.p[i].kind == OUTPAD_PAD ? "pad" : "keyboard", node, id.vendor, id.product, name);
}

/* The watch first, then what is there already: one plugged in between is
 * seen twice, never missed */
static void outdev_start(void)
{
	int node;

	if (outdev_started) return;
	outdev_started = true;
	outdev_watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (outdev_watch < 0 || inotify_add_watch(outdev_watch, OUTDEV_DIR, IN_CREATE | IN_ATTRIB) < 0)
		fprintf(stderr, "input: no watch on " OUTDEV_DIR ": %s\n", strerror(errno));
	for (node = 0; node < OUTDEV_NODES; node++) outdev_take(node);
}

static void outdev_plugs(void)
{
	char buf[1024] __attribute__((aligned(__alignof__(struct inotify_event))));
	ssize_t n;
	bool lost = false;
	int node;

	while (outdev_watch >= 0 && (n = read(outdev_watch, buf, sizeof buf)) > 0) {
		const char *at = buf;

		while (at < buf + n) {
			const struct inotify_event *e = (const struct inotify_event *)at;

			if (e->mask & IN_Q_OVERFLOW) lost = true;
			else if (e->len && sscanf(e->name, "event%d", &node) == 1) outdev_take(node);
			at += sizeof *e + e->len;
		}
	}
	for (node = 0; lost && node < OUTDEV_NODES; node++) outdev_take(node);
}

/* Each device to the end of its queue, or to what came after `to` when that
 * is not 0, `say` told of the edges; one that is gone (ENODEV) lets go of all
 * it held. Then every node is looked at again: one pulled out and put back
 * since the last read has its old number, which outdev_plugs passed over as
 * the one still held, and one there was no place for has one now. */
static void outdev_read_to(outpad_say say, void *ctx, uint64_t to)
{
	bool gone = false;
	int i;

	for (i = 0; i < OUTPAD_MAX && !outdev_full; i++) {
		struct input_event ev;
		bool rest = false;

		if (outdev.p[i].kind == OUTPAD_NONE) continue;
		errno = 0;
		while (!rest && padq_read(outdev_fd[i], &ev)) {
			if ((rest = padq_keep(outdev_fd[i], &ev, to))) break;
			if (ev.type == EV_KEY) outdev_busy = true;
			outdev_at = padq_us(&ev);
			outpad_event(&outdev, i, ev.type, ev.code, ev.value, say, ctx);
			rest = outdev_full;
		}
		if (rest || errno == EAGAIN || errno == EINTR) continue;
		fprintf(stderr, "input: the USB device on event%d is gone\n", outdev_node[i]);
		padq_gone(outdev_fd[i]);
		close(outdev_fd[i]);
		outpad_gone(&outdev, i, say, ctx);
		gone = true;
	}
	for (i = 0; gone && i < OUTDEV_NODES; i++) outdev_take(i);
}

static void outdev_read(outpad_say say, void *ctx) { outdev_read_to(say, ctx, 0); }

/* What queued up thrown away, to `to` when that is not 0, and nothing held
 * any more */
static void outdev_flush_to(uint64_t to)
{
	outdev_full = false;
	outdev_plugs();
	outdev_read_to(outdev_hush, NULL, to);
	outpad_forget(&outdev);
}
__attribute__((unused)) static void outdev_flush(void) { outdev_flush_to(0); }

/* Those of `kinds` held by this process alone, the others let go of: these,
 * and one plugged in meanwhile. Asked again, one that was refused is tried
 * again. With `up`, for a caller that asks at each turn, one with a button
 * down waits until it is let go: another program that had the press would
 * never have its end. */
__attribute__((unused)) static void outdev_alone(unsigned kinds, bool up)
{
	int i;

	outdev_held_alone = kinds;
	for (i = 0; i < OUTPAD_MAX; i++) {
		const bool on = kinds >> outdev.p[i].kind & 1;

		if (outdev.p[i].kind == OUTPAD_NONE || (on && up && outdev.p[i].keys)) continue;
		outdev_grab(i, on);
	}
}

/* Whether a key of one is down, as the kernel says; what it had queued is
 * the caller's to throw away */
__attribute__((unused)) static bool outdev_down(void)
{
	int i, k;

	for (i = 0; i < OUTPAD_MAX; i++) {
		unsigned long keys[OUTDEV_LONGS];

		memset(keys, 0, sizeof keys);
		if (outdev.p[i].kind == OUTPAD_NONE || ioctl(outdev_fd[i], EVIOCGKEY(sizeof keys), keys) < 0) continue;
		for (k = 0; k < OUTDEV_LONGS; k++)
			if (keys[k]) return true;
	}
	return false;
}

/* Whether one of `kind` is plugged in now: the kernel asked, so one pulled
 * out since the last read is not (its buttons are let go at the next), but
 * one put back under its number is */
__attribute__((unused)) static bool outdev_there(int kind)
{
	struct input_id id;
	int i;

	for (i = 0; i < OUTPAD_MAX; i++)
		if (outdev.p[i].kind == kind &&
		    (ioctl(outdev_fd[i], EVIOCGID, &id) == 0 || outdev_usb(outdev_node[i]))) return true;
	return false;
}

/* The files a rest wakes for, into `p`: OUTDEV_FDS at most */
#define OUTDEV_FDS (OUTPAD_MAX + 1)
__attribute__((unused)) static nfds_t outdev_fds(struct pollfd *p)
{
	nfds_t n = 0;
	int i;

	if (outdev_watch >= 0) p[n++] = (struct pollfd){ .fd = outdev_watch, .events = POLLIN };
	for (i = 0; i < OUTPAD_MAX; i++)
		if (outdev.p[i].kind != OUTPAD_NONE) p[n++] = (struct pollfd){ .fd = outdev_fd[i], .events = POLLIN };
	return n;
}
