/* SPDX-License-Identifier: GPL-3.0-only */
/* See screenshare.h. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "screenshare.h"
#include "shareevents.h"
#include "sharetie.h"

#define LOOK_MS     250     /* how often the state's file is read */
#define NET_MS      1000    /* and the address */
#define READY_MS    1500    /* zystream's time to say it is up, a port */
#define GRACE_MS    1000    /* its time to end after SIGTERM */
#define STEP_MS     50
#define TAKE_MS     3000    /* for the sender to listen for who comes after a port */

static const screenshare_ops *g_ops;
static int g_tie = -1;      /* the pipe's end this launcher holds for the share that is on (screenshare.h) */
static screenshare_places g_at;
static struct {
	bool     on;
	long     pid;
	int      port, viewers, change;
	share_events events;
	bool     half, asked_half, pin_off, show_sensitive;
	char     addr[48], key[SCREENSHARE_KEY_LEN + 1], pin[SCREENSHARE_PIN_LEN + 1];
	char     code[96], typed[64];
	unsigned looked, net_looked;
	bool     any_look;
	bool     handed;     /* out of this launcher's hands: not looked at again */
	bool     beside;     /* another program holds it */
	bool     taken;      /* taken back after a port */
	bool     waits;      /* one is there to take back, since `since` */
	unsigned since;
} G;

void screenshare_use(const screenshare_ops *ops, const screenshare_places *places)
{
	g_ops = ops;
	g_at = *places;
	memset(&G, 0, sizeof G);
	g_tie = -1;
}

/* The value after `name` and a space on a line of its own in `text`; false for none */
static bool line_of(const char *text, const char *name, char *out, unsigned n)
{
	const size_t nl = strlen(name);

	for (const char *l = text; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
		size_t len;

		if (strncmp(l, name, nl) || l[nl] != ' ') continue;
		len = strcspn(l + nl + 1, "\r\n");
		if (len >= n) return false;
		memcpy(out, l + nl + 1, len);
		out[len] = '\0';
		return true;
	}
	return false;
}

static void addresses(void)
{
	snprintf(G.code, sizeof G.code, "http://%s:%d/#%s", G.addr, G.port, G.key);
	snprintf(G.typed, sizeof G.typed, "%s:%d", G.addr, G.port);
}

/* Letters and digits with no bias: a byte past the last whole round of 62 is not used */
static bool make_key(char *out)
{
	static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
	int n = 0;

	for (int round = 0; round < 64 && n < SCREENSHARE_KEY_LEN; round++) {
		unsigned char r[SCREENSHARE_KEY_LEN * 2];

		if (!g_ops->random(r, sizeof r)) return false;
		for (unsigned i = 0; i < sizeof r && n < SCREENSHARE_KEY_LEN; i++)
			if (r[i] < 248) out[n++] = set[r[i] % 62];
	}
	out[n] = '\0';
	return n == SCREENSHARE_KEY_LEN;
}

static bool make_pin(char *out)
{
	int n = 0;

	for (int round = 0; round < 64 && n < SCREENSHARE_PIN_LEN; round++) {
		unsigned char r[SCREENSHARE_PIN_LEN * 2];

		if (!g_ops->random(r, sizeof r)) return false;
		for (unsigned i = 0; i < sizeof r && n < SCREENSHARE_PIN_LEN; i++)
			if (r[i] < 250) out[n++] = (char)('0' + r[i] % 10);
	}
	out[n] = '\0';
	return n == SCREENSHARE_PIN_LEN;
}

static bool door_write(void)
{
	char text[64];

	snprintf(text, sizeof text, "key %s\npin %s\n", G.key, G.pin);
	return g_ops->write(SCREENSHARE_DOOR, text);
}

/* The share is over for this launcher: its end of the pipe goes too, so a
 * later share gets a pipe of its own */
static void forget(void)
{
	const bool beside = G.beside;

	if (g_tie >= 0) g_ops->close(g_tie);
	g_tie = -1;
	g_ops->remove(SCREENSHARE_DOOR);
	g_ops->remove(SCREENSHARE_STATE);
	memset(&G, 0, sizeof G);
	G.beside = beside;
}

/* zystream's state as its file has it now; false for no file, or one that is not a state */
static int g_state_change;
static char g_events[17];
static bool g_state_show;
static char g_state_addr[48];

