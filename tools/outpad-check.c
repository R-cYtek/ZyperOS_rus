/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-outpad
 *
 * A pad or a keyboard plugged in, as the launcher's buttons (src/outpad.h):
 * every key of the table, A by its letter on an Xbox pad and on Nintendo's,
 * the left stick, the hat and the triggers, two devices holding one button,
 * an unplug, a flush, a queue that ran over; a keyboard's text while the
 * on-screen keyboard takes it; and through the engine
 * (src/inengine.h): POWER from outside is nothing, and a guide button is MENU
 * but not the handheld's own MENU key. No SDL. */
#include <stdio.h>
#include <string.h>

#include "../src/device/evcode.h"
#include "../src/device/profile.h"
#include "../src/inengine.h"
#include "../src/outpad.h"

static int fails, checks;
#define CK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("  FAIL "); printf(__VA_ARGS__); printf(" (line %d)\n", __LINE__); } } while (0)

typedef struct { bool down[IN_COUNT]; int downs[IN_COUNT], ups[IN_COUNT]; } seen;
static void say(void *ctx, in_button b, bool down)
{
	seen *s = ctx;

	s->down[b] = down;
	if (down) s->downs[b]++;
	else s->ups[b]++;
}

#define LONGS (0x300 / (8 * (int)sizeof(long)))
typedef struct { unsigned long k[LONGS]; } keys;
static void key(keys *k, int code) { k->k[code / (8 * (int)sizeof(long))] |= 1ul << (code % (8 * (int)sizeof(long))); }

static keys pad_keys(bool tl2)
{
	static const int c[] = { EVC_BTN_SOUTH, EVC_BTN_EAST, EVC_BTN_NORTH, EVC_BTN_WEST, EVC_BTN_TL, EVC_BTN_TR,
	                         EVC_BTN_SELECT, EVC_BTN_START, EVC_BTN_MODE, EVC_BTN_THUMBL, EVC_BTN_THUMBR };
	keys k = { { 0 } };
	unsigned i;

	for (i = 0; i < sizeof c / sizeof *c; i++) key(&k, c[i]);
	if (tl2) key(&k, EVC_BTN_TL2);
	return k;
}

static void tap(outpads *o, int i, int code, seen *s, in_button want, const char *what)
{
	memset(s, 0, sizeof *s);
	outpad_event(o, i, EVC_EV_KEY, code, 1, say, s);
	outpad_event(o, i, EVC_EV_KEY, code, 2, say, s);       /* a keyboard's repeat */
	CK(s->down[want] && s->downs[want] == 1, "%s is not button %d", what, want);
	outpad_event(o, i, EVC_EV_KEY, code, 0, say, s);
	CK(!s->down[want] && s->ups[want] == 1, "%s let go", what);
}

static void axis(outpads *o, int i, int code, int v, seen *s)
{
	outpad_event(o, i, EVC_EV_ABS, code, v, say, s);
	outpad_event(o, i, EVC_EV_SYN, EVC_SYN_REPORT, 0, say, s);
}

static int xbox(outpads *o)
{
	keys k = pad_keys(false);
	const int i = outpad_add(o, k.k, LONGS, 0x045e);

	outpad_axis(o, i, EVC_ABS_X, 0, -32768, 32767, 128);
	outpad_axis(o, i, EVC_ABS_Y, 0, -32768, 32767, 128);
	outpad_axis(o, i, EVC_ABS_Z, 0, 0, 1023, 0);
	outpad_axis(o, i, EVC_ABS_RZ, 0, 0, 1023, 0);
	outpad_axis(o, i, EVC_ABS_HAT0X, 0, -1, 1, 0);
	outpad_axis(o, i, EVC_ABS_HAT0Y, 0, -1, 1, 0);
	return i;
}

static bool none(const seen *s)
{
	int b;

	for (b = 0; b < IN_COUNT; b++) if (s->down[b]) return false;
	return true;
}

