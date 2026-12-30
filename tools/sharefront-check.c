/* SPDX-License-Identifier: GPL-3.0-only */
/* src/sharefront.c on the loopback, with real sockets for port 80's part and a
 * name that is a flag: who has it, on which link, and what was asked of it. */
#include <stdio.h>
#include <string.h>

static int g_port80;
#define SHAREFRONT_PORT g_port80
#include "../src/sharefront.c"
#include "../src/httpd.h"
#include "joins.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* ---- the name ------------------------------------------------------------- */
static struct { char on[48]; int starts, stops, polls; const char *host; bool none; } N = { .host = "zyperos.local" };

bool mdns_start(const char *ifname, const char *addr, bool probe)
{
	N.starts++;
	CHECK(!strcmp(ifname, "wlan0") && probe);
	if (N.none) return false;
	snprintf(N.on, sizeof N.on, "%s", addr);
	return true;
}
void mdns_stop(void) { N.stops++; N.on[0] = '\0'; }
void mdns_poll(unsigned now) { (void)now; N.polls++; }
const char *mdns_name_at(const char *addr) { return N.on[0] && !strcmp(N.on, addr) ? N.host : NULL; }

/* ---- a browser ------------------------------------------------------------- */
static int dial(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)g_port80) };
	const int fd = socket(AF_INET, SOCK_STREAM, 0);

	inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
	if (connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); return -1; }
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	return fd;
}

static sharefront_facts f = { .addr = "127.0.0.1", .port = 81 };
static unsigned now = 1;
static void look(void) { sharefront_look(&f, now += 1000); }

/* What `fd` has been told after some passes of the launcher; "" for nothing yet, "gone" for closed with nothing */
static const char *told(int fd)
{
	static char b[1024];
	size_t n = 0;

	for (int i = 0; i < 100; i++) {
		ssize_t got;

		sharefront_look(&f, now);
		got = recv(fd, b + n, sizeof b - 1 - n, 0);
		if (got > 0) n += (size_t)got;
		if (got == 0) { b[n] = '\0'; return n ? b : "gone"; }
		usleep(1000);
	}
	b[n] = '\0';
	return b;
}
static void put(int fd, const char *s) { CHECK(send(fd, s, strlen(s), 0) == (ssize_t)strlen(s)); }

static void nobody(httpd_req *r, bool done, void *ctx) { (void)done; (void)ctx; httpd_reply_status(r, 404, "no"); }

