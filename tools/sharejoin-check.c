/* SPDX-License-Identifier: GPL-3.0-only */
/* A phone joins the handheld's hotspot while a share is on it, and has to find
 * its way to the page by itself, as with File Transfer: the DNS answers its
 * check with the handheld, and port 80 sends it to the share. The launcher's
 * own look at the address (address_look, taken out of src/shareview_screen.c
 * by the Makefile) decides about that door, over the real way (src/webway.c),
 * hotspot users, DNS and door, on the loopback. The radio is a flag. */
#include <stdio.h>
#include <string.h>

static int g_port80;
#define SHAREFRONT_PORT g_port80
#include "../src/sharefront.c"
#include "../src/captivedns.h"
#include "../src/httpd.h"
#include "../src/p2.h"
#include "../src/db.h"
#include "../src/localaddress.h"
#include "../src/usblink.h"
#include "../src/webway.h"
#include "joins.h"

#define HOME "127.0.0.1"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("  FAIL: %s (line %d)\n", what, __LINE__); fails++; } } while (0)

/* ---- the radio, whose hotspot is the loopback ------------------------------ */
static hotspot_state g_radio;

bool hotspot_start_dns(bool own) { CHECK(own, "the share's hotspot answers its own DNS"); g_radio = HOTSPOT_STARTING; return true; }
void hotspot_dns(bool own) { (void)own; }
hotspot_state hotspot_poll(void)
{
	if (g_radio == HOTSPOT_UP) {
		CHECK(captivedns_open((const uint8_t[4]){ 127, 0, 0, 1 }, 0), "the DNS opens");
		captivedns_poll();
	}
	return g_radio;
}
void hotspot_stop(void) { captivedns_close(); g_radio = HOTSPOT_OFF; }
const char *hotspot_addr(void) { return HOME; }
int hotspot_phones(void) { return 0; }
db *db_dev(void) { return NULL; }
bool usblink_for_transfer(void) { return true; }
void usblink_after_transfer(db *dev) { (void)dev; }

/* ---- the launcher round address_look ---------------------------------------- */
static struct { bool on; } g_xs;
static bool g_port_menu, g_share_on;
static webway g_via;
static p2_state g_p2 = P2_OFF;
static char g_typed[64];

static bool on_cable(void) { return g_via.kind == WEBWAY_CABLE; }

p2_state p2_state_now(void) { return g_p2; }
static bool screenshare_on(void) { return g_share_on; }
static const char *screenshare_host(void) { return HOME; }
static int  screenshare_port(void) { return 81; }
static bool dev_ssh_has_name(void) { return false; }
static bool link_holds_radio(void) { return false; }
static bool share_holds_radio(void) { return false; }
static void screenshare_known_as(const char *name, bool front)
{
	snprintf(g_typed, sizeof g_typed, front ? "%s" : "%s:81", name ? name : HOME);
}
bool sshlink_if_addr(const char *ifname, char *addr, size_t n) { (void)ifname; snprintf(addr, n, "%s", HOME); return true; }

static bool g_named, g_no_name;
bool mdns_start(const char *ifname, const char *addr, bool probe) { (void)ifname; (void)addr; (void)probe; return g_named = !g_no_name; }
void mdns_stop(void) { g_named = false; }
void mdns_poll(unsigned now) { (void)now; }
bool mdns_ready(void) { return g_named; }
const char *mdns_name_at(const char *addr) { return g_named && !strcmp(addr, HOME) ? "zyperos.local" : NULL; }

#include ADDRESS_LOOK

static unsigned now = 1;
static void pass(void) { webway_poll(&g_via); address_look(now); }
static void later(void) { now += LOOK_MS; pass(); }

/* ---- the phone --------------------------------------------------------------- */

/* The handheld's address for a name, as the phone is told it */
#define ASK_HEAD "\x12\x34\x01\x00\x00\x01\x00\x00\x00\x00\x00\x00"
#define resolves(name) resolves_q((const uint8_t *)ASK_HEAD name "\x00\x00\x01\x00\x01", sizeof ASK_HEAD name "\x00\x00\x01\x00\x01")
static bool resolves_q(const uint8_t *ask, size_t size)
{
	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons((uint16_t)captivedns_port()) };
	const int fd = socket(AF_INET, SOCK_DGRAM, 0);
	uint8_t r[256];
	ssize_t n = -1;

	inet_pton(AF_INET, HOME, &to.sin_addr);
	fcntl(fd, F_SETFL, O_NONBLOCK);
	if (sendto(fd, ask, size - 1, 0, (struct sockaddr *)&to, sizeof to) < 0) { close(fd); return false; }
	for (int i = 0; i < 500 && n <= 0; i++) { pass(); usleep(1000); n = recv(fd, r, sizeof r, 0); }
	close(fd);
	return n > 4 && !memcmp(r + n - 4, "\x7f\x00\x00\x01", 4);
}