static void pads(void)
{
	outpads o;
	seen s;
	keys k = pad_keys(true), j = { { 0 } };
	int i, n;

	memset(&o, 0, sizeof o);
	i = xbox(&o);
	CK(i == 0, "a pad has a place");
	tap(&o, i, EVC_BTN_SOUTH, &s, IN_ACCEPT, "an Xbox pad's A");
	tap(&o, i, EVC_BTN_EAST, &s, IN_BACK, "an Xbox pad's B");
	tap(&o, i, EVC_BTN_NORTH, &s, IN_X, "BTN_NORTH");
	tap(&o, i, EVC_BTN_WEST, &s, IN_Y, "BTN_WEST");
	tap(&o, i, EVC_BTN_TL, &s, IN_L1, "L1");
	tap(&o, i, EVC_BTN_TR, &s, IN_R1, "R1");
	tap(&o, i, EVC_BTN_SELECT, &s, IN_SELECT, "SELECT");
	tap(&o, i, EVC_BTN_START, &s, IN_START, "START");
	tap(&o, i, EVC_BTN_MODE, &s, IN_MENU, "the guide button");
	tap(&o, i, EVC_BTN_THUMBL, &s, IN_L3, "L3");
	tap(&o, i, EVC_BTN_THUMBR, &s, IN_R3, "R3");
	tap(&o, i, EVC_BTN_DPAD_UP, &s, IN_UP, "a d-pad of keys");
	memset(&s, 0, sizeof s);
	outpad_event(&o, i, EVC_EV_KEY, EVC_KEY_POWER, 1, say, &s);
	CK(none(&s), "a pad's POWER is nothing");

	memset(&s, 0, sizeof s);
	axis(&o, i, EVC_ABS_HAT0X, -1, &s);
	CK(s.down[IN_LEFT], "the hat's left");
	axis(&o, i, EVC_ABS_X, -32768, &s);
	CK(s.downs[IN_LEFT] == 1, "the stick beside the hat is one press");
	axis(&o, i, EVC_ABS_HAT0X, 0, &s);
	CK(s.down[IN_LEFT], "held by the stick yet");
	axis(&o, i, EVC_ABS_X, 0, &s);
	CK(none(&s), "both let go");
	axis(&o, i, EVC_ABS_Y, 32767, &s);
	CK(s.down[IN_DOWN] && !s.down[IN_RS_DOWN], "the stick down");
	axis(&o, i, EVC_ABS_Y, 0, &s);
	axis(&o, i, EVC_ABS_Z, 300, &s);
	CK(none(&s), "a trigger a third of the way");
	axis(&o, i, EVC_ABS_Z, 900, &s);
	axis(&o, i, EVC_ABS_RZ, 900, &s);
	CK(s.down[IN_L2] && s.down[IN_R2], "the triggers are L2 and R2");
	axis(&o, i, EVC_ABS_Z, 0, &s);
	axis(&o, i, EVC_ABS_RZ, 0, &s);
	CK(none(&s), "the triggers let go");

	/* A queue that ran over: all let go, and the rest of that report is not
	 * read */
	outpad_event(&o, i, EVC_EV_KEY, EVC_BTN_SOUTH, 1, say, &s);
	axis(&o, i, EVC_ABS_HAT0Y, 1, &s);
	outpad_event(&o, i, EVC_EV_SYN, EVC_SYN_DROPPED, 0, say, &s);
	CK(none(&s), "let go as the queue ran over");
	outpad_event(&o, i, EVC_EV_KEY, EVC_BTN_EAST, 1, say, &s);
	outpad_event(&o, i, EVC_EV_SYN, EVC_SYN_REPORT, 0, say, &s);
	CK(none(&s), "the rest of a lost report");
	outpad_event(&o, i, EVC_EV_SYN, EVC_SYN_REPORT, 0, say, &s);
	CK(none(&s), "the hat whose way back was lost");
	tap(&o, i, EVC_BTN_EAST, &s, IN_BACK, "B after it");

	/* Nintendo's: A is on the right, and the triggers are keys */
	n = outpad_add(&o, k.k, LONGS, 0x057e);
	CK(n == 1, "a second pad has a place");
	tap(&o, n, EVC_BTN_EAST, &s, IN_ACCEPT, "Nintendo's A");
	tap(&o, n, EVC_BTN_SOUTH, &s, IN_BACK, "Nintendo's B");
	tap(&o, n, EVC_BTN_TL2, &s, IN_L2, "a trigger that is a key");
	/* A right stick on Z and RZ, on a pad whose triggers are keys */
	outpad_axis(&o, n, EVC_ABS_Z, 255, 0, 255, 0);
	memset(&s, 0, sizeof s);
	outpad_event(&o, n, EVC_EV_SYN, EVC_SYN_REPORT, 0, say, &s);
	CK(none(&s), "a right stick on Z is not L2");

	/* One button on two pads: one press, up when both let go */
	memset(&s, 0, sizeof s);
	outpad_event(&o, i, EVC_EV_KEY, EVC_BTN_SOUTH, 1, say, &s);
	outpad_event(&o, n, EVC_EV_KEY, EVC_BTN_EAST, 1, say, &s);
	CK(s.downs[IN_ACCEPT] == 1, "A on two pads is one press");
	outpad_gone(&o, i, say, &s);
	CK(s.down[IN_ACCEPT], "held by the other, one unplugged");
	outpad_gone(&o, n, say, &s);
	CK(none(&s) && s.ups[IN_ACCEPT] == 1, "let go as the last is unplugged");

	/* Two keys of a keyboard that are one button */
	{
		keys kb = { { 0 } };

		key(&kb, EVC_KEY_ENTER);
		key(&kb, EVC_KEY_KPENTER);
		i = outpad_add(&o, kb.k, LONGS, 1);
		memset(&s, 0, sizeof s);
		outpad_event(&o, i, EVC_EV_KEY, EVC_KEY_ENTER, 1, say, &s);
		outpad_event(&o, i, EVC_EV_KEY, EVC_KEY_KPENTER, 1, say, &s);
		outpad_event(&o, i, EVC_EV_KEY, EVC_KEY_ENTER, 0, say, &s);
		CK(s.down[IN_START], "START held by the keypad's Enter yet");
		outpad_event(&o, i, EVC_EV_KEY, EVC_KEY_KPENTER, 0, say, &s);
		CK(none(&s) && s.downs[IN_START] == 1, "both Enters let go");
		outpad_gone(&o, i, say, &s);
	}

	/* A joystick with numbers for buttons is not taken */
	key(&j, 0x120);
	CK(outpad_add(&o, j.k, LONGS, 1) == -1, "a joystick with no A");
	for (i = 0; i < OUTPAD_MAX; i++) CK(outpad_add(&o, k.k, LONGS, 1) == i, "place %d", i);
	CK(outpad_add(&o, k.k, LONGS, 1) == -1, "one more than there are places");
}

