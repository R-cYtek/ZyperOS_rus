/* SPDX-License-Identifier: GPL-3.0-only */
/* src/screenshare.c with a pretend handheld: a file system of a few names, a
 * zystream that is a flag and the state it would write, and a list of what
 * was asked in its order. No process, no socket, no clock. */
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "../src/latework.h"
#include "../src/screenshare.h"
#include "../src/sharetie.h"
#include "../src/shareusb.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* ---- the pretend handheld ------------------------------------------------- */
static struct { char path[64], text[256]; bool there; } F[4];
static char g_log[2048], g_argv[1024], g_net[48];
static bool computer, cable;
static char usb_addr[48];
static long g_child, g_next_pid = 100;   /* never 1: that is init, and no zystream */
static bool g_child_alive, g_stubborn, g_no_random;
static int g_busy_ports;            /* this many ports are taken: zystream ends at once on them */
static unsigned char g_seed;

static void logf_(const char *s) { strncat(g_log, s, sizeof g_log - strlen(g_log) - 1); strncat(g_log, " ", sizeof g_log - strlen(g_log) - 1); }
static int slot(const char *path, bool make)
{
	for (int i = 0; i < 4; i++) if (F[i].there && !strcmp(F[i].path, path)) return i;
	if (make) for (int i = 0; i < 4; i++) if (!F[i].there) { F[i].there = true; snprintf(F[i].path, sizeof F[i].path, "%s", path); return i; }
	return -1;
}
static bool f_read(const char *path, char *out, unsigned n)
{
	const int i = slot(path, false);
	if (i < 0 || strlen(F[i].text) >= n) return false;
	strcpy(out, F[i].text);
	return true;
}
static bool f_write(const char *path, const char *text)
{
	const int i = slot(path, true);
	if (i < 0) return false;
	snprintf(F[i].text, sizeof F[i].text, "%s", text);
	logf_(!strcmp(path, SCREENSHARE_DOOR) ? "write-door" : "write-other");
	return true;
}
static void f_remove(const char *path) { const int i = slot(path, false); if (i >= 0) F[i].there = false; }
static const char *file(const char *path) { const int i = slot(path, false); return i < 0 ? "" : F[i].text; }
static void state(long pid, int port, int viewers, const char *pin, const char *size)
{
	const int i = slot(SCREENSHARE_STATE, true);
	snprintf(F[i].text, sizeof F[i].text, "pid %ld\nport %d\naddr 192.168.1.45\nviewers %d\npin %s\nsize %s\n", pid, port, viewers, pin, size);
}

/* A pipe is two numbers, and which of them are open here; the sender has the
 * read end it was told to keep */
static int g_next_fd, g_kept;
static bool g_open[64], g_no_pipe;
static bool f_pipe(int fd[2])
{
	if (g_no_pipe) return false;
	fd[0] = g_next_fd++;
	fd[1] = g_next_fd++;
	g_open[fd[0]] = g_open[fd[1]] = true;
	return true;
}
/* The capture: a sender with none to read shows nothing, so each start has it
 * asked for before its zystream */
static bool g_no_capture, g_captured;
static bool f_capture(void) { logf_("capture"); g_captured = !g_no_capture; return g_captured; }
static void f_close(int fd) { CHECK(fd > 2 && fd < 64 && g_open[fd]); g_open[fd] = false; }
static int fds_open(void) { int n = 0; for (int i = 0; i < 64; i++) n += g_open[i]; return n; }