int main(void)
{
	static const char GET[] = "GET / HTTP/1.1\r\nHost: zyperos.local\r\n\r\n";
	const char *said;
	int fd, idle[GUESTS + 1];

	/* A port that is free here, in 80's place */
	{
		const int zero = 0;

		CHECK(httpd_start_on("127.0.0.1", &zero, 1));
		g_port80 = httpd_port();
		httpd_stop();
	}
	/* No share: no name, no door, nothing asked */
	sharefront_look(&(sharefront_facts){ 0 }, now);
	CHECK(!N.starts && !N.stops && !sharefront_open() && !sharefront_name() && dial() < 0);

	/* A share: both at its first look, and whatever is asked is led to the page's own port by the number */
	look();
	CHECK(sharefront_open() && sharefront_name() && !strcmp(sharefront_name(), "zyperos.local"));
	fd = dial(); CHECK(fd >= 0); put(fd, GET);
	said = told(fd);
	CHECK(!strncmp(said, "HTTP/1.1 302 ", 13) && strstr(said, "\r\nLocation: http://127.0.0.1:81/\r\n") && strstr(said, "\r\nCache-Control: no-store\r\n"));
	close(fd);
	/* What a phone and a computer ask as they join, each answer to the byte */
	for (int k = 0; k < JOINS_N; k++) {
		static char ask[2048], want[2048];

		CHECK(joins_part("ask", JOINS_ASKED[k], "", 0, ask, sizeof ask) && joins_part("answer", "share", "127.0.0.1", 81, want, sizeof want));
		fd = dial(); put(fd, ask); CHECK(!strcmp(told(fd), want)); close(fd);
	}
	/* ...in pieces too, and nothing said before the request is whole */
	fd = dial(); put(fd, "GET /etc/passwd HTTP/1.1\r\nHost: x\r"); CHECK(!told(fd)[0]);
	put(fd, "\n\r"); CHECK(!told(fd)[0]);
	put(fd, "\n"); said = told(fd); CHECK(strstr(said, "Location: http://127.0.0.1:81/\r\n") && !strstr(said, "passwd"));
	close(fd);
	/* Connections that say nothing keep nobody out, and are dropped in time */
	for (int i = 0; i < GUESTS + 1; i++) { idle[i] = dial(); CHECK(idle[i] >= 0); sharefront_look(&f, now += 10); }
	fd = dial(); put(fd, GET); CHECK(strstr(told(fd), "302 Found")); close(fd);
	now += HEAD_MS;
	for (int i = 0; i < GUESTS + 1; i++) { CHECK(!strcmp(told(idle[i]), "gone")); close(idle[i]); }
	/* One that never ends its request */
	fd = dial();
	for (int i = 0; i < 40; i++) { char z[512]; memset(z, 'z', sizeof z); (void)send(fd, z, sizeof z, MSG_NOSIGNAL); sharefront_look(&f, now); usleep(500); }
	for (int i = 0; i < GUESTS; i++) CHECK(F.g[i].fd < 0);
	close(fd);

	/* Somebody else needs port 80, or has it: the door shuts at the next look, with who stands in it */
	fd = dial(); CHECK(!told(fd)[0]);
	f.door_held = true; look(); CHECK(!sharefront_open() && !strcmp(told(fd), "gone") && dial() < 0);
	close(fd);
	f.door_held = false; look(); CHECK(sharefront_open());

	/* File Transfer opens (hare_start says so first): port 80 is free at that
	 * moment, its server gets it, and the share does not come back for it
	 * while it runs. Its name is not stopped under it either. */
	N.starts = N.stops = 0;
	sharefront_let_go();
	CHECK(!sharefront_open() && dial() < 0);
	CHECK(httpd_start(&g_port80, 1) && httpd_port() == g_port80);
	f.name_held = f.door_held = true;
	look(); look();
	CHECK(!sharefront_open() && !N.starts && !N.stops && sharefront_name());      /* the same link: the same name */
	strcpy(N.on, "10.42.0.1");                                                    /* the cable's: no name of the share's */
	look(); CHECK(!sharefront_name() && !N.stops);
	fd = dial(); CHECK(fd >= 0); put(fd, GET);
	for (int i = 0; i < 50; i++) { httpd_poll(nobody, NULL, NULL); usleep(500); }
	said = told(fd); CHECK(strstr(said, " 404 ")); close(fd);
	/* ...and once it closes (it stops the name with it) both are the share's again */
	httpd_stop(); mdns_stop(); N.stops = 0;
	f.name_held = f.door_held = false;
	look(); CHECK(sharefront_open() && sharefront_name() && N.starts == 1);

	/* A share that ends while somebody else has the name leaves it to them;
	 * a name that the other never took over goes once they are done */
	f.name_held = true; f.addr = NULL;
	look(); CHECK(!sharefront_open() && !N.stops && dial() < 0);
	f.name_held = false;
	look(); CHECK(N.stops == 1);
	look(); CHECK(N.stops == 1);
	/* A name that was never the share's is not stopped by it */
	strcpy(N.on, "127.0.0.1"); N.stops = 0;
	f.addr = "127.0.0.1"; f.name_held = true; look();
	f.addr = NULL; look(); f.name_held = false; look();
	CHECK(!N.stops);

	/* Port 80 taken by something nobody told of: no door, the name stays.
	 * (The Mac lets one address be listened on beside all of them, so here
	 * the other has the same one.) */
	N.on[0] = '\0';
	CHECK(httpd_start_on("127.0.0.1", &g_port80, 1));
	f.addr = "127.0.0.1";
	look(); CHECK(!sharefront_open() && sharefront_name());
	httpd_stop();
	look(); CHECK(sharefront_open());
	/* No name to be had, or none on this network: the number alone */
	f.name_off = true; N.stops = 0;
	look(); CHECK(!sharefront_name() && N.stops == 1 && sharefront_open());
	f.name_off = false; N.none = true;
	look(); CHECK(!sharefront_name() && sharefront_open());
	/* ...and what cannot be had is not tried at every pass */
	N.starts = 0;
	for (int i = 0; i < 50; i++) sharefront_look(&f, now);
	CHECK(N.starts == 0);
	look(); CHECK(N.starts == 1);
	N.none = false;
	/* Another port of zystream's: the door leads there */
	f.port = 82; look();
	fd = dial(); put(fd, GET); CHECK(strstr(told(fd), "Location: http://127.0.0.1:82/\r\n")); close(fd);
	/* The launcher leaves for a port: nothing of either stays, but a name that SSH has too */
	f.name_held = true; look(); N.stops = 0;
	sharefront_end();
	CHECK(!sharefront_open() && !N.stops);
	f.name_held = false; look(); CHECK(sharefront_open());
	N.stops = 0;
	sharefront_end();
	CHECK(!sharefront_open() && !sharefront_name() && N.stops == 1 && dial() < 0);

	if (!fails) printf("sharefront-check: ok\n");
	return fails != 0;
}