/* A keyboard's text for the on-screen keyboard (outpad_text) */
static void press(outpads *o, int i, int code, seen *s)
{
	outpad_event(o, i, EVC_EV_KEY, code, 1, say, s);
	outpad_event(o, i, EVC_EV_KEY, code, 0, say, s);
}

static void typing(void)
{
	static const struct { int code; char plain, shift; } K[] = {
		{ 2, '1', '!' }, { 11, '0', ')' }, { 12, '-', '_' }, { 13, '=', '+' }, { 16, 'q', 'Q' }, { 25, 'p', 'P' },
		{ 26, '[', '{' }, { 27, ']', '}' }, { 30, 'a', 'A' }, { 38, 'l', 'L' }, { 39, ';', ':' }, { 40, '\'', '"' },
		{ 41, '`', '~' }, { 43, '\\', '|' }, { 44, 'z', 'Z' }, { 50, 'm', 'M' }, { 51, ',', '<' }, { 52, '.', '>' },
		{ 53, '/', '?' }, { 55, '*', '*' }, { 57, ' ', ' ' }, { 71, '7', '7' }, { 74, '-', '-' }, { 78, '+', '+' },
		{ 82, '0', '0' }, { 83, '.', '.' }, { 98, '/', '/' },
	};
	static const int NOTHING[] = { 0, 1, 14, 15, 28, 29, 42, 54, 56, 58, 59, 70, 84, 96, 97, 103, 105, 114, 116, 700, -1 };
	outpads o;
	keys k = { { 0 } };
	seen s;
	char t[80];
	unsigned i;
	int kb;

	for (i = 0; i < sizeof K / sizeof K[0]; i++)
		CK(outpad_char(K[i].code, false, false) == K[i].plain && outpad_char(K[i].code, true, false) == K[i].shift,
		   "key %d types %c and %c", K[i].code, K[i].plain, K[i].shift);
	for (i = 0; i < sizeof NOTHING / sizeof NOTHING[0]; i++)
		CK(!outpad_char(NOTHING[i], false, false) && !outpad_char(NOTHING[i], true, false), "key %d types nothing", NOTHING[i]);
	CK(outpad_char(30, false, true) == 'A' && outpad_char(30, true, true) == 'a' && outpad_char(2, false, true) == '1',
	   "Caps Lock is for letters alone");

	memset(&o, 0, sizeof o);
	memset(&s, 0, sizeof s);
	key(&k, EVC_KEY_X);
	kb = outpad_add(&o, k.k, LONGS, 1);
	press(&o, kb, EVC_KEY_A, &s);
	CK(s.downs[IN_Y] == 1 && !outpad_text_take(&o, t, sizeof t), "no text while nothing takes it");

	/* X is A, opens the keyboard, and comes up while it is open */
	outpad_event(&o, kb, EVC_EV_KEY, EVC_KEY_X, 1, say, &s);
	outpad_text(&o, true);
	outpad_event(&o, kb, EVC_EV_KEY, EVC_KEY_X, 0, say, &s);
	CK(none(&s), "the key that opened the keyboard is let go");
	memset(&s, 0, sizeof s);
	outpad_event(&o, kb, EVC_EV_KEY, EVC_KEY_LEFTSHIFT, 1, say, &s);
	press(&o, kb, EVC_KEY_Z, &s);
	outpad_event(&o, kb, EVC_EV_KEY, EVC_KEY_LEFTSHIFT, 0, say, &s);
	press(&o, kb, EVC_KEY_X, &s);
	press(&o, kb, EVC_KEY_SPACE, &s);
	outpad_event(&o, kb, EVC_EV_KEY, 2, 1, say, &s);
	outpad_event(&o, kb, EVC_EV_KEY, 2, 2, say, &s);
	outpad_event(&o, kb, EVC_EV_KEY, 2, 0, say, &s);
	CK(outpad_text_take(&o, t, sizeof t) == 5 && !strcmp(t, "Zx 11"), "typed \"%s\"", t);
	for (i = 0; i < IN_COUNT; i++) CK(!s.downs[i], "typing pressed button %u", i);
	press(&o, kb, EVC_KEY_ENTER, &s);
	press(&o, kb, EVC_KEY_BACKSPACE, &s);
	press(&o, kb, EVC_KEY_ESC, &s);
	press(&o, kb, EVC_KEY_LEFT, &s);
	press(&o, kb, EVC_KEY_RIGHT, &s);
	press(&o, kb, EVC_KEY_VOLUMEUP, &s);
	CK(s.downs[IN_START] == 1 && s.downs[IN_BACK] == 1 && s.downs[IN_MENU] == 1 && s.downs[IN_L1] == 1 &&
	   s.downs[IN_R1] == 1 && s.downs[IN_VOLUP] == 1 && !s.downs[IN_SELECT] && !s.downs[IN_LEFT] && none(&s),
	   "the keys that are buttons while it types");
	/* Backspace held as the keyboard closes: B is let go, SELECT never pressed */
	outpad_event(&o, kb, EVC_EV_KEY, EVC_KEY_BACKSPACE, 1, say, &s);
	press(&o, kb, 2, &s);
	outpad_text(&o, false);
	outpad_event(&o, kb, EVC_EV_KEY, EVC_KEY_BACKSPACE, 0, say, &s);
	CK(none(&s) && !s.downs[IN_SELECT], "held as it closes");
	CK(!outpad_text_take(&o, t, sizeof t), "nothing typed is left behind");
	for (i = 0; i < sizeof o.typed; i++) CK(!o.typed[i], "a byte of the text is left");

	/* A Shift held at the pull */
	outpad_text(&o, true);
	outpad_event(&o, kb, EVC_EV_KEY, EVC_KEY_RIGHTSHIFT, 1, say, &s);
	outpad_gone(&o, kb, say, &s);
	kb = outpad_add(&o, k.k, LONGS, 1);
	press(&o, kb, EVC_KEY_A, &s);
	CK(outpad_text_take(&o, t, sizeof t) == 1 && t[0] == 'a', "no Shift of a keyboard that was pulled out");
	press(&o, kb, EVC_KEY_A, &s);
	outpad_forget(&o);
	CK(!outpad_text_take(&o, t, sizeof t), "a flush throws the text away");
}