static bool g_state_pin_off;        /* the last state read said "pin off" */
static bool g_state_no_picture;     /* and "end no-picture": zystream ends, or has */

static bool state_read(long *pid, int *port, int *viewers, bool *pin_closed, bool *half)
{
	char text[256], v[32];

	if (!g_ops->read(SCREENSHARE_STATE, text, sizeof text)) return false;
	if (!line_of(text, "pid", v, sizeof v) || (*pid = atol(v)) <= 1) return false;
	if (!line_of(text, "port", v, sizeof v) || (*port = atoi(v)) < 1) return false;
	*viewers = line_of(text, "viewers", v, sizeof v) ? atoi(v) : 0;
	g_state_change = line_of(text, "change", v, sizeof v) ? atoi(v) : 0;
	if (!line_of(text, "events", g_events, sizeof g_events)) g_events[0] = 0;
	if (*viewers < 0 || *viewers > 4) return false;
	g_state_show = line_of(text, "show", v, sizeof v) && !strcmp(v, "1");
	if (!line_of(text, "addr", g_state_addr, sizeof g_state_addr)) g_state_addr[0] = 0;
	*pin_closed = line_of(text, "pin", v, sizeof v) && !strcmp(v, "closed");
	g_state_pin_off = line_of(text, "pin", v, sizeof v) && !strcmp(v, "off");
	*half = line_of(text, "size", v, sizeof v) && !strcmp(v, "half");
	g_state_no_picture = line_of(text, "end", v, sizeof v) && !strcmp(v, "no-picture");
	return true;
}

/* A zystream ended for sure: asked, given its time, then made to. A share
 * that this file calls off must not go on showing the screen. */
static void end_process(long pid)
{
	if (pid <= 1 || !g_ops->alive(pid)) return;
	g_ops->signal(pid, SIGTERM);
	for (unsigned waited = 0; waited < GRACE_MS && g_ops->alive(pid); waited += STEP_MS) g_ops->sleep(STEP_MS);
	if (g_ops->alive(pid)) g_ops->signal(pid, SIGKILL);
}

/* The same with no wait, for the launcher's every pass, which runs before a
 * frame is drawn, and for a stop that may not wait: the program is told to end now, and one that still
 * lives a grace later is ended for good at a later look (dying_look). */
static struct { long pid; unsigned at; bool set; } g_dying[2];
static unsigned g_now;

static void end_soon(long pid)
{
	if (pid <= 1 || !g_ops->alive(pid)) return;
	for (int i = 0; i < 2; i++)
		if (g_dying[i].set && g_dying[i].pid == pid) return;     /* told already: its grace runs */
	g_ops->signal(pid, SIGTERM);
	for (int i = 0; i < 2; i++) {
		if (g_dying[i].set) continue;
		g_dying[i].pid = pid;
		g_dying[i].at = g_now;
		g_dying[i].set = true;
		return;
	}
}

static void dying_look(unsigned now_ms)
{
	g_now = now_ms;
	for (int i = 0; i < 2; i++) {
		if (!g_dying[i].set) continue;
		if (!g_ops->alive(g_dying[i].pid)) g_dying[i].set = false;
		else if (now_ms - g_dying[i].at >= GRACE_MS) {
			g_ops->signal(g_dying[i].pid, SIGKILL);
			g_dying[i].set = false;
		}
	}
}

/* Before this launcher leaves (a stop, a port that starts, the power going
 * off): a program that was told to end and still lives is waited for to the
 * end of its grace, and then ended for good. Nobody else would: with its
 * files gone, the next launcher does not know that it ever ran. */
static void dying_finish(void)
{
	for (int i = 0; i < 2; i++) {
		if (!g_dying[i].set) continue;
		for (unsigned waited = 0; waited < GRACE_MS && g_ops->alive(g_dying[i].pid); waited += STEP_MS) g_ops->sleep(STEP_MS);
		if (g_ops->alive(g_dying[i].pid)) g_ops->signal(g_dying[i].pid, SIGKILL);
		g_dying[i].set = false;
	}
}

/* What the files say of a share that this launcher did not start: its door and
 * its address too. False for one that is not whole. */