static long f_spawn(char *const argv[], int keep)
{
	int port = 0;

	CHECK(keep > 2 && g_open[keep]);
	CHECK(g_captured);
	g_kept = keep;

	g_argv[0] = 0;
	for (int i = 0; argv[i]; i++) {
		strncat(g_argv, argv[i], sizeof g_argv - strlen(g_argv) - 1);
		strncat(g_argv, " ", sizeof g_argv - strlen(g_argv) - 1);
		if (!strcmp(argv[i], "--port")) sscanf(argv[i + 1], "%d", &port);
	}
	logf_("spawn");
	g_child = ++g_next_pid;
	if (g_busy_ports > 0) { g_busy_ports--; g_child_alive = false; return g_child; }
	g_child_alive = true;
	state(g_child, port, 0, "open", strstr(g_argv, "--half") ? "half" : "whole");
	return g_child;
}
static void f_signal(long pid, int sig)
{
	char b[32];
	snprintf(b, sizeof b, "%s:%ld", sig == SIGTERM ? "TERM" : sig == SIGKILL ? "KILL" : sig == SIGHUP ? "HUP" : sig == SIGUSR1 ? "USR1" : sig == SIGUSR2 ? "USR2" : "?", pid);
	logf_(b);
	if (pid == g_child && (sig == SIGKILL || (sig == SIGTERM && !g_stubborn))) g_child_alive = false;
}
static bool f_alive(long pid) { return pid == g_child && g_child_alive; }
static void f_sleep(unsigned ms) { (void)ms; }
static usb_port policy;
static bool occupied, handheld, charger;
const usb_port *plat_usb_port(void) { return &policy; }
usb_peer plat_usb_peer(void) { return charger ? USB_PEER_CHARGER : computer ? USB_PEER_COMPUTER : USB_PEER_NONE; }
bool plat_usb_power(usb_power *p) { p->known = true; p->fed = handheld ? USBPOWER_FED_HANDHELD : USBPOWER_FED_COMPUTER; return true; }
bool usbport_held(void) { return false; }
bool usbport_free(void) { return !occupied; }
bool sshlink_if_addr(const char *ifname, char *addr, size_t n)
{
	CHECK(!strcmp(ifname, "usb0"));
	snprintf(addr, n, "%s", usb_addr);
	return usb_addr[0] != 0;
}
static bool f_net(char *addr, unsigned n)
{
	if (cable) return shareusb_address("10.42.190.213", addr, n);
	if (!g_net[0]) return false;
	snprintf(addr, n, "%s", g_net);
	return true;
}
static bool f_random(unsigned char *out, unsigned n)
{
	if (g_no_random) return false;
	for (unsigned i = 0; i < n; i++) out[i] = (unsigned char)(g_seed = (unsigned char)(g_seed * 37 + 11));
	return true;
}
static void f_notice(screenshare_news what, int count)
{
	char b[32];
	snprintf(b, sizeof b, "%s:%d", what == SCREENSHARE_JOINED ? "joined" : what == SCREENSHARE_LEFT ? "left" : what == SCREENSHARE_STOPPED ? "stopped" : what == SCREENSHARE_NO_PICTURE ? "nopicture" : what == SCREENSHARE_SMALLER ? "smaller" : what == SCREENSHARE_PIN_OFF ? "pinoff" : "newcode", count);
	logf_(b);
}
/* The sender's named pipe (src/sharetie.h): what is there for who comes */
static int g_waits = SHARETIE_NONE;
static bool g_deaf, g_loose;
static bool f_say(int fd, char what)
{
	char b[8];

	CHECK(fd > 2 && g_open[fd]);
	snprintf(b, sizeof b, "say:%c", what);
	logf_(b);
	return !g_deaf;
}
static int f_hold(void)
{
	if (g_waits != 1) return g_waits;
	g_open[g_next_fd] = true;
	logf_("hold");
	return g_next_fd++;
}
static bool f_held(int fd) { CHECK(fd > 2 && g_open[fd]); return !g_loose; }
static const screenshare_ops OPS = { f_spawn, f_capture, f_pipe, f_close, f_signal, f_alive, f_sleep, f_net, f_random, f_read, f_write, f_remove, f_notice, f_say, f_hold, f_held };
static const screenshare_places AT = { "/card/zystream", "/card/res/web", "/run/zyperos/capture.sock", "Pixel 2", "pt-BR", "/tmp/theme.css" };

static void fresh(void)
{
	memset(F, 0, sizeof F);
	g_log[0] = g_argv[0] = 0;
	memset(g_open, 0, sizeof g_open);
	g_next_fd = 10; g_kept = -1; g_no_pipe = false; g_no_capture = g_captured = false;
	g_child = 0; g_child_alive = false; g_stubborn = false; g_no_random = false; g_busy_ports = 0;
	g_waits = SHARETIE_NONE; g_deaf = g_loose = false;
	strcpy(g_net, "192.168.1.45");
	screenshare_use(&OPS, &AT);
}
static void tick_at(unsigned ms) { screenshare_tick(ms); }
/* Whether Immich's backup waits, by what the engine read of the sender's file */
static bool backup_waits(bool rec) { return latework_backup_waits(rec, screenshare_viewers() > 0); }
/* A share that somebody watches, looked at */
static void watched_share(unsigned at)
{
	fresh();
	CHECK(screenshare_start(false) == SCREENSHARE_OK && !backup_waits(false));
	state(g_child, 81, 1, "open", "whole");
	tick_at(at);
	CHECK(screenshare_viewers() == 1 && backup_waits(false));
}