/* What port 80 says to `asked`; "refused" with nobody there */
static const char *told(const char *asked)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)g_port80) };
	const int fd = socket(AF_INET, SOCK_STREAM, 0);
	static char b[1024];
	char ask[2048];
	size_t n = 0, k = joins_part("ask", asked, "", 0, ask, sizeof ask);

	inet_pton(AF_INET, HOME, &a.sin_addr);
	if (connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); return "refused"; }
	fcntl(fd, F_SETFL, O_NONBLOCK);
	CHECK(send(fd, ask, k, 0) == (ssize_t)k, "the phone asks");
	for (int i = 0; i < 500; i++) {
		ssize_t got;

		pass();
		got = recv(fd, b + n, sizeof b - 1 - n, 0);
		if (got > 0) n += (size_t)got;
		if (got == 0) break;
		usleep(1000);
	}
	close(fd);
	b[n] = '\0';
	return b;
}

int main(void)
{
	char want[1024], sheet[1024], local[80];
	const int zero = 0;

	/* A port that is free here, in 80's place */
	CHECK(httpd_start_on(HOME, &zero, 1), "a free port");
	g_port80 = httpd_port();
	httpd_stop();
	CHECK(joins_part("answer", "share", HOME, 81, want, sizeof want) && joins_part("answer", "share-sheet", HOME, 81, sheet, sizeof sheet), "the answers that are written down");

	/* The share on the hotspot */
	CHECK(webway_open(&g_via, HOT_WATCH, WEBWAY_HOTSPOT), "the hotspot begins");
	pass();
	CHECK(!strcmp(told("iphone-check"), "refused"), "nothing answers before it is up");
	g_radio = HOTSPOT_UP;
	g_share_on = true;
	later();
	CHECK(resolves("\x07" "captive\x05" "apple\x03" "com"), "a phone that joins is told that its check is the handheld");
	/* An iPhone asks the name by multicast (src/mdns.c); an Android phone may ask our DNS alone */
	CHECK(resolves("\x07" "zyperos\x05" "local"), "and so is one that asks our DNS for the name to type");
	for (int k = 0; k < JOINS_N; k++) {
		const char *said = told(JOINS_ASKED[k]);

		if (strcmp(said, sheet)) printf("  %s got: %.60s\n", JOINS_ASKED[k], said);
		CHECK(!strcmp(said, sheet), "its check on port 80 is sent to the share's page, so the sign-in sheet opens");
	}
	CHECK(!strstr(sheet, "PIN") && !strchr(sheet, '#') && !strstr(sheet, "k=") && !strstr(sheet, "pin="), "with no key and no PIN in the answer");
	/* The screen's two lines (code_show, src/shareview_screen.c): the number, then the name */
	CHECK(!strcmp(g_typed, HOME), "and the address to type, the number, needs no port");
	CHECK(local_address(local, sizeof local, g_typed) && !strcmp(local, "zyperos.local"), "nor does the name under it");
	{
		char at_end[96];

		snprintf(at_end, sizeof at_end, "/?%s\r\n", local);
		CHECK(strstr(sheet, at_end), "which is the one that the sheet's page is told to say");
	}

	/* File Transfer beside it, or Player 2: port 80 is theirs at once */
	g_xs.on = true; pass();
	CHECK(!strcmp(told("iphone-check"), "refused"), "File Transfer's port 80 is not the share's");
	g_xs.on = false; g_p2 = P2_WAITING; later();
	CHECK(!strcmp(told("iphone-check"), "refused"), "nor Player 2's");
	g_p2 = P2_OFF; later();
	CHECK(!strcmp(told("iphone-check"), sheet), "the share's again after them");
	/* No name to be had: the page says its number, as the handheld's screen does */
	g_share_on = false; pass();
	g_no_name = g_share_on = true; later();
	CHECK(!strcmp(told("iphone-check"), want) && !strcmp(g_typed, HOME) && !local_address(local, sizeof local, g_typed), "with no name the sheet is told none, and the screen has the number alone");
	g_no_name = false;
	/* The end: the door, the name, the DNS and the network */
	g_share_on = false; pass();
	webway_close(&g_via);
	CHECK(!strcmp(told("iphone-check"), "refused") && !g_named && !captivedns_port() && g_radio == HOTSPOT_OFF, "nothing of it stays");

	/* A network the player joined: as on the hotspot, with no DNS of ours */
	webway_open(&g_via, HOT_WATCH, WEBWAY_WIFI);
	g_share_on = true; later();
	CHECK(!strcmp(told("iphone-check"), want) && !captivedns_port(), "over Wi-Fi port 80 leads to the page too");
	g_share_on = false; pass();
	/* The cable: the number and the port, and port 80 stays free */
	webway_open(&g_via, HOT_WATCH, WEBWAY_CABLE);
	g_share_on = true; later();
	CHECK(!strcmp(told("iphone-check"), "refused") && !g_named && !strcmp(g_typed, HOME ":81") && !local_address(local, sizeof local, g_typed), "over the cable neither port 80 nor the name is taken");
	webway_close(&g_via);
	if (fails) return 1;
	puts("sharejoin-check: ok");
	return 0;
}