static bool known(long pid, int port, int viewers, bool half)
{
	char text[256], key[sizeof G.key], pin[sizeof G.pin];

	if (!g_ops->read(SCREENSHARE_DOOR, text, sizeof text)) return false;
	if (!line_of(text, "key", key, sizeof key) || strlen(key) != SCREENSHARE_KEY_LEN ||
	    !line_of(text, "pin", pin, sizeof pin) || strlen(pin) != SCREENSHARE_PIN_LEN) return false;
	/* Keep the address, count and display choice from the same PID snapshot. */
	if (!g_state_addr[0]) return false;
	memcpy(G.key, key, sizeof key);
	memcpy(G.pin, pin, sizeof pin);
	snprintf(G.addr, sizeof G.addr, "%s", g_state_addr);
	G.pid = pid;
	G.port = port;
	G.viewers = viewers;
	G.change = g_state_change;
	G.show_sensitive = g_state_show;
	G.half = G.asked_half = half;
	G.pin_off = g_state_pin_off;
	G.on = true;
	addresses();
	return true;
}

bool screenshare_hand(void)
{
	if (!G.on || g_tie < 0 || !g_ops->say(g_tie, TIE_HAND)) return false;
	g_ops->close(g_tie);
	g_tie = -1;
	memset(&G, 0, sizeof G);
	G.handed = true;
	return true;
}

void screenshare_beside(void) { G.beside = true; }

static void viewer_news(int had, int old)
{
	share_events_add(&G.events, had, G.viewers, old, G.change, g_events);
	const int cue = share_events_take(&G.events);

	if (cue) g_ops->notice(cue > 0 ? SCREENSHARE_JOINED : SCREENSHARE_LEFT, abs(cue) - 1);
}

/* The first look adopts the port's count. Subsequent events are ours. */
static void beside_look(void)
{
	const int had = G.viewers, old = G.change;
	const long last = G.on ? G.pid : 0;
	long pid;
	int port, viewers;
	bool closed, half;

	if (!state_read(&pid, &port, &viewers, &closed, &half) || !g_ops->alive(pid) || g_state_no_picture) {
		G.on = false;
		return;
	}
	if (known(pid, port, viewers, half)) {
		if (viewers && !had) g_ops->capture();
		if (last == pid) viewer_news(had, old);
		else G.events.n = 0;
	} else G.on = false;
}

/* A launcher that starts and finds a share: true while it is, or may become,
 * this one's again */
static bool take_back(unsigned now_ms, long pid, int port, int viewers, bool half)
{
	int fd;

	if (!g_ops->alive(pid) || (fd = g_ops->hold()) == SHARETIE_NONE) return false;
	if (fd < 0) {
		if (!G.waits) G.since = now_ms;
		G.waits = true;
		return now_ms - G.since < TAKE_MS;
	}
	if (!known(pid, port, viewers, half)) {
		g_ops->close(fd);
		return false;
	}
	g_tie = fd;
	G.taken = true;
	G.waits = false;
	return true;
}

screenshare_fail screenshare_start(bool heavy)
{
	return screenshare_start_choice(heavy, false);
}