/* A share that somebody watches given out of the launcher's hands, and the next launcher there */
static void handed_over(char *key, char *pin)
{
	watched_share(100000);
	strcpy(key, screenshare_code());
	strcpy(pin, screenshare_pin());
	g_log[0] = 0;
	CHECK(screenshare_hand() && !strcmp(g_log, "say:H ") && fds_open() == 0);
	/* Its last frames end nothing, and neither does its leaving */
	tick_at(101000); tick_at(102000); screenshare_settle();
	CHECK(!strcmp(g_log, "say:H ") && g_child_alive && !screenshare_on() && file(SCREENSHARE_DOOR)[0] && file(SCREENSHARE_STATE)[0]);
	screenshare_use(&OPS, &AT);
	g_log[0] = 0;
}

static void ports(void)
{
	char code[128], pin[16];

	/* After the port: the same share, its code, its PIN and who watches, and not a word */
	handed_over(code, pin);
	g_waits = 1;
	tick_at(5);
	CHECK(screenshare_on() && !strcmp(g_log, "hold ") && !strcmp(screenshare_code(), code) && !strcmp(screenshare_pin(), pin) && screenshare_viewers() == 1 && fds_open() == 1);
	tick_at(1000); tick_at(2000);
	CHECK(!strcmp(g_log, "hold "));
	/* It is this launcher's as any other: into the next port, and stopped */
	CHECK(screenshare_hand() && fds_open() == 0);
	screenshare_use(&OPS, &AT); tick_at(5);
	CHECK(screenshare_on());
	screenshare_stop();
	CHECK(!screenshare_on() && !g_child_alive && fds_open() == 0 && !file(SCREENSHARE_DOOR)[0]);

	/* The sender does not listen yet: waited for, and held as it does */
	handed_over(code, pin);
	g_waits = SHARETIE_WAITS;
	tick_at(5); tick_at(1000); tick_at(2500);
	CHECK(!screenshare_on() && !g_log[0] && g_child_alive);
	g_waits = 1; tick_at(2900);
	CHECK(screenshare_on() && screenshare_viewers() == 1);
	/* The pipe it opened was the one before: the next is held, and nothing ends */
	g_loose = true; tick_at(4000); g_loose = false;
	CHECK(screenshare_on() && fds_open() == 1 && strstr(g_log, "hold hold") && g_child_alive);
	/* ...also where the next is not there yet */
	g_loose = true; g_waits = SHARETIE_WAITS; tick_at(5000); g_loose = false;
	tick_at(6000);
	CHECK(screenshare_on() && fds_open() == 0);
	g_waits = 1; tick_at(7000);
	CHECK(screenshare_on() && fds_open() == 1 && g_child_alive);
	/* It never listens: ended, and said */
	handed_over(code, pin);
	g_waits = SHARETIE_WAITS;
	tick_at(5); tick_at(2900); tick_at(3200);
	CHECK(!screenshare_on() && !g_child_alive && strstr(g_log, "TERM:") && strstr(g_log, "stopped:0") && !file(SCREENSHARE_DOOR)[0]);
	/* It ended meanwhile: nothing left behind, and nothing held */
	handed_over(code, pin);
	g_child_alive = false; g_waits = 1; tick_at(5);
	CHECK(!screenshare_on() && fds_open() == 0 && !file(SCREENSHARE_DOOR)[0] && !file(SCREENSHARE_STATE)[0]);
	/* Another address by now: its code leads nowhere, so it ends */
	handed_over(code, pin);
	g_waits = 1; strcpy(g_net, "192.168.1.99"); tick_at(5000); tick_at(6500);
	CHECK(!screenshare_on() && strstr(g_log, "stopped:0"));
	/* No door that can be read: not taken, and ended */
	handed_over(code, pin);
	g_waits = 1; f_write(SCREENSHARE_DOOR, "key x\npin 1\n"); tick_at(5);
	CHECK(!screenshare_on() && fds_open() == 0 && !g_child_alive);

	/* A sender that does not hear it: not handed over, and still this launcher's to end */
	watched_share(100000);
	g_deaf = true;
	CHECK(!screenshare_hand() && screenshare_on());
	screenshare_stop();
	CHECK(!g_child_alive);

	/* The menu over the port: it shows the share, starts none, ends none by itself, and can stop it */
	handed_over(code, pin);
	screenshare_beside();
	tick_at(5);
	CHECK(screenshare_on() && screenshare_viewers() == 1 && !strcmp(screenshare_code(), code) && !strstr(g_log, "hold") && !strstr(g_log, "TERM") && fds_open() == 0);
	CHECK(!strstr(g_log, "joined:"));
	g_log[0] = 0;
	state(g_child, 81, 0, "open", "whole\nchange -1\nevents -"); tick_at(1000);
	CHECK(screenshare_on() && !screenshare_viewers() && !strcmp(g_log, "left:0 "));
	g_log[0] = 0;
	state(g_child, 81, 0, "open", "whole\nchange -3\nevents -+-");
	tick_at(1250); tick_at(1500); tick_at(1750);
	CHECK(!strcmp(g_log, "joined:1 left:0 ") && !screenshare_viewers());
	g_log[0] = 0; state(g_child, 81, 1, "open", "whole\nchange 4\nevents -+-+"); tick_at(2000);
	tick_at(2250);
	CHECK(!strcmp(g_log, "capture joined:1 "));
	screenshare_use(&OPS, &AT);
	screenshare_beside();
	g_log[0] = 0;
	tick_at(5); tick_at(400);
	CHECK(!strcmp(g_log, "capture "));
	screenshare_stop_now();
	CHECK(!screenshare_on() && !g_child_alive && !file(SCREENSHARE_DOOR)[0]);
	tick_at(3000);
	CHECK(!screenshare_on() && screenshare_start(false) == SCREENSHARE_NO_START);
}