/* The right stick and the triggers told apart by where they rest, and the
 * sticks as a game takes them */
static void sticks(void)
{
	outpads o;
	seen s;
	int16_t ax[4];
	keys k = pad_keys(false), raw = { { 0 } };
	int i, c;

	/* Xbox: RX and RY the stick */
	memset(&o, 0, sizeof o);
	memset(&s, 0, sizeof s);
	o.sticks = true;
	CK(!outpad_sticks(&o, ax), "no pad, no sticks");
	i = xbox(&o);
	outpad_axis(&o, i, EVC_ABS_RX, 0, -32768, 32767, 128);
	outpad_axis(&o, i, EVC_ABS_RY, 0, -32768, 32767, 128);
	axis(&o, i, EVC_ABS_X, 2000, &s);
	CK(outpad_sticks(&o, ax) && !ax[0] && !ax[1] && !ax[2] && !ax[3], "a stick a little off its middle");
	axis(&o, i, EVC_ABS_X, -32768, &s);
	axis(&o, i, EVC_ABS_RY, 32767, &s);
	outpad_sticks(&o, ax);
	CK(ax[0] == -0x7fff && !ax[1] && !ax[2] && ax[3] == 0x7fff, "both sticks to their ends: %d %d", ax[0], ax[3]);
	CK(none(&s), "and no button of the d-pad");
	axis(&o, i, EVC_ABS_Z, 1023, &s);
	CK(s.down[IN_L2], "Z is L2");

	/* Eight buttons, no trigger, the right stick on Z and RZ: an axis reads
	 * 0 until the first report, which is not a push */
	memset(&o, 0, sizeof o);
	memset(&s, 0, sizeof s);
	o.sticks = true;
	i = outpad_add(&o, k.k, LONGS, 0x0079);
	outpad_axis(&o, i, EVC_ABS_X, 0, 0, 255, 15);
	outpad_axis(&o, i, EVC_ABS_Y, 0, 0, 255, 15);
	outpad_axis(&o, i, EVC_ABS_Z, 0, 0, 255, 15);
	outpad_axis(&o, i, EVC_ABS_RZ, 0, 0, 255, 15);
	outpad_sticks(&o, ax);
	CK(!ax[0] && !ax[1] && !ax[2] && !ax[3], "nothing pushed before the first report");
	outpad_event(&o, i, EVC_EV_ABS, EVC_ABS_X, 128, say, &s);
	outpad_event(&o, i, EVC_EV_ABS, EVC_ABS_Y, 127, say, &s);
	outpad_event(&o, i, EVC_EV_ABS, EVC_ABS_Z, 128, say, &s);
	axis(&o, i, EVC_ABS_RZ, 128, &s);
	outpad_sticks(&o, ax);
	CK(none(&s) && !ax[0] && !ax[1] && !ax[2] && !ax[3], "a right stick at rest is not L2 and R2");
	axis(&o, i, EVC_ABS_Z, 255, &s);
	outpad_sticks(&o, ax);
	CK(none(&s) && ax[2] == 0x7fff, "Z is the right stick");

	/* A DualSense by its report's order: the cross is A, its triggers' axes
	 * are RX and RY and rest at 0, its right stick Z and RZ */
	for (c = 0; c < 14; c++) key(&raw, EVC_BTN_SOUTH + c);
	memset(&o, 0, sizeof o);
	memset(&s, 0, sizeof s);
	o.sticks = true;
	i = outpad_add(&o, raw.k, LONGS, 0x054c);
	for (c = 0; c < 6; c++) {
		static const int all[] = { EVC_ABS_X, EVC_ABS_Y, EVC_ABS_Z, EVC_ABS_RZ, EVC_ABS_RX, EVC_ABS_RY };

		outpad_axis(&o, i, all[c], c < 4 ? 128 : 0, 0, 255, 0);
	}
	axis(&o, i, EVC_ABS_RZ, 255, &s);
	outpad_sticks(&o, ax);
	CK(!ax[2] && ax[3] == 0x7fff, "its right stick: %d %d", ax[2], ax[3]);
	{
		static const in_button want[] = { IN_Y, IN_ACCEPT, IN_BACK, IN_X, IN_L1, IN_R1, IN_L2, IN_R2,
		                                  IN_SELECT, IN_START, IN_L3, IN_R3, IN_MENU };

		for (c = 0; c < 13; c++) tap(&o, i, EVC_BTN_SOUTH + c, &s, want[c], "a button by its number");
	}
	memset(&s, 0, sizeof s);
	outpad_event(&o, i, EVC_EV_KEY, EVC_BTN_SOUTH + 13, 1, say, &s);
	CK(none(&s), "the touchpad's click");

	/* A thumb on the pad as it is plugged in: the right stick up and left, and
	 * L2 held, at the first report. Told by the driver (Sony's), by the
	 * range (Xbox), and with neither the pair on RX and RY */
	for (c = 0; c < 4; c++) {
		static const int all[] = { EVC_ABS_X, EVC_ABS_Y, EVC_ABS_Z, EVC_ABS_RZ, EVC_ABS_RX, EVC_ABS_RY };
		const bool x = c == 1, r = c == 3;
		const int stick = r ? EVC_ABS_Z : EVC_ABS_RX;
		int a;

		memset(&o, 0, sizeof o);
		memset(&s, 0, sizeof s);
		o.sticks = true;
		i = outpad_add(&o, r ? raw.k : k.k, LONGS, c == 0 || r ? 0x054c : 1);
		for (a = 0; a < 6; a++) {
			const bool t = r ? a >= 4 : a == 2 || a == 3;

			outpad_axis(&o, i, all[a], 0, x && !t ? -32768 : 0, x ? 32767 : 255, 0);
			outpad_event(&o, i, EVC_EV_ABS, all[a], t || x ? 0 : 128, say, &s);
		}
		outpad_event(&o, i, EVC_EV_ABS, stick, x ? -32768 : 0, say, &s);
		outpad_event(&o, i, EVC_EV_ABS, r ? EVC_ABS_RZ : EVC_ABS_RY, x ? -32768 : 0, say, &s);
		if (c == 0) outpad_event(&o, i, EVC_EV_ABS, EVC_ABS_Z, 255, say, &s);
		outpad_event(&o, i, EVC_EV_SYN, 0, 0, say, &s);
		outpad_sticks(&o, ax);
		CK(ax[2] == -0x7fff && ax[3] == -0x7fff, "a push as it is plugged in, %d: %d %d", c, ax[2], ax[3]);
		CK(s.down[IN_L2] == (c == 0) && !s.down[IN_R2], "and the triggers, %d", c);
	}

	/* A flush with the hat, a trigger and a key held: none of them again
	 * before it is let go, whatever else the pad reports */
	memset(&o, 0, sizeof o);
	memset(&s, 0, sizeof s);
	i = xbox(&o);
	axis(&o, i, EVC_ABS_HAT0X, 1, &s);
	axis(&o, i, EVC_ABS_Z, 1023, &s);
	outpad_forget(&o);
	memset(&s, 0, sizeof s);
	axis(&o, i, EVC_ABS_Y, 300, &s);
	CK(none(&s), "held over a flush");
	outpad_forget(&o);
	axis(&o, i, EVC_ABS_Y, 0, &s);
	CK(none(&s), "and over two");
	axis(&o, i, EVC_ABS_HAT0Y, -1, &s);
	CK(s.down[IN_UP] && !s.down[IN_RIGHT] && !s.down[IN_L2], "a press beside them");
	axis(&o, i, EVC_ABS_HAT0Y, 0, &s);
	axis(&o, i, EVC_ABS_HAT0X, 0, &s);
	axis(&o, i, EVC_ABS_Z, 0, &s);
	axis(&o, i, EVC_ABS_HAT0X, 1, &s);
	axis(&o, i, EVC_ABS_Z, 1023, &s);
	CK(s.downs[IN_RIGHT] == 1 && s.downs[IN_L2] == 1, "let go and pressed again");

	/* A range of all 32 bits */
	memset(&o, 0, sizeof o);
	memset(&s, 0, sizeof s);
	i = outpad_add(&o, k.k, LONGS, 1);
	outpad_axis(&o, i, EVC_ABS_X, 0, -2147483647 - 1, 2147483647, 0);
	outpad_axis(&o, i, EVC_ABS_Y, 0, -2147483647 - 1, 2147483647, 0);
	axis(&o, i, EVC_ABS_X, 1000, &s);
	CK(none(&s), "a hair off the middle of a wide range");
	axis(&o, i, EVC_ABS_X, 2147483647, &s);
	CK(s.down[IN_RIGHT], "and its end");
}

