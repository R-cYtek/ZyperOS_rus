/* SPDX-License-Identifier: GPL-3.0-only */
/* See sharefront.h. */
#include "sharefront.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "captive.h"
#include "mdns.h"

#ifndef SHAREFRONT_PORT
#define SHAREFRONT_PORT 80
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0      /* the Mac's host check: SO_NOSIGPIPE at accept */
#endif

#define LOOK_MS   1000      /* the name and a closed door are asked for again */
#define HEAD_MS   5000      /* a request that is not whole by then is dropped */
#define HEAD_MAX  8192
#define GUESTS    4

typedef struct {
	int      fd;
	unsigned since;
	int      got, ends;     /* bytes read; how much of the empty line has come */
} guest;

static struct {
	bool     name_mine, name_held, any;
	bool     name_no;       /* the last try for the name failed: the next waits for LOOK_MS */
	unsigned at;
	int      door;
	char     addr[48];
	int      port;
	bool     sheet;
	guest    g[GUESTS];
} F = { .door = -1, .g = { { .fd = -1 }, { .fd = -1 }, { .fd = -1 }, { .fd = -1 } } };

static void drop(guest *g)
{
	if (g->fd >= 0) close(g->fd);
	*g = (guest){ .fd = -1 };
}

void sharefront_let_go(void)
{
	for (int i = 0; i < GUESTS; i++) drop(&F.g[i]);
	if (F.door >= 0) close(F.door);
	F.door = -1;
}

static void own(int fd)
{
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

/* On the share's address alone, as zystream listens. A port that is taken is
 * no fault: the address then names zystream's. */
static void door_open(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(SHAREFRONT_PORT) };
	const int one = 1, fd = inet_pton(AF_INET, F.addr, &a.sin_addr) == 1 ? socket(AF_INET, SOCK_STREAM, 0) : -1;

	if (fd < 0) return;
	own(fd);
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	if (bind(fd, (const struct sockaddr *)&a, sizeof a) || listen(fd, GUESTS)) {
		close(fd);
		return;
	}
	F.door = fd;
}

/* Where the page is, for whatever was asked: no path, name or word of the
 * request is looked at, and none comes back. Not to be kept: the same address
 * is File Transfer's another time. */
static void answer(const guest *g)
{
	const char *name = F.sheet ? sharefront_name() : NULL;
	char at[64], page[48], way[192], say[320];
	int n;

	captive_typed(at, sizeof at, F.addr, F.port);
	snprintf(page, sizeof page, "/%s%s", name ? "?" : "", name ? name : "");
	captive_way(way, sizeof way, at, page);
	n = snprintf(say, sizeof say, "HTTP/1.1 302 Found\r\n%sContent-Length: 0\r\nConnection: close\r\n\r\n", way);

	if (send(g->fd, say, (size_t)n, MSG_NOSIGNAL) != n) fprintf(stderr, "share: port %d: a guest left before the answer\n", SHAREFRONT_PORT);
}

/* True once the guest is done with: answered, gone, or too slow */
static bool heard(guest *g, unsigned now)
{
	char b[1024];
	ssize_t n;

	while ((n = recv(g->fd, b, sizeof b, 0)) > 0) {
		for (ssize_t i = 0; i < n; i++) {
			/* The head ends with "\r\n\r\n" */
			g->ends = b[i] == "\r\n\r\n"[g->ends] ? g->ends + 1 : b[i] == '\r';
			if (g->ends < 4) continue;
			answer(g);
			return true;
		}
		if ((g->got += (int)n) > HEAD_MAX) return true;
	}
	if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) return true;
	return now - g->since >= HEAD_MS;
}

static void serve(unsigned now)
{
	for (int k = 0; k < GUESTS; k++) {
		guest *to = &F.g[0];
		const int fd = accept(F.door, NULL, NULL);

		if (fd < 0) break;
		/* A free place, else that of who is silent the longest: a browser
		 * opens a second connection that it may never use */
		for (int i = 0; i < GUESTS; i++) {
			if (F.g[i].fd < 0) { to = &F.g[i]; break; }
			if (now - F.g[i].since > now - to->since) to = &F.g[i];
		}
		drop(to);
		own(fd);
#ifdef SO_NOSIGPIPE
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &(int){ 1 }, sizeof(int));
#endif
		*to = (guest){ .fd = fd, .since = now };
	}
	for (int i = 0; i < GUESTS; i++)
		if (F.g[i].fd >= 0 && heard(&F.g[i], now)) drop(&F.g[i]);
}

void sharefront_look(const sharefront_facts *f, unsigned now)
{
	const bool due = !F.any || now - F.at >= LOOK_MS;

	if (due) {
		F.any = true;
		F.at = now;
	}
	/* Another address or port: the door leads somewhere else now */
	if (!f->addr || f->door_held || strcmp(f->addr, F.addr) || f->port != F.port) sharefront_let_go();
	snprintf(F.addr, sizeof F.addr, "%s", f->addr ? f->addr : "");
	F.port = f->port;
	F.sheet = f->sheet;
	F.name_held = f->name_held;

	if (f->addr && !f->name_held && !f->name_off) {
		if (due || (!F.name_mine && !F.name_no)) {
			F.name_no = !mdns_start("wlan0", f->addr, true);
			if (!F.name_no) F.name_mine = true;
		}
	} else {
		if (F.name_mine && !f->name_held) {
			mdns_stop();
			F.name_mine = false;
		}
		F.name_no = false;
	}
	if (!f->addr) {
		F.any = false;      /* the next share is not kept waiting */
		return;
	}
	mdns_poll(now);
	if (F.door < 0 && !f->door_held && due) door_open();
	if (F.door >= 0) serve(now);
}

void sharefront_end(void)
{
	const sharefront_facts none = { .name_held = F.name_held };

	sharefront_look(&none, F.at);
}

const char *sharefront_name(void) { return F.addr[0] ? mdns_name_at(F.addr) : NULL; }
bool sharefront_open(void) { return F.door >= 0; }