int main(void)
{
	char key[64], pin[16], was[16];
	unsigned now = 0;

	/* Never set up: a stop has nothing to go by, and touches nothing (screenshare_leave ends what is there); nor has a look */
	screenshare_stop_now(); screenshare_stop(); screenshare_settle(); tick_at(1); tick_at(5000);
	CHECK(!screenshare_on() && !g_log[0]);

	/* A cable alone, with port 80 held by Player 2 and 81 already taken.
	 * The gadget has to finish its bind before the address can be used. */
	fresh(); g_net[0] = 0;
	CHECK(!shareusb_available());
	policy.host_default = true;
	CHECK(shareusb_available());  /* the player can select USB even with Wi-Fi */
	computer = handheld = true; CHECK(!shareusb_available()); computer = handheld = false;
	occupied = true; CHECK(!shareusb_available()); occupied = false;
	charger = true; CHECK(!shareusb_available()); charger = false;
	policy.host_default = false;
	computer = handheld = true; CHECK(!shareusb_available());
	handheld = false; CHECK(shareusb_available());
	cable = shareusb_available();
	CHECK(screenshare_start(false) == SCREENSHARE_NO_NET && !g_captured);
	strcpy(usb_addr, "10.42.190.214"); /* the computer's, not the handheld's */
	CHECK(screenshare_start(false) == SCREENSHARE_NO_NET && !g_captured);
	strcpy(usb_addr, "10.42.190.213"); g_busy_ports = 1;
	CHECK(screenshare_start(false) == SCREENSHARE_OK);
	CHECK(strstr(g_argv, "--addr 10.42.190.213 --port 82 "));
	CHECK(!strcmp(screenshare_address(), "10.42.190.213:82"));
	CHECK(!strncmp(screenshare_code(), "http://10.42.190.213:82/#", strlen("http://10.42.190.213:82/#")));
	CHECK(strlen(screenshare_pin()) == 4);
	strcpy(g_net, "192.168.1.45"); tick_at(2000);
	CHECK(screenshare_on() && !strcmp(screenshare_host(), usb_addr));
	computer = false; tick_at(3100);
	CHECK(!screenshare_on() && !g_child_alive && !screenshare_code()[0]);
	cable = false;

	/* Plugging in a computer never moves an existing Wi-Fi share. */
	fresh(); cable = shareusb_available(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	computer = true; tick_at(2000);
	CHECK(screenshare_on() && !strcmp(screenshare_host(), g_net));
	g_net[0] = 0; tick_at(3100);
	CHECK(!screenshare_on() && !g_child_alive);
	computer = false;

	/* No address: no start, nothing written or started */
	fresh(); g_net[0] = 0;
	CHECK(screenshare_start(false) == SCREENSHARE_NO_NET && !screenshare_on() && !g_log[0] && !screenshare_code()[0]);
	/* No random bytes: no key, so no share */
	fresh(); g_no_random = true;
	CHECK(screenshare_start(false) == SCREENSHARE_NO_START && !screenshare_on() && !strstr(g_log, "spawn") && !file(SCREENSHARE_DOOR)[0]);

	/* No pipe to know by that the launcher lives: no share */
	fresh(); g_no_pipe = true;
	CHECK(screenshare_start(false) == SCREENSHARE_NO_START && !strstr(g_log, "spawn") && !file(SCREENSHARE_DOOR)[0]);

	/* No capture to read: no share, zystream not started, and nothing left behind */
	fresh(); g_no_capture = true;
	CHECK(screenshare_start(false) == SCREENSHARE_NO_START && !screenshare_on() && strstr(g_log, "capture") && !strstr(g_log, "spawn"));
	CHECK(!file(SCREENSHARE_DOOR)[0] && fds_open() == 0);

	/* Consent belongs to one start, including when the page was reopened. */
	fresh();
	CHECK(screenshare_start_choice(false, true) == SCREENSHARE_OK && strstr(g_argv, "--show-sensitive"));
	CHECK(screenshare_show_sensitive());
	g_log[0] = 0;
	state(g_child, 81, 1, "open", "whole\nchange 1\nshow 1");
	tick_at(1000);
	tick_at(1250);
	CHECK(!strcmp(g_log, "capture joined:1 ") && screenshare_show_sensitive());
	CHECK(screenshare_hand());
	screenshare_use(&OPS, &AT);
	g_waits = 1;
	g_log[0] = 0;
	tick_at(5);
	tick_at(1000);
	CHECK(screenshare_show_sensitive() && !strcmp(g_log, "hold "));
	screenshare_stop();
	CHECK(screenshare_start(false) == SCREENSHARE_OK && !strstr(g_argv, "--show-sensitive"));
	CHECK(!screenshare_show_sensitive());
	screenshare_stop();

	/* A start: the capture before the sender, the door written before zystream starts, the key and the PIN in the file and not in the arguments */
	fresh();
	CHECK(screenshare_start(false) == SCREENSHARE_OK && screenshare_on() && screenshare_viewers() == 0);
	CHECK(!strncmp(g_log, "write-door capture spawn ", 25));
	CHECK(sscanf(file(SCREENSHARE_DOOR), "key %63s\npin %15s", key, pin) == 2 && strlen(key) == SCREENSHARE_KEY_LEN && strlen(pin) == SCREENSHARE_PIN_LEN);
	CHECK(strspn(pin, "0123456789") == 4 && !strstr(g_argv, key) && !strstr(g_argv, pin));
	CHECK(strstr(g_argv, "/card/zystream --root /card/res/web --addr 192.168.1.45 --port 81 --door " SCREENSHARE_DOOR " --state " SCREENSHARE_STATE " --launcher-fd 10 --cap /run/zyperos/capture.sock --fps 30 --tie " SHARETIE_PATH " --name Pixel 2 --lang pt-BR --theme /tmp/theme.css"));
	CHECK(!strstr(g_argv, "--half"));
	/* zystream has the read end, and this process holds the other alone for as long as the share is on */
	CHECK(g_kept == 10 && !g_open[10] && g_open[11] && fds_open() == 1);
	{
		char want[96];
		snprintf(want, sizeof want, "http://192.168.1.45:81/#%s", key);
		CHECK(!strcmp(screenshare_code(), want) && !strcmp(screenshare_address(), "192.168.1.45:81") && !strcmp(screenshare_pin(), pin));
	}
	/* By the name and port 80, each when it is there; the QR code is the same through all of it */
	CHECK(!strcmp(screenshare_host(), "192.168.1.45") && screenshare_port() == 81);
	{
		char was[96];

		snprintf(was, sizeof was, "%s", screenshare_code());
		screenshare_known_as("zyperos.local", true);    CHECK(!strcmp(screenshare_address(), "zyperos.local"));
		screenshare_known_as("zyperos-2.local", false); CHECK(!strcmp(screenshare_address(), "zyperos-2.local:81"));
		screenshare_known_as(NULL, true);               CHECK(!strcmp(screenshare_address(), "192.168.1.45"));
		screenshare_known_as(NULL, false);              CHECK(!strcmp(screenshare_address(), "192.168.1.45:81"));
		CHECK(!strcmp(was, screenshare_code()));
	}
	CHECK(screenshare_start(false) == SCREENSHARE_OK && !strstr(g_log + 25, "spawn"));          /* on already: not twice */

	/* Viewers come and go; the look is four times a second at most. The first
	 * one has the capture started again: with nobody to read it, it ended */
	g_log[0] = 0;
	state(g_child, 81, 1, "open", "whole");
	tick_at(now += 1000); CHECK(!strcmp(g_log, "capture joined:1 ") && screenshare_viewers() == 1);
	state(g_child, 81, 2, "open", "whole");
	tick_at(now += 100); CHECK(!strcmp(g_log, "capture joined:1 "));
	tick_at(now += 200); CHECK(!strcmp(g_log, "capture joined:1 joined:2 "));
	state(g_child, 81, 1, "open", "whole");
	tick_at(now += 300); CHECK(!strcmp(g_log, "capture joined:1 joined:2 left:1 "));
	/* The last one gone and another come: once more */
	g_log[0] = 0;
	state(g_child, 81, 0, "open", "whole");
	tick_at(now += 300);
	state(g_child, 81, 1, "open", "whole");
	tick_at(now += 300); CHECK(!strcmp(g_log, "left:0 capture joined:1 "));

	/* A replacement left the count unchanged. One new event, no repeat. */
	g_log[0] = 0;
	state(g_child, 81, 1, "open", "whole\nchange 5");
	tick_at(now += 300);
	tick_at(now += 300);
	CHECK(!strcmp(g_log, "joined:1 "));

	/* Up to four ready viewers, then a refused offer with no new event.
	 * Poll each state twice: no replay at a later tick. */
	g_log[0] = 0;
	for (int i = 2; i <= 4; i++) {
		char size[48];

		snprintf(size, sizeof size, "whole\nchange %d", i + 4);
		state(g_child, 81, i, "open", size);
		tick_at(now += 250);
		tick_at(now += 250);
		CHECK(screenshare_viewers() == i);
	}
	state(g_child, 81, 4, "open", "whole\nchange 8");
	tick_at(now += 250);
	CHECK(!strcmp(g_log, "joined:2 joined:3 joined:4 "));
	g_log[0] = 0;
	for (int i = 3; i >= 1; i--) {
		char size[48];

		snprintf(size, sizeof size, "whole\nchange -%d", 12 - i);
		state(g_child, 81, i, "open", size);
		tick_at(now += 250);
		tick_at(now += 250);
		CHECK(screenshare_viewers() == i);
	}
	CHECK(!strcmp(g_log, "left:3 left:2 left:1 "));

	/* The smaller picture by itself is told once; one we asked for is not */
	g_log[0] = 0;
	state(g_child, 81, 1, "open", "half");
	tick_at(now += 300); tick_at(now += 300);
	CHECK(!strcmp(g_log, "smaller:0 "));
	g_log[0] = 0;
	screenshare_heavy(true); screenshare_heavy(true);
	CHECK(!strncmp(g_log, "USR1:", 5) && !strchr(g_log + 5, 'U'));
	screenshare_heavy(false);
	CHECK(strstr(g_log, "USR2:"));

	/* Five wrong PINs: a new PIN in the door, the word to read it, the news; the key stays */
	g_log[0] = 0;
	strcpy(was, screenshare_pin());
	state(g_child, 81, 1, "closed", "whole");
	tick_at(now += 300);
	CHECK(strstr(g_log, "write-door HUP:") && strstr(g_log, "newcode:0"));
	CHECK(strcmp(screenshare_pin(), was) && strstr(file(SCREENSHARE_DOOR), screenshare_pin()) && strstr(file(SCREENSHARE_DOOR), key) && strstr(screenshare_code(), key));

	/* The third time, zystream takes no PIN for the run: told once, and no PIN to show; the key goes on */
	g_log[0] = 0;
	state(g_child, 81, 1, "off", "whole");
	tick_at(now += 300); tick_at(now += 300);
	CHECK(!strcmp(g_log, "pinoff:0 ") && !screenshare_pin()[0] && strstr(screenshare_code(), key));
	/* A launcher that starts and finds a share, with a zystream that lives: it never takes it back. Ended, its files gone, and nothing told */
	screenshare_use(&OPS, &AT); g_log[0] = 0;
	CHECK(!screenshare_on());
	tick_at(now = 5);
	CHECK(!screenshare_on() && !strncmp(g_log, "TERM:", 5) && !strchr(g_log + 5, ':') && !g_child_alive && !file(SCREENSHARE_STATE)[0] && !file(SCREENSHARE_DOOR)[0]);
	/* ...and one that does not end by that is ended for good at a look after the grace, told once */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	screenshare_use(&OPS, &AT); g_log[0] = 0; g_stubborn = true;
	tick_at(now = 300);
	state(g_child, 81, 1, "open", "whole");
	tick_at(now = 600);
	CHECK(!screenshare_on() && g_child_alive && !strstr(strstr(g_log, "TERM:") + 1, "TERM:") && !file(SCREENSHARE_STATE)[0]);
	tick_at(now = 1400);
	CHECK(strstr(g_log, "KILL:") && !g_child_alive);

	/* Its state's file gone while it still runs: it is ended, not left showing the screen under a row that says Off */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_log[0] = 0; f_remove(SCREENSHARE_STATE);
	tick_at(now = 500);
	CHECK(!screenshare_on() && strstr(g_log, "TERM:") && !g_child_alive && strstr(g_log, "stopped:0"));
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_log[0] = 0; f_remove(SCREENSHARE_STATE); g_stubborn = true;
	/* No wait in a look: told to end now, and ended for good at a look after the grace */
	tick_at(now = 600);
	CHECK(!screenshare_on() && strstr(g_log, "TERM:") && !strstr(g_log, "KILL:") && g_child_alive);
	tick_at(now = 600 + 5000);
	CHECK(strstr(g_log, "KILL:") && !g_child_alive);
	/* ...or before that, when the launcher leaves: a stop with no share on finishes it */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_log[0] = 0; f_remove(SCREENSHARE_STATE); g_stubborn = true;
	tick_at(now = 20000);
	CHECK(g_child_alive && !screenshare_on());
	screenshare_settle();
	CHECK(strstr(g_log, "KILL:") && !g_child_alive);
	/* A start in a launcher that finds another's share: that one is ended before the new one starts, with a key of its own. Never two */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	sscanf(file(SCREENSHARE_DOOR), "key %63s", key);
	screenshare_use(&OPS, &AT); g_log[0] = 0;
	{
		const long old = g_child;

		CHECK(screenshare_start(false) == SCREENSHARE_OK && screenshare_on() && g_child != old && !strstr(screenshare_code(), key));
		CHECK(strstr(g_log, "TERM:") && strstr(g_log, "spawn") && strstr(g_log, "TERM:") < strstr(g_log, "spawn"));
	}
	/* A stop that may not wait: told to end, not waited for, and ended for good later; its end of the pipe closed at once */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	tick_at(now = 30000);
	g_log[0] = 0; g_stubborn = true;
	screenshare_stop_now();
	CHECK(!screenshare_on() && strstr(g_log, "TERM:") && !strstr(g_log, "KILL:") && g_child_alive && fds_open() == 0 && !file(SCREENSHARE_DOOR)[0]);
	tick_at(now = 30000 + 2000);
	CHECK(strstr(g_log, "KILL:") && !g_child_alive);
	/* ...or by the next start, before it, with a pipe of its own */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_stubborn = true;
	screenshare_stop_now();
	g_log[0] = 0;
	CHECK(screenshare_start(false) == SCREENSHARE_OK && strstr(g_log, "KILL:") && strstr(g_log, "KILL:") < strstr(g_log, "spawn"));
	CHECK(strstr(g_argv, "--launcher-fd 12 ") && g_kept == 12 && g_open[13] && fds_open() == 1);

	/* zystream gone by itself: the news, and nothing left behind */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_log[0] = 0; g_child_alive = false;
	tick_at(now = 1000);
	CHECK(!screenshare_on() && !strcmp(g_log, "stopped:0 ") && !file(SCREENSHARE_DOOR)[0] && !file(SCREENSHARE_STATE)[0] && !screenshare_code()[0]);
	/* No picture to give, its last word: said as that and not as a stop, once,
	 * with zystream gone already and with one that is still ending */
	for (int gone = 0; gone < 2; gone++) {
		int i;

		fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
		state(g_child, 81, 1, "open", "whole");
		i = slot(SCREENSHARE_STATE, false);
		strcat(F[i].text, "end no-picture\n");
		g_log[0] = 0; g_child_alive = !gone;
		tick_at(now = 1000); tick_at(now = 2000);
		CHECK(!screenshare_on() && !g_child_alive && strstr(g_log, "nopicture:0") && !strstr(g_log, "stopped") && !strstr(strstr(g_log, "nopicture") + 1, "nopicture"));
		CHECK(!file(SCREENSHARE_DOOR)[0] && !file(SCREENSHARE_STATE)[0]);
	}
	/* The address changed, or went: ended, and zystream told */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_log[0] = 0; strcpy(g_net, "192.168.1.99");
	tick_at(now = 2000);
	CHECK(!screenshare_on() && strstr(g_log, "TERM:") && strstr(g_log, "stopped:0"));

	/* Ended with the launcher that started it: the next one takes away what it left, and says nothing */
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_child_alive = false; f_remove(SCREENSHARE_STATE);
	screenshare_use(&OPS, &AT); g_log[0] = 0;
	tick_at(now = 2500);
	CHECK(!screenshare_on() && !g_log[0] && !file(SCREENSHARE_DOOR)[0]);

	/* A port that is taken: the next one, and the code says which */
	fresh(); g_busy_ports = 2;
	CHECK(screenshare_start(false) == SCREENSHARE_OK && strstr(g_argv, "--port 83") && strstr(screenshare_code(), ":83/#"));
	fresh(); g_busy_ports = 3;
	CHECK(screenshare_start(false) == SCREENSHARE_NO_START && !screenshare_on() && !file(SCREENSHARE_DOOR)[0] && fds_open() == 0);

	/* A heavy game: the smaller picture from the start, and no news of it */
	fresh();
	CHECK(screenshare_start(true) == SCREENSHARE_OK && strstr(g_argv, "--fps 20 --half"));
	g_log[0] = 0; tick_at(now = 3000);
	CHECK(!g_log[0]);

	/* Stop: asked to end, then made to; nothing left behind. And one that this process never looked at */
	g_log[0] = 0; screenshare_stop();
	CHECK(!strncmp(g_log, "TERM:", 5) && !strstr(g_log, "KILL") && !screenshare_on() && fds_open() == 0 && !file(SCREENSHARE_DOOR)[0] && !file(SCREENSHARE_STATE)[0]);
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	g_stubborn = true; g_log[0] = 0; screenshare_stop();
	CHECK(strstr(g_log, "TERM:") && strstr(g_log, "KILL:") && !screenshare_on());
	fresh(); CHECK(screenshare_start(false) == SCREENSHARE_OK);
	screenshare_use(&OPS, &AT); g_log[0] = 0; screenshare_stop();
	CHECK(strstr(g_log, "TERM:") && !g_child_alive && !file(SCREENSHARE_STATE)[0]);
	g_log[0] = 0; screenshare_stop();
	CHECK(!g_log[0]);

	/* Immich's backup waits while somebody watches, and for no longer */
	watched_share(now = 40000);
	CHECK(backup_waits(true) && backup_waits(false));               /* a recording that ends keeps it held */
	state(g_child, 81, 0, "open", "whole");
	tick_at(now += 300); CHECK(screenshare_on() && backup_waits(true) && !backup_waits(false));   /* the last one leaves: a recording's hold stays */
	/* A phone that went with no goodbye: the sender counts it out after its
	 * eight seconds and says so in its file. Held until then, not after */
	watched_share(now = 50000);
	tick_at(now += 7000); CHECK(backup_waits(false));
	state(g_child, 81, 0, "open", "whole");
	tick_at(now += 1000); CHECK(!backup_waits(false));
	/* Every end lets go, whatever the file still says: a way out that waits
	 * and one that does not, a sender that died, another address, no picture,
	 * and a launcher that starts and finds the file */
	for (int end = 0; end < 6; end++) {
		watched_share(now = 60000);
		if (end == 0) screenshare_stop();
		else if (end == 1) screenshare_stop_now();
		else if (end == 2) g_child_alive = false;
		else if (end == 3) strcpy(g_net, "192.168.1.99");
		else if (end == 4) strcat(F[slot(SCREENSHARE_STATE, false)].text, "end no-picture\n");
		else screenshare_use(&OPS, &AT);
		if (end < 2 || end == 5) CHECK(!backup_waits(false));   /* at once, before a look */
		tick_at(now += 5000);
		CHECK(!screenshare_on() && !backup_waits(false) && !file(SCREENSHARE_STATE)[0]);
	}

	ports();

	/* One at a time: with a recording that runs, a press says so and the same one again within eight seconds ends it */
	{
		screenshare_first f = { 0 };

		CHECK(screenshare_first_press(&f, false, 100) == SCREENSHARE_GO);
		CHECK(screenshare_first_press(&f, true, 1000) == SCREENSHARE_SAY);
		CHECK(screenshare_first_press(&f, true, 9000) == SCREENSHARE_SAY);        /* one long after says it again */
		CHECK(screenshare_first_press(&f, true, 16999) == SCREENSHARE_END_IT);
		/* It runs on until its file is whole: the list's press is not asked again meanwhile */
		CHECK(screenshare_first_press(&f, true, 18000) == SCREENSHARE_GO);
		CHECK(screenshare_first_press(&f, true, 25000) == SCREENSHARE_SAY);       /* but one that does not end is */
		/* A new recording, begun once that one had ended, is one to ask about */
		CHECK(screenshare_first_press(&f, true, 26000) == SCREENSHARE_END_IT);
		screenshare_first_look(&f, true);
		CHECK(screenshare_first_press(&f, true, 26100) == SCREENSHARE_GO);
		screenshare_first_look(&f, false);
		CHECK(screenshare_first_press(&f, true, 26200) == SCREENSHARE_SAY);
		/* And a word said about a recording that ended by itself ends none after it */
		screenshare_first_look(&f, false);
		CHECK(screenshare_first_press(&f, true, 26300) == SCREENSHARE_SAY);
	}

	if (fails) { printf("screenshare-check: %d failed\n", fails); return 1; }
	printf("screenshare-check: ok\n");
	return 0;
}