static void s_hold(void *c, in_button b, bool d) { ((seen *)c)->down[b] = d; }
static void s_press(void *c, in_button b) { ((seen *)c)->downs[b]++; }
static void s_unpress(void *c, in_button b) { ((seen *)c)->downs[b]--; }
static void s_hand(void *c, in_button b, bool d) { (void)c; (void)b; (void)d; }
static int owned;
static void own(void) { owned++; }

/* Through the engine, as the launcher hears it */
static void engine(void)
{
	static inengine e;
	seen s;
	const ie_sink k = { .ctx = &s, .set = say, .hold = s_hold, .press = s_press, .unpress = s_unpress, .hand = s_hand };
	int i;

	memset(&s, 0, sizeof s);
	ie_init(&e, &ZYPEROS_PROFILE);
	e.own = own;
	ie_outside(&e, &k, IN_POWER, true);
	CK(!s.down[IN_POWER] && !s.downs[IN_POWER], "POWER from outside turns nothing off");
	ie_outside(&e, &k, IN_POWER, false);
	ie_outside(&e, &k, IN_MENU, true);
	ie_outside(&e, &k, IN_MENU, false);
	CK(!owned, "a guide button is not the handheld's own MENU key");
	CK(s.downs[IN_MENU] == 1, "a guide button is MENU");
	for (i = 0; i < IN_COUNT; i++) CK(!s.down[i], "button %d held", i);
	ie_outside(&e, &k, IN_ACCEPT, true);
	CK(s.down[IN_ACCEPT] && s.downs[IN_ACCEPT] == 1, "A from outside");
	ie_button(&e, &k, IN_ACCEPT, true);
	ie_outside(&e, &k, IN_ACCEPT, false);
	CK(s.down[IN_ACCEPT] && s.downs[IN_ACCEPT] == 1, "held by the handheld's own yet");
	ie_button(&e, &k, IN_ACCEPT, false);
	CK(!s.down[IN_ACCEPT], "and up when both let go");
}