screenshare_fail screenshare_start_choice(bool heavy, bool show_sensitive)
{
	static const int ports[] = SCREENSHARE_PORTS;
	char addr[48], port[8], fd[12];
	int tie[2];

	if (G.on) return SCREENSHARE_OK;
	if (G.beside) return SCREENSHARE_NO_START;      /* nobody here to hold it */
	/* Never two: one that was told to end and still lives, and one that is
	 * not this launcher's, are ended before a new one starts */
	dying_finish();
	{
		long pid;
		int at, viewers;
		bool closed, half;

		if (state_read(&pid, &at, &viewers, &closed, &half) && g_ops->alive(pid)) end_process(pid);
	}
	if (!g_ops->net_addr(addr, sizeof addr) || !addr[0]) return SCREENSHARE_NO_NET;
	memset(&G, 0, sizeof G);
	snprintf(G.addr, sizeof G.addr, "%s", addr);
	if (!make_key(G.key) || !make_pin(G.pin) || !door_write() || !g_ops->pipe(tie)) { forget(); return SCREENSHARE_NO_START; }
	g_tie = tie[1];
	snprintf(fd, sizeof fd, "%d", tie[0]);
	/* A sender with no capture has nothing to show: no share */
	if (!g_ops->capture()) { g_ops->close(tie[0]); forget(); return SCREENSHARE_NO_START; }
	for (unsigned i = 0; i < sizeof ports / sizeof ports[0]; i++) {
		char *argv[32];
		int n = 0;
		long pid;

		snprintf(port, sizeof port, "%d", ports[i]);
		g_ops->remove(SCREENSHARE_STATE);
		argv[n++] = (char *)g_at.bin;
		argv[n++] = "--root";  argv[n++] = (char *)g_at.root;
		argv[n++] = "--addr";  argv[n++] = G.addr;
		argv[n++] = "--port";  argv[n++] = port;
		argv[n++] = "--door";  argv[n++] = SCREENSHARE_DOOR;
		argv[n++] = "--state"; argv[n++] = SCREENSHARE_STATE;
		argv[n++] = "--launcher-fd"; argv[n++] = fd;
		argv[n++] = "--cap";   argv[n++] = (char *)g_at.capture;
		argv[n++] = "--fps";   argv[n++] = heavy ? "20" : "30";
		if (heavy) argv[n++] = "--half";
		if (show_sensitive) argv[n++] = "--show-sensitive";
		argv[n++] = "--tie";   argv[n++] = SHARETIE_PATH;
		if (g_at.name && g_at.name[0]) { argv[n++] = "--name"; argv[n++] = (char *)g_at.name; }
		if (g_at.lang && g_at.lang[0]) { argv[n++] = "--lang"; argv[n++] = (char *)g_at.lang; }
		if (g_at.theme && g_at.theme[0]) { argv[n++] = "--theme"; argv[n++] = (char *)g_at.theme; }
		argv[n] = NULL;
		pid = g_ops->spawn(argv, tie[0]);
		if (pid <= 1) continue;
		/* Up once its state is in its file; gone first, the port was not free */
		for (unsigned waited = 0; waited < READY_MS; waited += STEP_MS) {
			long said;
			int at, viewers;
			bool closed, half;

			if (state_read(&said, &at, &viewers, &closed, &half) && said == pid) {
				G.on = true;
				G.pid = pid;
				G.port = at;
				G.half = G.asked_half = heavy;
				G.show_sensitive = show_sensitive;
				addresses();
				g_ops->close(tie[0]);
				return SCREENSHARE_OK;
			}
			if (!g_ops->alive(pid)) break;
			g_ops->sleep(STEP_MS);
		}
		g_ops->signal(pid, SIGKILL);
	}
	g_ops->close(tie[0]);
	forget();
	return SCREENSHARE_NO_START;
}

static void stop(bool wait)
{
	long pid;
	int port, viewers;
	bool closed, half;

	if (!g_ops) return;                     /* never set up: screenshare_leave ends what it finds there */
	/* One that is not this launcher's, and that no look has ended yet, is stopped too */
	if (!G.on && state_read(&pid, &port, &viewers, &closed, &half) && g_ops->alive(pid)) G.pid = pid, G.on = true;
	if (wait) dying_finish();
	if (!G.on) return;
	if (wait) end_process(G.pid);
	else end_soon(G.pid);
	forget();
}

void screenshare_stop(void) { stop(true); }
void screenshare_settle(void) { dying_finish(); }
void screenshare_stop_now(void) { stop(false); }

static void ended(screenshare_news how)
{
	forget();
	g_ops->notice(how, 0);
}

