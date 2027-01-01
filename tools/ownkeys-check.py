#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-ownkeys: the handheld's POWER, MENU, volume keys and joypad are its own, whatever is
plugged in (src/device/evown.h).

Each program's own search for its keys, cut out of its source as it stands and built over a
handheld with a keyboard, an Xbox pad and a Bluetooth pad on it (tools/ownkeys/world.h), all three
sending POWER and listed first, then listed last: the launcher's (pixel2.c, brick.c and
rg35xxsp.c), Diatom's two ports', portkeys's, zyhome's, and plastron's hwdog, powerkey, usbdrive and splash. Then
src/device/outdev.c whole: the plugged-in ones read, a plug, an unplug and a flush; and so Diatom's
diatom/port/usbpad.c and portkeys's part for a USB pad over a port. No copy of any
of them lives here: a boundary that moved fails loudly."""
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PKG = 'plastron/buildroot/package'

BITS = '''
#define BITS_PER_LONG   (8 * (int)sizeof(long))
#define NLONGS(max)     (((max) + BITS_PER_LONG) / BITS_PER_LONG)
#define BIT_IS_SET(a,b) (((a)[(b) / BITS_PER_LONG] >> ((b) % BITS_PER_LONG)) & 1UL)
#define HAS(b, c)       BIT_IS_SET(b, c)
#define SW_NLONGS       NLONGS(SW_MAX)
'''
# The launcher passes over portkeys's copy of the joypad too (src/portpad.h), which is not here
NOCOPY = 'static bool portpad_is_copy(int fd) { (void)fd; return false; }\n'
OWN = '\tCHECK(!w_open[W_KBD] && !w_open[W_XBOX] && !w_open[W_BT], "a device from outside is kept open");\n'
# Two more headphone jacks, each with a plug in it: a PS5 pad's, and one of a second sound card
JACKS = '\tw_there[W_PSJACK] = w_there[W_CARDJACK] = w_plug[W_PSJACK] = w_plug[W_CARDJACK] = true;\n'


def reading(fd):
    """What the jack found reads: its own plug alone, and with a reading that fails the last one"""
    return f'''	CHECK(!w_open[W_PSJACK] && !w_open[W_CARDJACK], "a jack from outside is kept open");
	CHECK(jack_state() == 0 && !jack_present(), "nothing in the codec's jack");
	w_plug[W_JACK] = true;
	CHECK(jack_state() == 1 && jack_present(), "a plug in it");
	w_sw_fails = true;
	CHECK(jack_state() == -1, "a reading that fails is not known");
	CHECK(jack_present(), "and the plug is not taken for pulled out");
	w_sw_fails = w_plug[W_JACK] = false;
	CHECK(!jack_present(), "the plug pulled out");
	w_sw_fails = true;
	CHECK(!jack_present(), "and not for put in");
	w_sw_fails = false;
	{fd} = -1;
	w_there[W_JACK] = false;
	input_scan();
	CHECK({fd} == -1, "no jack of the codec's, and another is taken for it");
	w_there[W_JACK] = w_link_fails = true;
	input_scan();
	CHECK({fd} == -1, "a jack whose place cannot be read is taken for the codec's");
	w_link_fails = false;
'''


def given(others, more=''):
    """The menu over a port: portkeys's files taken for its own, nothing opened for a look, and with one missing
    the look of any other start. `others` lets go of what the case found before"""
    return f'''	{{
		char gift[128];
		uint64_t up;

		{others}
		w_opens = w_shut = 0;
		snprintf(gift, sizeof gift, "up=1234567890123 motor=%d %d:%d %d:%d %d:%d %d:%d", w_node(W_PAD), w_node(W_PAD),
		         FD(W_PAD), w_node(W_KEYS), FD(W_KEYS), w_node(W_JACK), FD(W_JACK), w_node(W_POWER), FD(W_POWER));
		setenv(PORTPAD_GIFT, gift, 1);
		up = plat_input_given();
		CHECK(up == 1234567890123u && w_shut == 4 && !getenv(PORTPAD_GIFT), "the files taken, for this program alone");
		input_scan();
		CHECK(fd_pad == FD(W_PAD) && fd_keys == FD(W_KEYS) && fd_power == FD(W_POWER) && jack_fd == FD(W_JACK), "each in its place");
		CHECK(w_opens == 0, "and no device opened for a look");
		{more}
		CHECK(!padgift_again(false), "all of them there: no second look");
		CHECK(plat_input_given() == 0, "no word of them: none");
		{others}
		w_opens = 0;
		snprintf(gift, sizeof gift, "up=0 motor=-1 %d:%d", w_node(W_PAD), FD(W_PAD));
		setenv(PORTPAD_GIFT, gift, 1);
		CHECK(plat_input_given() == 0, "no MENU let go");
		input_scan();
		CHECK(fd_pad == FD(W_PAD) && fd_keys == -1 && w_opens == 0, "the one that was given");
		CHECK(padgift_again(true), "one is missing");
		input_scan();
		CHECK(fd_pad == FD(W_PAD) && fd_keys == FD(W_KEYS) && fd_power == FD(W_POWER) && jack_fd == FD(W_JACK), "found by a look");
		CHECK(w_opens == w_all() - 1, "and the one that was given not opened again");
		setenv(PORTPAD_GIFT, "up=5 motor=-1 3:7 garbage", 1);
		CHECK(plat_input_given() == 5 && padgift_n == 0, "a file that is not there is passed over");
		unsetenv(PORTPAD_GIFT);
	}}
'''


def function(path, head):
    """A function of `path` whole, from its first line to the brace that closes it"""
    text = (ROOT / path).read_text()
    if text.count(head) != 1:
        sys.exit(f'check-ownkeys: {path} has {text.count(head)} of: {head}')
    at = text.index(head)
    end = text.index('\n}\n', at) + 3
    return f'#line {text[:at].count(chr(10)) + 1} "{path}"\n' + text[at:end]


def between(path, first, last):
    text = (ROOT / path).read_text()
    if text.count(first) != 1:
        sys.exit(f'check-ownkeys: {path} has {text.count(first)} of: {first}')
    at = text.index(first)
    return f'#line {text[:at].count(chr(10)) + 1} "{path}"\n' + text[at:text.index(last, at)]


# What each kept device is asked as it is opened (src/device/padq.h, diatom/port/padwait.h)
PADQ = 'static bool padq_wall;\n' + function('src/device/padq.h', 'static inline void padq_open(int fd)\n{')
# And the files portkeys gives the in-game menu over a port (src/device/padgift.h), with its two names from
# src/portpad.h, whose portpad_is_copy is NOCOPY's here
GIFT_NAMES = ''.join(l + '\n' for l in (ROOT / 'src/portpad.h').read_text().splitlines() if l.startswith('#define PORTPAD_GIFT'))
PADGIFT = ('static int w_shut;\nstatic int w_fcntl(int fd, int cmd, int v) '
           '{ (void)cmd; if (fd < W_FD) { errno = EBADF; return -1; } w_shut += v == FD_CLOEXEC; return 0; }\n'
           '#define fcntl(fd, cmd, v) w_fcntl(fd, cmd, v)\n' + GIFT_NAMES +
           (ROOT / 'src/device/padgift.h').read_text().replace('#include "portpad.h"\n', '') + '#undef fcntl\n')
PADCLOCK = 'static bool g_pad_mono;\n' + function('diatom/port/padwait.h', 'static inline bool diatom_pad_clock(int fd)\n{')

CASES = {
    'the launcher, pixel2.c': (BITS + NOCOPY + PADQ + PADGIFT + '''
#define RK_JACK 1
#define RK_FN_SW -1
static int fd_pad, pad_node, motor_node, fd_keys, fd_power, jack_fd, mute_fd;
static bool own_motor;
static void stick_probe(void) { }
static void plat_motor_found(bool on) { own_motor = on; }
''' + function('src/device/pixel2.c', 'static void input_scan(void)\n{'), '''
	fd_pad = pad_node = motor_node = fd_keys = fd_power = jack_fd = mute_fd = -1;
	input_scan();
	CHECK(fd_power == FD(W_POWER), "POWER");
	CHECK(fd_pad == FD(W_PAD) && pad_node == w_node(W_PAD), "the joypad");
	CHECK(fd_keys == FD(W_KEYS), "the volume keys");
	CHECK(jack_fd == FD(W_JACK), "the jack");
	CHECK(own_motor && motor_node == w_node(W_PAD), "the motor");
''' + OWN + given('fd_pad = pad_node = motor_node = fd_keys = fd_power = jack_fd = mute_fd = -1;',
                    'CHECK(motor_node == w_node(W_PAD), "the motor");')),
    'the launcher, brick.c': (BITS + NOCOPY + PADQ + PADGIFT + '''
static int fd_pad, fd_keys, fd_power, jack_fd;
static bool plat_in_wants_axis(int code) { return code < 2; }
static void plat_in_axis(int c, int v, int a, int b, int f) { (void)c; (void)v; (void)a; (void)b; (void)f; }
''' + function('src/device/brick.c', 'static void input_scan(void)\n{'), '''
	fd_pad = fd_keys = fd_power = jack_fd = -1;
	input_scan();
	CHECK(fd_power == FD(W_POWER), "POWER");
	CHECK(fd_pad == FD(W_PAD), "the joypad");
	CHECK(fd_keys == FD(W_KEYS), "the volume keys");
	CHECK(jack_fd == FD(W_JACK), "the jack");
''' + OWN + given('fd_pad = fd_keys = fd_power = jack_fd = -1;')),
    'the launcher, rg35xxsp.c': (BITS + NOCOPY + PADQ + PADGIFT + '''
static int fd_pad, pad_node, fd_keys, fd_power, jack_fd;
static void stick_probe(void) { }
''' + function('src/device/rg35xxsp.c', 'static void input_scan(void)\n{')
    + function('src/device/rg35xxsp.c', 'static int jack_state(void)\n{')
    + function('src/device/rg35xxsp.c', 'static int jack_present(void)\n{'), '''
	fd_pad = pad_node = fd_keys = fd_power = jack_fd = -1;
''' + JACKS + '''	input_scan();
	CHECK(fd_power == FD(W_POWER), "POWER");
	CHECK(fd_pad == FD(W_PAD) && pad_node == w_node(W_PAD), "the joypad");
	CHECK(fd_keys == FD(W_KEYS), "the volume keys");
	CHECK(jack_fd == FD(W_JACK), "the jack");
''' + OWN + given('fd_pad = pad_node = fd_keys = fd_power = jack_fd = -1;') + JACKS + reading('jack_fd')),
    "Diatom, port/pixel2.c": (BITS + PADCLOCK + '''
#define RK_JACK 1
static int g_pad_fd, g_keys_fd, g_jack_fd;
static char g_pad_path[32], g_motor_path[32];
''' + function('diatom/port/pixel2.c', 'static void input_scan(void)\n{')
    + function('diatom/port/pixel2.c', 'static int jack_state(void)\n{')
    + '#define jack_present gain_jack_route\n' + function('diatom/port/pixel2.c', 'static int gain_jack_route(void)\n{'), '''
	char own[32];

	g_pad_fd = g_keys_fd = g_jack_fd = -1;
	g_pad_path[0] = g_motor_path[0] = 0;
''' + JACKS + '''	input_scan();
	snprintf(own, sizeof own, "/dev/input/event%d", w_node(W_PAD));
	CHECK(g_pad_fd == FD(W_PAD) && !strcmp(g_pad_path, own), "the joypad");
	CHECK(g_keys_fd == FD(W_KEYS), "the volume keys");
	CHECK(g_jack_fd == FD(W_JACK), "the jack");
	CHECK(!g_motor_path[0], "the motor is a plugged-in pad's");
''' + OWN + reading('g_jack_fd')),
    "Diatom, port/brick.c": (BITS + PADCLOCK + '''
static int g_pad_fd, g_keys_fd, g_jack_fd, g_axis_max;
''' + function('diatom/port/brick.c', 'static void input_scan(void)\n{'), '''
	g_pad_fd = g_keys_fd = g_jack_fd = -1;
	input_scan();
	CHECK(g_pad_fd == FD(W_PAD), "the joypad");
	CHECK(g_keys_fd == FD(W_KEYS), "the volume keys");
	CHECK(g_jack_fd == FD(W_JACK), "the jack");
''' + OWN),
    'portkeys': (between('tools/portkeys.c', '#define PK_DEVICES ', '\n') + '''
#define NLONGS(n)       (((n) + 8 * sizeof(long) - 1) / (8 * sizeof(long)))
#define HAS(b, c)       (((b)[(c) / (8 * sizeof(long))] >> ((c) % (8 * sizeof(long)))) & 1)
static struct pollfd fds[PK_DEVICES];
static bool has_menu[PK_DEVICES], has_vol[PK_DEVICES];
static int n, jack, powfd;
static char buzz_node[300], pad_path[300];
static void scan(int menu_code, int bright_code)
{
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	int clk_err = 0;

''' + between('tools/portkeys.c', '\twhile (d && (e = readdir(d)) && n < PK_DEVICES) {', '\tif (d) closedir(d);\n') + '''
	(void)clk_err;
}
''', '''
	int i, menus = 0, vols = 0, own_vols = 0;
	char own[32];

	n = 0;
	jack = powfd = -1;
	buzz_node[0] = pad_path[0] = 0;
	memset(has_menu, 0, sizeof has_menu);
	memset(has_vol, 0, sizeof has_vol);
	/* The Brick's MENU code, which every pad there is sends */
	scan(BTN_MODE, -1);
	snprintf(own, sizeof own, "/dev/input/event%d", w_node(W_PAD));
	CHECK(powfd == FD(W_POWER), "POWER");
	CHECK(jack == FD(W_JACK), "the jack");
	CHECK(!strcmp(buzz_node, own), "the motor");
	CHECK(!strcmp(pad_path, own), "the joypad a port gets a copy of");
	for (i = 0; i < n; i++) {
		if (has_menu[i]) { menus++; CHECK(fds[i].fd == FD(W_PAD), "MENU is a plugged-in pad's"); }
		if (has_vol[i]) { vols++; own_vols += fds[i].fd == FD(W_KEYS); }
	}
	CHECK(menus == 1, "one MENU");
	CHECK(own_vols == 1 && vols == 1, "the volume keys");
'''+ OWN),
    "Diatom, port/usbpad.c": ('''
#include "inbutton.h"
#include "platform_stub.h"
static ssize_t w_plugs(void *to, size_t len)
{
	struct inotify_event *e = to;

	(void)len;
	if (!w_nmade) { errno = EAGAIN; return -1; }
	memset(e, 0, sizeof *e + 16);
	e->mask = IN_CREATE;
	e->len = 16;
	snprintf(e->name, 16, "event%d", w_made[--w_nmade]);
	return (ssize_t)(sizeof *e + 16);
}
#define PLUGS_WHOLE 1
/* The kernel's numbers are held to Linux's by the handheld's own build */
#define ZYPEROS_EVCODE_LINUX_H
#include "../diatom/port/usbpad.c"
''', '''
	diatom_usb u;

	memset(&outdev, 0, sizeof outdev);
	memset(&g_usb, 0, sizeof g_usb);
	outdev_started = false;
	outdev_held_alone = 0;
	g_level_held = g_level_pressed = 0;
	w_there[W_XBOX] = w_there[W_KBD] = false;
	usbpad_poll(false, 0);
	CHECK(!diatom_port_usb(&u) && !u.held && !u.pressed, "nothing plugged in");
	w_there[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	usbpad_poll(false, 0);
	CHECK(diatom_port_usb(&u) && !w_grab[W_XBOX], "a pad that comes during a game");

	/* A tap between two polls, B held, the left stick pushed: a stick, never
	 * the d-pad here; the right one, and the hat, which is the d-pad */
	w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
	w_put(W_XBOX, EV_KEY, BTN_SOUTH, 0);
	w_put(W_XBOX, EV_KEY, 0x131, 1);
	w_put(W_XBOX, EV_ABS, ABS_X, -32768);
	w_put(W_XBOX, EV_ABS, ABS_RY, 32767);
	w_put(W_XBOX, EV_ABS, 0x11, -1);
	w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
	usbpad_poll(false, 0);
	diatom_port_usb(&u);
	CHECK(u.held == (DIATOM_BIT(DIATOM_BTN_B) | DIATOM_BIT(DIATOM_BTN_UP)), "held %x", (unsigned)u.held);
	CHECK(u.pressed == (u.held | DIATOM_BIT(DIATOM_BTN_A)), "pressed %x", (unsigned)u.pressed);
	CHECK(u.axes[0] == -0x7fff && !u.axes[1] && !u.axes[2] && u.axes[3] == 0x7fff, "the sticks");
	usbpad_poll(false, 0);
	diatom_port_usb(&u);
	CHECK(u.held && !u.pressed, "a press is new once");
	w_put(W_XBOX, EV_KEY, BTN_MODE, 1);
	usbpad_poll(false, 0);
	diatom_port_usb(&u);
	CHECK(u.pressed == DIATOM_BIT(DIATOM_BTN_MENU) && !usbpad_menu_up(), "the guide is MENU");
	w_us = 7000000;
	w_put(W_XBOX, EV_KEY, BTN_MODE, 0);
	w_us = 7030000;
	w_put(W_XBOX, EV_KEY, BTN_MODE, 1);
	usbpad_poll(false, 0);
	CHECK(usbpad_menu_up() == 7000000, "when it was let go, by the kernel's clock");
	usbpad_poll(false, 0);
	CHECK(!usbpad_menu_up(), "in that poll alone");

	/* The menu's time over a pause, and an unplug */
	usbpad_reset();
	diatom_port_usb(&u);
	CHECK(!u.held && !u.pressed, "after a pause");
	w_put(W_XBOX, EV_KEY, 0x133, 1);
	usbpad_poll(false, 0);
	w_there[W_XBOX] = false;
	usbpad_poll(false, 0);
	CHECK(!diatom_port_usb(&u) && !u.held && !u.axes[0], "pulled out with a button and a stick held");

	/* A keyboard: a pad's buttons, and the volume, never a core's */
	w_there[W_KBD] = true;
	w_made[w_nmade++] = w_node(W_KBD);
	w_put(W_KBD, EV_KEY, 45, 1);
	w_put(W_KBD, EV_KEY, KEY_VOLUMEUP, 1);
	w_put(W_KBD, EV_KEY, KEY_VOLUMEUP, 0);
	w_put(W_KBD, EV_KEY, KEY_POWER, 1);
	usbpad_poll(false, 0);
	CHECK(diatom_port_usb(&u) && u.held == DIATOM_BIT(DIATOM_BTN_A), "a keyboard's X is A");
	CHECK(usbpad_level_keys() == DIATOM_LEVEL_KEY_VOLUME_UP && !usbpad_level_keys(), "its volume key once");

	/* MENU held, on the handheld or on what is plugged in: brightness, and
	 * so until the key is let go */
	w_put(W_KBD, EV_KEY, KEY_VOLUMEUP, 1);
	usbpad_poll(true, 0);
	CHECK(usbpad_level_keys() == DIATOM_LEVEL_KEY_BRIGHTNESS_UP, "MENU+VOL, MENU the handheld's");
	usbpad_poll(false, 0);
	CHECK(usbpad_level_keys() == DIATOM_LEVEL_KEY_BRIGHTNESS_UP, "held on after MENU");
	w_put(W_KBD, EV_KEY, KEY_VOLUMEUP, 0);
	w_there[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	usbpad_poll(false, 0);
	CHECK(!usbpad_level_keys(), "and let go");
	w_put(W_XBOX, EV_KEY, BTN_MODE, 1);
	usbpad_poll(false, 0);
	CHECK(usbpad_held() & DIATOM_BIT(DIATOM_BTN_MENU), "the pad's MENU, for the handheld's volume keys");
	w_put(W_KBD, EV_KEY, KEY_VOLUMEDOWN, 1);
	usbpad_poll(false, 0);
	CHECK(usbpad_level_keys() == DIATOM_LEVEL_KEY_BRIGHTNESS_DOWN, "MENU+VOL, MENU the pad's");
'''),
    'portkeys, what is plugged in': ('''
#include "outpad.h"
#include "device/pixel2_input.h"
#include "device/brick_input.h"
#include "../../tools/zychord.h"
#include "../../tools/pkkeys.h"
#include "../../tools/pkusb.h"
#include "../../tools/pkcopy.h"
#define pkcopy_js_of(node, js, n) snprintf(js, n, "/dev/input/js9")
#include "platform_stub.h"
static ssize_t w_plugs(void *to, size_t len)
{
	struct inotify_event *e = to;

	(void)len;
	if (!w_nmade) { errno = EAGAIN; return -1; }
	memset(e, 0, sizeof *e + 16);
	e->mask = IN_CREATE;
	e->len = 16;
	snprintf(e->name, 16, "event%d", w_made[--w_nmade]);
	return (ssize_t)(sizeof *e + 16);
}
#define PLUGS 1
/* A helper can report the same bus, vendor and buttons as a real pad.
 * The kernel puts its event node under devices/virtual instead. */
static bool virtual_pad;
static ssize_t w_link(const char *path, char *buf, size_t len)
{
	int n;
	if (sscanf(path, "/sys/class/input/event%d", &n) != 1 || n < 0 || n >= W_COUNT) return -1;
	return snprintf(buf, len, "../../devices/%s/input/input9/event%d",
	                virtual_pad && w_at[n] == W_XBOX ? "virtual" : "platform/usb1/1-1", n);
}
#undef readlink
#define readlink w_link
#include "device/outread.c"
#undef input_event_sec
#undef input_event_usec
#define input_event_sec  time.tv_sec
#define input_event_usec time.tv_usec
/* The R36S's kind of handheld, with sticks, and the Pixel 2's, with none */
static const struct { dev_input input; } STICKS = { { DEV_KEYS(PIXEL2_KEYS), {
	{ true, ABS_X, ABS_Y, IN_LEFT, 0 }, { true, ABS_RX, ABS_RY, IN_RS_LEFT, 0 } } } },
	NONE = { PIXEL2_INPUT }, PRO = { BRICKPRO_INPUT };
static __typeof__(STICKS) *dev;
#define DEV (*dev)
static bool pc_held, vpad_held, idle_input, pc_sticks;
static char pc_hide[640];
static char said[512];
static void pc_event(uint16_t type, uint16_t code, int32_t v)
{
	if (pc_held) snprintf(said + strlen(said), sizeof said - strlen(said), "%d:%d:%d ", type, code, v);
}
static int hot;
static pkkeys K;
static void vpad_axis(uint16_t code, int32_t v) { (void)code; (void)v; }
static bool relevant(int code) { return code == BTN_TRIGGER_HAPPY1 || code == KEY_VOLUMEUP; }
#define pkkeys_relevant(k, code, v) ((void)(k), (void)(v), relevant(code))
''' + between('tools/portkeys.c', '/* ---- a USB pad over the port',
               '/* Beside an app this process is') + '''
static void pad_key(const struct input_event *e) { hot += e->value; }
/* A pass: what the port's pad was told, and what pkkeys got, by code */
static pk_key keys[16];
static int nk;
static const char *pass(void)
{
	bool lost = false;

	said[0] = 0;
	nk = 0;
	idle_input = false;
	usb_read(keys, &nk, &lost, 5000);
	usb_hold();
	CHECK(!lost, "a pass thrown away");
	return said;
}
static bool own(int type, int code, int v)
{
	struct input_event e;

	memset(&e, 0, sizeof e);
	e.type = (uint16_t)type; e.code = (uint16_t)code; e.value = v;
	return usb_own(&e);
}
#define IS(want) CHECK(!strcmp(pass(), want), "the port's pad was told '%s'", said)
''', '''
	int sticks;

	for (sticks = 0; sticks < 2; sticks++) {
		dev = sticks ? &STICKS : &NONE;
		memset(&outdev, 0, sizeof outdev);
		memset(&USB, 0, sizeof USB);
		memset(usb_axes, 0, sizeof usb_axes);
		memset(w_grab, 0, sizeof w_grab);
		memset(w_qn, 0, sizeof w_qn);
		outdev_started = vpad_held = pc_sticks = usb_joined = false;
		outdev_held_alone = 0;
		w_there[W_XBOX] = false;
		usb_start(FD(W_PAD));
		CHECK(!pc_sticks && !pc_hide[0], "no USB pad: the joypad's copy as it is");
		pc_held = true;
		usb_go();
		IS("");

		/* A pad that comes while the port runs, held for the port at once,
		 * and the keyboard left to it */
		w_there[W_XBOX] = true;
		w_made[w_nmade++] = w_node(W_XBOX);
		IS("");
		CHECK(w_grab[W_XBOX] && !w_grab[W_KBD], "the pad held, the keyboard the port's");
		w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
		hot = 0;
		IS("1:304:1 0:0:0 ");
		CHECK(hot == 1 && nk == 0 && idle_input, "as the joypad's own A, and somebody there");

		/* Both hold A: down once, up with the last */
		CHECK(!own(EV_KEY, BTN_SOUTH, 1), "A again from the joypad");
		w_put(W_XBOX, EV_KEY, BTN_SOUTH, 0);
		IS("");
		CHECK(own(EV_KEY, BTN_SOUTH, 0), "the last to let go is the one heard");

		/* The guide is the handheld's MENU, whatever its code is */
		w_put(W_XBOX, EV_KEY, BTN_MODE, 1);
		w_put(W_XBOX, EV_KEY, BTN_MODE, 0);
		pass();
		CHECK(nk == 2 && keys[0].code == BTN_TRIGGER_HAPPY1 && keys[0].value == 1 && keys[1].value == 0, "MENU");

		/* The keyboard: its volume keys, and nothing else but somebody there */
		w_put(W_KBD, EV_KEY, 45, 1);
		w_put(W_KBD, EV_KEY, 45, 0);
		w_put(W_KBD, EV_KEY, KEY_POWER, 1);
		w_put(W_KBD, EV_KEY, KEY_VOLUMEUP, 1);
		w_put(W_KBD, EV_KEY, KEY_VOLUMEUP, 0);
		IS("");
		CHECK(nk == 2 && keys[0].code == KEY_VOLUMEUP && idle_input, "a keyboard's volume keys alone");

		/* The left stick: the joypad's, or its d-pad where it has none */
		w_put(W_XBOX, EV_ABS, ABS_X, 32767);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		pass();
		CHECK(!strcmp(said, sticks ? "3:0:32767 3:1:0 0:0:0 " : "1:547:1 0:0:0 "), "pushed right: '%s'", said);
		CHECK(own(EV_ABS, ABS_Y, 9) == !sticks, "the joypad's own stick at rest");
		w_put(W_XBOX, EV_ABS, ABS_X, 0);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		pass();
		CHECK(!strcmp(said, sticks ? "3:0:0 3:1:0 0:0:0 " : "1:547:0 0:0:0 "), "let go: '%s'", said);
		CHECK(own(EV_ABS, ABS_Y, 9), "the joypad's own stick again");

		/* Pulled out with B held */
		w_put(W_XBOX, EV_KEY, 0x131, 1);
		pass();
		w_there[W_XBOX] = false;
		IS("1:305:0 0:0:0 ");

		/* Back, and the launcher up over the port with A held: nothing is
		 * held here, and the pad is the launcher's */
		w_there[W_XBOX] = true;
		w_made[w_nmade++] = w_node(W_XBOX);
		w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
		pass();
		w_put(W_XBOX, EV_ABS, ABS_X, 32767);
		w_put(W_XBOX, EV_ABS, 0x10, 1);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		pass();
		said[0] = 0;
		usb_let_go();
		CHECK(!strcmp(said, sticks ? "3:0:0 3:1:0 0:0:0 " : ""), "the port's stick to its middle: '%s'", said);
		pc_held = false;
		CHECK(!w_grab[W_XBOX] && own(EV_KEY, BTN_SOUTH, 0), "let go of for the launcher");
		/* What was pressed in the launcher is queued here too, and A, the
		 * hat and the stick are held yet as the port goes on: no press of
		 * it reaches the port, nor MENU, but the stick is where it is */
		w_put(W_XBOX, EV_KEY, BTN_MODE, 1);
		w_put(W_XBOX, EV_KEY, BTN_MODE, 0);
		w_put(W_XBOX, EV_KEY, BTN_SOUTH, 0);
		w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
		w_put(W_KBD, EV_KEY, KEY_VOLUMEUP, 1);
		usb_drain();
		IS("");
		CHECK(nk == 0, "a key of the launcher's time");
		pc_held = true;
		said[0] = 0;
		usb_hold();
		CHECK(w_grab[W_XBOX] && !strcmp(said, sticks ? "3:0:32767 3:1:0 0:0:0 " : ""), "held again: '%s'", said);
		w_put(W_XBOX, EV_ABS, ABS_Y, 1);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		IS("");
		w_put(W_XBOX, EV_KEY, BTN_SOUTH, 0);
		w_put(W_XBOX, EV_ABS, 0x10, 0);
		w_put(W_XBOX, EV_ABS, ABS_X, 0);
		w_put(W_XBOX, EV_ABS, ABS_Y, 0);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		pass();
		CHECK(!strcmp(said, sticks ? "3:0:0 3:1:0 0:0:0 " : ""), "their let-gos: '%s'", said);
		w_put(W_XBOX, EV_ABS, 0x10, 1);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		IS("1:547:1 0:0:0 ");
		CHECK(idle_input, "a hat is somebody there");
		w_put(W_XBOX, EV_ABS, 0x10, 0);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		pass();

		/* Another program held the pad: asked again, once no button of it is
		 * down, whose end that program would never have */
		pc_held = false;
		pass();
		pc_held = w_refuse = true;
		pass();
		CHECK(!w_grab[W_XBOX], "refused");
		w_refuse = false;
		w_put(W_XBOX, EV_KEY, 0x131, 1);
		pass();
		CHECK(!w_grab[W_XBOX], "not under a press");
		w_put(W_XBOX, EV_KEY, 0x131, 0);
		pass();
		CHECK(w_grab[W_XBOX], "asked again");

		/* No copy of the joypad: the pad is the port's, but for MENU, and a
		 * let-go is not missed */
		w_put(W_XBOX, EV_KEY, 0x131, 1);
		pass();
		pc_held = false;
		w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
		w_put(W_XBOX, EV_KEY, 0x131, 0);
		w_put(W_XBOX, EV_KEY, BTN_MODE, 1);
		pass();
		CHECK(!w_grab[W_XBOX] && nk == 1 && own(EV_KEY, 0x131, 0) && own(EV_KEY, BTN_SOUTH, 0), "with no copy");
		w_there[W_XBOX] = false;
		pass();
	}

	/* AM2R on Brick Pro: gptokeyb mirrors the copy as a virtual USB Xbox
	 * pad. It hears an up only if the copy first gets that up. */
	dev = &PRO;
	memset(&outdev, 0, sizeof outdev);
	memset(&USB, 0, sizeof USB);
	memset(w_grab, 0, sizeof w_grab);
	memset(w_qn, 0, sizeof w_qn);
	outdev_started = pc_held = pc_sticks = usb_joined = false;
	outdev_held_alone = 0;
	w_there[W_XBOX] = false;
	usb_start(FD(W_PAD));
	pc_held = true;
	usb_go();
	virtual_pad = w_there[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	IS("");
	CHECK(!w_grab[W_XBOX] && !w_open[W_XBOX], "the virtual Xbox pad belongs to the game");
	{
		static const int codes[] = {
			BTN_SOUTH, EVC_BTN_DPAD_DOWN, EVC_BTN_DPAD_UP, BTN_START, BTN_SELECT, BTN_MODE, BTN_START
		};
		zychord z;

		zychord_init(&z);
		for (size_t i = 0; i < sizeof codes / sizeof codes[0]; i++) {
			const int code = codes[i];
			const zychord_btn b = zychord_btn_of(&DEV.input, code);
			const bool chord = b == ZC_START || b == ZC_MENU;
			long now = 200 * i;

			CHECK(own(EV_KEY, code, 1), "press %d", code);
			if (chord) zychord_key(&z, b == ZC_MENU, true, now);
			if (code == BTN_SELECT) CHECK(!z.start, "SELECT after a START tap is not SELECT+START");
			if (code == EVC_BTN_DPAD_DOWN || code == EVC_BTN_DPAD_UP)
				w_put(W_XBOX, EV_ABS, EVC_ABS_HAT0Y, code == EVC_BTN_DPAD_DOWN ? 1 : -1);
			else w_put(W_XBOX, EV_KEY, code, 1);
			w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
			IS("");
			bool up = own(EV_KEY, code, 0);
			CHECK(up, "release %d must reach the copy after its echo", code);
			if (chord && up) zychord_key(&z, b == ZC_MENU, false, now + 50);
			if (up) {
				if (code == EVC_BTN_DPAD_DOWN || code == EVC_BTN_DPAD_UP)
					w_put(W_XBOX, EV_ABS, EVC_ABS_HAT0Y, 0);
				else w_put(W_XBOX, EV_KEY, code, 0);
				w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
				IS("");
			}
		}
		CHECK(!zychord_due(&z, 2400), "separate START and MENU taps cannot go home");
	}
	virtual_pad = false;
	/* A real pad on the same event number, on a handheld with no sticks: the
	 * port's pad has them, and their clicks, and the pad's nodes are hidden */
	dev = &NONE;
	memset(&outdev, 0, sizeof outdev);
	memset(&USB, 0, sizeof USB);
	memset(usb_axes, 0, sizeof usb_axes);
	memset(w_grab, 0, sizeof w_grab);
	memset(w_qn, 0, sizeof w_qn);
	outdev_started = pc_held = pc_sticks = usb_joined = false;
	outdev_held_alone = 0;
	w_there[W_XBOX] = true;
	usb_start(FD(W_PAD));
	{
		char want[64];

		snprintf(want, sizeof want, " -/dev/input/event%d -/dev/input/js9", w_node(W_XBOX));
		CHECK(pc_sticks && !strcmp(pc_hide, want), "for the copy: '%s'", pc_hide);
	}
	pc_held = true;
	usb_go();
	CHECK(w_grab[W_XBOX], "held before the port has its first press");
	w_put(W_XBOX, EV_ABS, ABS_X, 32767);
	w_put(W_XBOX, EV_ABS, ABS_RY, -32768);
	w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
	IS("3:0:32767 3:1:0 3:3:0 3:4:-32767 0:0:0 ");
	said[0] = 0;
	usb_resync();
	CHECK(!strcmp(said, "3:0:32767 3:1:0 3:3:0 3:4:-32767 0:0:0 "), "held still, told again: '%s'", said);
	hot = 0;
	w_put(W_XBOX, EV_KEY, BTN_THUMBL, 1);
	w_put(W_XBOX, EV_KEY, BTN_THUMBL, 0);
	IS("1:317:1 1:317:0 0:0:0 ");
	CHECK(!hot && !nk, "L3 is the port's alone");
	w_there[W_XBOX] = false;
	pass();
	/* No copy could be made: none of it */
	pc_held = false;
	pc_sticks = true;
	usb_go();
	CHECK(!pc_sticks && !outdev.sticks, "no copy, no sticks of its own");
'''),
    'zyhome': ('''
#include "device/pixel2_input.h"
#include "../../tools/zychord.h"
#define MAX_PADS  8
#define NLONGS(n) (((n) + 8 * sizeof(long) - 1) / (8 * sizeof(long)))
#define HAS(b, c) (((b)[(c) / (8 * sizeof(long))] >> ((c) % (8 * sizeof(long)))) & 1)
static const dev_input g_input = PIXEL2_INPUT;
static struct pollfd fds[MAX_PADS];
static char g_pads[MAX_PADS][300];
static int n;
static void scan(void)
{
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	int i;

''' + between('tools/zyhome.c', '\twhile (d && (e = readdir(d)) && n < MAX_PADS) {', '\tif (d) closedir(d);\n\tif (!n) {') + '''
}
''', '''
	n = 0;
	scan();
	CHECK(n == 1 && fds[0].fd == FD(W_PAD), "MENU and START");
''' + OWN),
    'plastron, hwdog': ('static const char *g_input;\n' +
                        function(f'{PKG}/hwdog/src/hwdog.c', 'static int power_key_open(void)\n{'), '''
	CHECK(power_key_open() == FD(W_POWER), "POWER");
''' + OWN),
    'plastron, powerkey': ('#define BIT_IS_SET(array, bit) ((array)[(bit) / 8] & (1 << ((bit) % 8)))\n' +
                           function(f'{PKG}/powerkey/src/powerkey.c', 'static int open_power_key(void)\n{'), '''
	CHECK(open_power_key() == FD(W_POWER), "POWER");
''' + OWN),
    'plastron, usbdrive': (function(f'{PKG}/usbdrive/src/usbdrive.c', 'static int power_open(void)\n{') +
                           function(f'{PKG}/usbdrive/src/usbdrive.c', 'static bool input_has(int fd, int code)\n{') +
                           function(f'{PKG}/usbdrive/src/usbdrive.c', 'static int input_with(int code)\n{'), '''
	CHECK(power_open() == FD(W_POWER) && w_grab[W_POWER], "POWER");
	CHECK(!w_grab[W_KBD] && !w_grab[W_XBOX] && !w_grab[W_BT], "a device from outside held");
	CHECK(input_with(BTN_SOUTH) == FD(W_PAD), "the joypad");
	CHECK(input_with(KEY_VOLUMEUP) == FD(W_KEYS), "the volume keys");
''' + OWN),
    "plastron, splash's wait for POWER": ('''
static int polled, wrong;
static int w_poll(struct pollfd *p, nfds_t n, int ms)
{
	(void)ms;
	polled = (int)n;
	for (nfds_t i = 0; i < n; i++) {
		wrong += p[i].fd < FD(W_POWER);
		p[i].revents = POLLIN;
	}
	/* The keyboard's POWER first, the handheld's own at the second look */
	if (w_qn[W_KBD]) w_put(W_POWER, EV_KEY, KEY_POWER, 1);
	w_put(W_KBD, EV_KEY, KEY_POWER, 1);
	return 1;
}
#define poll w_poll
''' + function(f'{PKG}/splash/src/closedpic.h', 'static inline void closedpic_wait_power(void)\n{'), '''
	polled = wrong = 0;
	closedpic_wait_power();
	CHECK(polled == 1 && !wrong, "waits on a plugged-in one's POWER");
'''),
    'the plugged-in ones, outdev.c': ('''
#include "outpad.h"
#include "platform_stub.h"
static ssize_t w_plugs(void *to, size_t len)
{
	struct inotify_event *e = to;

	(void)len;
	if (!w_nmade) { errno = EAGAIN; return -1; }
	memset(e, 0, sizeof *e + 16);
	e->mask = IN_CREATE;
	e->len = 16;
	snprintf(e->name, 16, "event%d", w_made[--w_nmade]);
	return (ssize_t)(sizeof *e + 16);
}
#define PLUGS 1
#include "usbport.h"
static usb_port w_port = { .pads = true };
const usb_port *plat_usb_port(void) { return &w_port; }
#include "device/outdev.c"
''', '''
	in_state st;
	struct pollfd p[OUTDEV_FDS];
	int i;

	memset(&outdev, 0, sizeof outdev);
	outdev_started = false;
	outdev_held_alone = 0;
	w_there[W_XBOX] = false;
	outdev_start();
	CHECK(w_opens == 1 && w_open[W_KBD], "a node that is not a USB device's was opened");
	CHECK(outdev_fds(p) == 2 && p[0].fd == W_WATCH && p[1].fd == FD(W_KBD), "what the shelf's rest wakes for");

	memset(&st, 0, sizeof st);
	w_put(W_KBD, EV_KEY, KEY_POWER, 1);
	w_put(W_KBD, EV_KEY, 25, 1);                   /* P, desk mode's POWER */
	w_put(W_KBD, EV_KEY, 45, 1);                   /* X */
	outdev_poll(&st);
	CHECK(st.held[IN_ACCEPT] && st.edges == 1, "a keyboard's X is A, its POWER and P nothing");

	/* An Xbox pad plugged in: seen by the watch, twice, taken once */
	w_there[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	w_made[w_nmade++] = w_node(W_XBOX);
	outdev_poll(&st);
	CHECK(outdev_fds(p) == 3 && w_opens == 2, "a plug");
	w_put(W_XBOX, EV_KEY, KEY_POWER, 1);
	w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
	w_put(W_XBOX, EV_ABS, 0x10, -1);
	w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
	outdev_poll(&st);
	CHECK(st.held[IN_ACCEPT] && st.held[IN_LEFT] && st.edges == 2, "the pad beside the keyboard");
	w_put(W_KBD, EV_KEY, 45, 0);
	outdev_poll(&st);
	CHECK(st.held[IN_ACCEPT], "A let go on the keyboard, still held on the pad");

	/* Pulled out with buttons held */
	w_there[W_XBOX] = false;
	outdev_poll(&st);
	for (i = 0; i < IN_COUNT; i++) CHECK(!st.held[i], "button %d held by a pad that is gone", i);
	CHECK(!w_open[W_XBOX] && outdev_fds(p) == 2, "an unplug");

	/* Pulled out and put back between two polls, under the number it had */
	w_there[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	outdev_poll(&st);
	w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
	outdev_poll(&st);
	w_stale[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	CHECK(plat_usb_pad() == 1, "put back over a game");
	w_port.pads = false;
	CHECK(plat_usb_pad() == -1, "a port that takes none offers none");
	w_port.pads = true;
	outdev_poll(&st);
	CHECK(!st.held[IN_ACCEPT] && w_open[W_XBOX] && !w_stale[W_XBOX], "put back, and dead");
	w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
	outdev_poll(&st);
	CHECK(st.held[IN_ACCEPT], "a press on the one put back");
	w_there[W_XBOX] = false;
	outdev_poll(&st);

	/* A flush: nothing said, nothing held, and the let-go after it nothing */
	w_put(W_KBD, EV_KEY, 45, 1);
	i = st.edges;
	outdev_flush();
	w_put(W_KBD, EV_KEY, 45, 0);
	outdev_poll(&st);
	CHECK(st.edges == i && !st.held[IN_ACCEPT], "a press a flush threw away");

	/* The menu over a game (plat_input_flush_to): what the pad had up to
	 * the let-go of its MENU goes, and MENU again after it is the menu's,
	 * one a poll, so the next is for the screen that the first opens */
	w_there[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	outdev_poll(&st);
	for (i = 0; i < 4; i++) {
		w_us = 5000000 + (uint64_t)i * 30000;
		w_put(W_XBOX, EV_KEY, BTN_MODE, 1);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
		w_us += 20000;
		w_put(W_XBOX, EV_KEY, BTN_MODE, 0);
		w_put(W_XBOX, EV_SYN, SYN_REPORT, 0);
	}
	outdev_flush_to(5050000);          /* the second one's let-go */
	CHECK(padq_waits(), "what is kept needs no wait");
	memset(&st, 0, sizeof st);
	outdev_poll(&st);
	CHECK(st.pressed[IN_MENU] && st.edges == 2, "MENU made since is read, that one alone");
	memset(&st, 0, sizeof st);
	outdev_poll(&st);
	CHECK(st.pressed[IN_MENU] && st.edges == 2, "and the one after it by the next poll");
	memset(&st, 0, sizeof st);
	outdev_poll(&st);
	CHECK(!st.edges && !padq_waits(), "and no more");
	/* One kept and its pad pulled out: not the next one's */
	w_us = 6000000;
	w_put(W_XBOX, EV_KEY, BTN_SOUTH, 1);
	outdev_flush_to(5000000);
	CHECK(padq_waits(), "one is kept");
	w_there[W_XBOX] = false;
	outdev_poll(&st);
	CHECK(!padq_waits(), "a pad that is gone keeps nothing");
	for (i = 0; i < IN_COUNT; i++) CHECK(!st.held[i], "button %d held by a pad that is gone", i);
	w_qn[W_XBOX] = 0;

	/* Over a stopped port: held alone, one plugged in meanwhile too */
	CHECK(plat_usb_pad() == 1, "a keyboard is something plugged in");
	outdev_alone(1u << OUTPAD_PAD | 1u << OUTPAD_KEYS, false);
	w_there[W_XBOX] = true;
	w_made[w_nmade++] = w_node(W_XBOX);
	outdev_poll(&st);
	CHECK(w_grab[W_KBD] && w_grab[W_XBOX] && !w_grab[W_BT] && !w_grab[W_PAD], "held for the menu over a port");
'''),
}

STUB = '''
/* What outdev.c takes from the launcher: in_state's `held`, and sysfs's bus */
#include <sys/inotify.h>
typedef struct { bool held[IN_COUNT], pressed[IN_COUNT]; int edges; } in_state;
/* A press at the let-go, as MENU's is (src/inengine.h) */
static void plat_in_out(in_state *st, in_button b, bool down) { st->pressed[b] |= st->held[b] && !down; st->held[b] = down; st->edges++; }
static int inotify_init1(int f) { (void)f; return W_WATCH; }
static int inotify_add_watch(int fd, const char *p, uint32_t m) { (void)fd; (void)p; (void)m; return 1; }
static FILE *w_fopen(const char *path, const char *mode)
{
	static char text[16];
	int n;

	(void)mode;
	if (sscanf(path, "/sys/class/input/event%d/device/id/bustype", &n) != 1 || n >= W_COUNT || !w_there[w_at[n]]) return NULL;
	snprintf(text, sizeof text, "%04x\\n", w_devs[w_at[n]].bus);
	return fmemopen(text, strlen(text), "r");
}
#define fopen(p, m) w_fopen(p, m)
'''

failed = 0
with tempfile.TemporaryDirectory(prefix='ownkeys-') as tmp:
    (Path(tmp) / 'platform_stub.h').write_text(STUB)
    for k, (name, (code, body)) in enumerate(CASES.items()):
        c = Path(tmp) / f'case{k}.c'
        exe = Path(tmp) / f'case{k}'
        # evown.h first, its sys/ioctl.h read before world.h's own ioctl
        c.write_text('#include "world.h"\n#undef ioctl\n#include <sys/ioctl.h>\n'
                     '#define ioctl(...) w_ioctl(__VA_ARGS__)\n#include "device/evown.h"\n' + code +
                     ('' if '#define PLUGS' in code else
                      'static ssize_t w_plugs(void *to, size_t len) { (void)to; (void)len; return -1; }\n') +
                     f'\nstatic void run(void)\n{{\n{body}}}\n'
                     'int main(void)\n{\n\tw_set(1);\n\trun();\n\tw_set(0);\n\trun();\n\treturn fails != 0;\n}\n')
        cmd = shlex.split(os.environ.get('CC', 'cc')) + [
            '-std=gnu11', '-D_GNU_SOURCE', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
            '-Wno-unused-variable', '-Wno-unused-but-set-variable', '-Wno-misleading-indentation',
            '-I' + str(ROOT / 'tools/ownkeys'), '-I' + tmp, '-I' + str(ROOT / 'src'),
            '-I' + str(ROOT / 'diatom/include'), str(c)]
        if '#define PLUGS 1' in code:
            cmd += [str(ROOT / 'src/outpad.c'), str(ROOT / 'src/stickpad.c')]
        subprocess.run(cmd + ['-o', str(exe)], check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        if r.returncode:
            failed += 1
            print(f'  FAIL {name}\n{r.stdout}{r.stderr}', end='')
        else:
            print(f'  ok   {name}')
if failed:
    sys.exit(f'check-ownkeys: {failed} of {len(CASES)} take a plugged-in device for the handheld\'s own')
print(f'check-ownkeys: PASS, {len(CASES)} searches with a keyboard and two pads listed first, and last')