/* The handhelds whose port takes a pad (their profiles' usb_port): the
 * guide's list, "A USB pad or keyboard". One that is new says no until its
 * port and its kernel do it */
static void handhelds(void)
{
	static const char *const YES[] = {
		"pixel2", "r36s", "r36splus", "r36h", "rgb20s", "r46h", "g350", "brick", "brickpro",
		"r36hpromax", "r36ultrax", "r36ultra", "r36pro", "rx6h", "k36", "r36xx",
	};
	static const char *const NO[] = { "smartpro", "smartpros", "rg35xxsp" };
#define PROFILE_ID(id) #id,
	static const char *const ALL[] = { ZY_HANDHELDS(PROFILE_ID) };
#undef PROFILE_ID
	size_t i, j;

	for (i = 0; i < sizeof ALL / sizeof *ALL; i++) {
		int matches = 0;

		for (j = 0; j < sizeof YES / sizeof *YES; j++) matches += !strcmp(ALL[i], YES[j]);
		for (j = 0; j < sizeof NO / sizeof *NO; j++) matches += !strcmp(ALL[i], NO[j]);
		CK(matches == 1, "%s: expected exactly one USB pad policy in YES or NO", ALL[i]);
	}
	for (i = 0; i < sizeof YES / sizeof *YES; i++)
		CK(plat_profile_select(YES[i]) && plat_profile()->usb_port.pads, "%s: a pad on its port", YES[i]);
	for (i = 0; i < sizeof NO / sizeof *NO; i++)
		CK(plat_profile_select(NO[i]) && !plat_profile()->usb_port.pads, "%s: no pad on its port", NO[i]);
}

int main(void)
{
	pads();
	typing();
	sticks();
	handhelds();
	engine();
	printf("check-outpad: %s, %d checks\n", fails ? "FAIL" : "PASS", checks);
	return fails != 0;
}