void screenshare_tick(unsigned now_ms)
{
	long pid;
	int port, viewers;
	bool closed, half, has;
	const bool first = !G.any_look;

	/* Never set up: a launcher started for one page alone has a menu's
	 * loop, which comes by here, and no share */
	if (!g_ops) return;
	if (G.handed || (G.any_look && now_ms - G.looked < LOOK_MS)) return;
	dying_look(now_ms);
	G.looked = now_ms;
	G.any_look = true;
	if (G.beside) {
		beside_look();
		return;
	}
	has = state_read(&pid, &port, &viewers, &closed, &half);
	/* The one pipe opened as the sender made the next: this one is held by nobody */
	if (G.on && G.taken && (g_tie < 0 || !g_ops->held(g_tie)) && has && pid == G.pid && g_ops->alive(pid)) {
		if (g_tie >= 0) g_ops->close(g_tie);
		g_tie = g_ops->hold();
		if (g_tie < 0) g_tie = -1;
	}
	if (!G.on) {
		const bool waited = G.waits;

		if (has && take_back(now_ms, pid, port, viewers, half)) return;
		if (waited) {
			if (has) end_soon(pid);
			ended(SCREENSHARE_STOPPED);
			G.looked = now_ms;
			G.any_look = true;
			return;
		}
		/* Not this launcher's, and never handed over: whatever its files say
		 * nobody takes it back. Its sender ended with the launcher
		 * that started it (the pipe); one that somehow lives is ended here,
		 * and the key and the PIN do not stay behind. */
		if (has) end_soon(pid);
		if (has || first) {
			forget();
			G.looked = now_ms;
			G.any_look = true;
		}
		return;
	}
	/* Its last word is that there is no picture: a viewer would see nothing,
	 * and "stopped" alone would have the player try the same again */
	if (has && pid == G.pid && g_state_no_picture) {
		end_soon(G.pid);
		ended(SCREENSHARE_NO_PICTURE);
		return;
	}
	/* Its state is gone or another's: whatever still runs is ended before the share is called off */
	if (!has || pid != G.pid || !g_ops->alive(G.pid)) {
		if (has && pid != G.pid) end_soon(pid);
		end_soon(G.pid);
		ended(SCREENSHARE_STOPPED);
		return;
	}
	if (now_ms - G.net_looked >= NET_MS) {
		char addr[48];

		G.net_looked = now_ms;
		/* Another address, or none: the code on the screen leads nowhere now */
		if (!g_ops->net_addr(addr, sizeof addr) || strcmp(addr, G.addr)) {
			end_soon(G.pid);
			ended(SCREENSHARE_STOPPED);
			return;
		}
	}
	{
		const int had = G.viewers, old = G.change;

		if (!had && viewers) g_ops->capture();
		G.viewers = viewers;
		G.change = g_state_change;
		viewer_news(had, old);
	}
	if (half && !G.half && !G.asked_half) g_ops->notice(SCREENSHARE_SMALLER, 0);
	G.half = half;
	if (g_state_pin_off && !G.pin_off) {
		G.pin_off = true;
		g_ops->notice(SCREENSHARE_PIN_OFF, 0);
	}
	if (closed) {
		char was[sizeof G.pin];

		memcpy(was, G.pin, sizeof was);
		/* A new PIN that is the old one would leave the door closed */
		for (int i = 0; i < 8 && make_pin(G.pin) && !strcmp(G.pin, was); i++) {}
		if (strcmp(G.pin, was) && door_write()) {
			g_ops->signal(G.pid, SIGHUP);
			g_ops->notice(SCREENSHARE_NEW_CODE, 0);
		} else memcpy(G.pin, was, sizeof was);
	}
}

bool screenshare_on(void) { return G.on; }
bool screenshare_smaller(void) { return G.on && G.half; }
bool screenshare_show_sensitive(void) { return G.on && G.show_sensitive; }
int screenshare_viewers(void) { return G.on ? G.viewers : 0; }
const char *screenshare_code(void) { return G.on ? G.code : ""; }
const char *screenshare_address(void) { return G.on ? G.typed : ""; }
const char *screenshare_host(void) { return G.on ? G.addr : ""; }
int screenshare_port(void) { return G.on ? G.port : 0; }

void screenshare_known_as(const char *name, bool front)
{
	if (!G.on) return;
	if (!name) name = G.addr;
	if (front) snprintf(G.typed, sizeof G.typed, "%s", name);
	else snprintf(G.typed, sizeof G.typed, "%s:%d", name, G.port);
}

const char *screenshare_pin(void) { return G.on && !G.pin_off ? G.pin : ""; }

void screenshare_heavy(bool heavy)
{
	if (!G.on || heavy == G.asked_half) return;
	G.asked_half = heavy;
	g_ops->signal(G.pid, heavy ? SIGUSR1 : SIGUSR2);
}

void screenshare_first_look(screenshare_first *f, bool runs)
{
	if (!runs) *f = (screenshare_first){ 0 };
}

screenshare_step screenshare_first_press(screenshare_first *f, bool runs, unsigned now_ms)
{
	const bool soon = now_ms - f->at < SCREENSHARE_AGAIN_MS;

	screenshare_first_look(f, runs);
	if (!runs || (f->ending && soon)) return SCREENSHARE_GO;
	if (f->said && soon) {
		*f = (screenshare_first){ .ending = true, .at = now_ms };
		return SCREENSHARE_END_IT;
	}
	*f = (screenshare_first){ .said = true, .at = now_ms };
	return SCREENSHARE_SAY;
}
